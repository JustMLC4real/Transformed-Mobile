#include "socket.h"
#include <cerrno>
#include <chrono>
#include <cstring>
#include <random>

#ifdef _WIN32 // (only to try it on a PC)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace online
{
	namespace
	{
		const uint8_t kV4InV6[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};

#ifdef _WIN32
		struct Winsock
		{
			Winsock()
			{
				WSADATA data;
				WSAStartup(MAKEWORD(2, 2), &data);
			}
		} g_winsock;

		const auto CloseSocket = closesocket;
		const auto Poll = WSAPoll;

		void DontWait(intptr_t socket)
		{
			u_long isOn = 1;
			ioctlsocket(socket, FIONBIO, &isOn);
		}

		bool IsGone() { return false; }
#else
		const auto CloseSocket = close;
		const auto Poll = poll;

		void DontWait(intptr_t socket) { fcntl(static_cast<int>(socket), F_SETFL, O_NONBLOCK); }

		// After a packet was asked for in vain: whether that is because of the socket itself.
		bool IsGone() { return errno == EBADF || errno == ECONNABORTED || errno == ENOTCONN || errno == ENOTSOCK || errno == EPIPE; }
#endif

		Address FromSystem(const sockaddr_storage& from)
		{
			Address address;
			if (from.ss_family == AF_INET)
			{
				const sockaddr_in& v4 = reinterpret_cast<const sockaddr_in&>(from);
				return Address::V4(ntohl(v4.sin_addr.s_addr), ntohs(v4.sin_port));
			}
			const sockaddr_in6& v6 = reinterpret_cast<const sockaddr_in6&>(from);
			memcpy(address.m_bytes, &v6.sin6_addr, sizeof address.m_bytes);
			address.m_port = ntohs(v6.sin6_port);
			return address;
		}

		socklen_t ToSystem(const Address& from, bool isOnlyV4, sockaddr_storage& to)
		{
			memset(&to, 0, sizeof to);
			if (isOnlyV4)
			{
				sockaddr_in& v4 = reinterpret_cast<sockaddr_in&>(to);
				v4.sin_family = AF_INET;
				v4.sin_port = htons(from.m_port);
				memcpy(&v4.sin_addr, from.m_bytes + 12, 4);
				return sizeof v4;
			}
			sockaddr_in6& v6 = reinterpret_cast<sockaddr_in6&>(to);
			v6.sin6_family = AF_INET6;
			v6.sin6_port = htons(from.m_port);
			memcpy(&v6.sin6_addr, from.m_bytes, sizeof from.m_bytes);
			return sizeof v6;
		}

		template <class T>
		bool SetOption(intptr_t socket, int level, int name, T value)
		{
			return !setsockopt(socket, level, name, reinterpret_cast<const char*>(&value), sizeof value);
		}
	} // namespace

	bool Address::operator==(const Address& other) const
	{
		return m_port == other.m_port && !memcmp(m_bytes, other.m_bytes, sizeof m_bytes);
	}

	Address Address::V4(uint32_t address, uint16_t port)
	{
		Address made;
		memcpy(made.m_bytes, kV4InV6, sizeof kV4InV6);
		for (int i = 0; i < 4; ++i)
		{
			made.m_bytes[12 + i] = static_cast<uint8_t>(address >> (24 - 8 * i));
		}
		made.m_port = port;
		return made;
	}

	std::vector<Address> Resolve(const std::string& name, uint16_t port)
	{
		addrinfo hints = {}, *found = nullptr;
		hints.ai_socktype = SOCK_DGRAM;
		std::vector<Address> addresses;
		if (getaddrinfo(name.c_str(), nullptr, &hints, &found))
		{
			return addresses;
		}
		for (const addrinfo* one = found; one; one = one->ai_next)
		{
			if (one->ai_family == AF_INET || one->ai_family == AF_INET6)
			{
				sockaddr_storage address = {};
				memcpy(&address, one->ai_addr, one->ai_addrlen);
				addresses.push_back(FromSystem(address));
				addresses.back().m_port = port;
			}
		}
		freeaddrinfo(found);
		return addresses;
	}

	std::vector<Network> NearbyNetworks()
	{
		std::vector<Network> networks;
#ifndef _WIN32
		ifaddrs* all = nullptr;
		if (getifaddrs(&all))
		{
			return networks;
		}
		for (const ifaddrs* one = all; one; one = one->ifa_next)
		{
			const unsigned needed = IFF_UP | IFF_RUNNING | IFF_BROADCAST; // (a mobile network has no broadcast)
			if (!one->ifa_addr || !one->ifa_netmask || one->ifa_addr->sa_family != AF_INET ||
				(one->ifa_flags & needed) != needed || (one->ifa_flags & IFF_LOOPBACK) ||
				!strncmp(one->ifa_name, "rmnet", 5) || !strncmp(one->ifa_name, "pdp_ip", 6))
			{
				continue;
			}
			const uint32_t mask = ntohl(reinterpret_cast<const sockaddr_in*>(one->ifa_netmask)->sin_addr.s_addr);
			networks.push_back({ntohl(reinterpret_cast<const sockaddr_in*>(one->ifa_addr)->sin_addr.s_addr),
				__builtin_popcount(mask)});
		}
		freeifaddrs(all);
#endif
		return networks;
	}

	bool Socket::Open(uint16_t port, bool isOnlyV4)
	{
		Close();
		m_isOnlyV4 = isOnlyV4;
		m_isBroken = false;
		m_socket = static_cast<intptr_t>(socket(isOnlyV4 ? AF_INET : AF_INET6, SOCK_DGRAM, IPPROTO_UDP));
		if (m_socket < 0)
		{
			m_socket = kNone;
			return false;
		}
		if (isOnlyV4)
		{
			SetOption(m_socket, SOL_SOCKET, SO_BROADCAST, 1);
		}
		else
		{
			SetOption(m_socket, IPPROTO_IPV6, IPV6_V6ONLY, 0);
		}
		DontWait(m_socket);
		SetOption(m_socket, SOL_SOCKET, SO_RCVBUF, 1 << 20);
		SetOption(m_socket, SOL_SOCKET, SO_SNDBUF, 1 << 20);
		Address any;
		any.m_port = port;
		sockaddr_storage address;
		const socklen_t size = ToSystem(any, isOnlyV4, address);
		if (bind(m_socket, reinterpret_cast<const sockaddr*>(&address), size))
		{
			Close();
			return false;
		}
		return true;
	}

	void Socket::Close()
	{
		if (IsOpen())
		{
			CloseSocket(m_socket);
			m_socket = kNone;
		}
	}

	void Socket::Send(const Address& to, const void* data, size_t size) const
	{
		sockaddr_storage address;
		const socklen_t length = ToSystem(to, m_isOnlyV4, address);
		sendto(m_socket, static_cast<const char*>(data), size, 0, reinterpret_cast<const sockaddr*>(&address), length);
	}

	// (First without looking whether there is one: a busy server always has the next.)
	int Socket::Receive(void* data, size_t most, Address* from, int wait) const
	{
		sockaddr_storage address = {};
		const auto take = [&]
		{
			socklen_t size = sizeof address;
			const int length = static_cast<int>(
				recvfrom(m_socket, static_cast<char*>(data), most, 0, reinterpret_cast<sockaddr*>(&address), &size));
			m_isBroken = length < 0 && IsGone();
			return length;
		};
		int length = take();
		if (length < 0 && wait > 0 && !m_isBroken)
		{
			pollfd waiting = {};
			waiting.fd = m_socket;
			waiting.events = POLLIN;
			length = Poll(&waiting, 1, wait) > 0 ? take() : -1;
		}
		if (length >= 0)
		{
			*from = FromSystem(address);
		}
		return length;
	}

	int64_t Milliseconds()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
	}

	uint64_t RandomNumber()
	{
		static thread_local std::random_device device; // (the system's own)
		return static_cast<uint64_t>(device()) << 32 | device();
	}
} // namespace online
