#include "local_network.h"
#include "apple.h"
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
	// This sends nothing, but for iOS it is a reason to ask. (There is no function for it: Apple's technote TN3179 does it so.)
	void Connect(sockaddr* address)
	{
		const int file = socket(address->sa_family, SOCK_DGRAM, 0);
		if (file >= 0)
		{
			connect(file, address, address->sa_len);
			close(file);
		}
	}

	// Another device's address in the network of this one; the port is one where nothing ever answers.
	void ConnectNear(const sockaddr* own)
	{
		constexpr in_port_t kDiscard = 9;
		if (own->sa_family == AF_INET)
		{
			sockaddr_in other = *reinterpret_cast<const sockaddr_in*>(own);
			other.sin_addr.s_addr ^= htonl(3);
			other.sin_port = htons(kDiscard);
			Connect(reinterpret_cast<sockaddr*>(&other));
		}
		else if (own->sa_family == AF_INET6)
		{
			sockaddr_in6 other = *reinterpret_cast<const sockaddr_in6*>(own);
			if (IN6_IS_ADDR_LINKLOCAL(&other.sin6_addr))
			{
				arc4random_buf(other.sin6_addr.s6_addr + 8, 8);
				other.sin6_port = htons(kDiscard);
				Connect(reinterpret_cast<sockaddr*>(&other));
			}
		}
	}
} // namespace

void AskForLocalNetwork()
{
	ifaddrs* all = nullptr;
	if (getifaddrs(&all))
	{
		return;
	}
	for (const ifaddrs* one = all; one; one = one->ifa_next)
	{
		if (one->ifa_addr && one->ifa_flags & IFF_BROADCAST)
		{
			ConnectNear(one->ifa_addr);
		}
	}
	freeifaddrs(all);
}
