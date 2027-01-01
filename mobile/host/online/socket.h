// UDP, as little of it as is needed here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace online
{
	// An IPv6 address; an IPv4 one is in it as ::ffff:1.2.3.4.
	struct Address
	{
		uint8_t m_bytes[16] = {};
		uint16_t m_port = 0;

		bool operator==(const Address& other) const;

		bool operator!=(const Address& other) const { return !(*this == other); }

		bool IsNone() const { return m_port == 0; }

		static Address V4(uint32_t address, uint16_t port); // 127.0.0.1 is 0x7F000001
	};

	// What a name such as play.example.com stands for, in the order to try them. May take seconds.
	std::vector<Address> Resolve(const std::string& name, uint16_t port);

	// The networks that other devices nearby can be in: this device's own IPv4 address and how many of its first bits
	// are the network's. Not those of the mobile network.
	struct Network
	{
		uint32_t m_address;
		int m_bits;
	};

	std::vector<Network> NearbyNetworks();

	class Socket
	{
	public:
		~Socket() { Close(); }

		// For everything, or only for IPv4, which is needed to reach all of a network at once. Port 0: any.
		bool Open(uint16_t port, bool isOnlyV4);
		void Close();

		bool IsOpen() const { return m_socket != kNone; }

		void Send(const Address& to, const void* data, size_t size) const;

		// Waits at most that long for a packet, in ms; its size, or -1 when there was none.
		int Receive(void* data, size_t most, Address* from, int wait) const;

		// Receive found that it can't be used any more: iOS takes an app's sockets away while the app sleeps.
		bool IsBroken() const { return m_isBroken; }

	private:
		static constexpr intptr_t kNone = -1;
		intptr_t m_socket = kNone;
		bool m_isOnlyV4 = false;
		mutable bool m_isBroken = false;
	};

	int64_t Milliseconds(); // of a clock that only goes forward

	uint64_t RandomNumber(); // that nobody can guess
} // namespace online
