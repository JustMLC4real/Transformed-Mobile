// The service for playing over the internet, as a program for a server (scripts/build_server.py): what it does is in
// host/online/service.h.
//
// usage: sasrt-online [port] [most players with one address]
//
// It writes nothing down about players. Each minute that somebody is there it says how many there are, and what it
// passed on.
#include "../host/online/service.h"
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>

using namespace online;

namespace
{
	std::atomic<bool> g_goesOn{true};
}

int main(int count, char** arguments)
{
	const uint16_t port = static_cast<uint16_t>(count > 1 ? atoi(arguments[1]) : kPort);
	signal(SIGINT, [](int) { g_goesOn = false; });
	signal(SIGTERM, [](int) { g_goesOn = false; });
	Socket socket;
	if (!socket.Open(port, false) && !socket.Open(port, true))
	{
		fprintf(stderr, "port %d can't be used\n", port);
		return 1;
	}
	Service::Options options;
	if (count > 2)
	{
		options.m_mostPerAddress = atoi(arguments[2]);
	}
	Service service([&](const Address& to, const void* data, size_t size) { socket.Send(to, data, size); }, options);
	printf("waiting for players on port %d\n", port);
	fflush(stdout);

	const int64_t kEvery = 10, kSay = 60000; // ms
	int64_t nextUpdate = 0, nextSay = Milliseconds() + kSay;
	Service::Numbers before = {};
	while (g_goesOn)
	{
		uint8_t data[2048];
		Address from;
		const int64_t now = Milliseconds();
		const int size = socket.Receive(data, sizeof data, &from, static_cast<int>(nextUpdate > now ? nextUpdate - now : 0));
		if (size > 0)
		{
			service.Take(from, data, static_cast<size_t>(size), now);
		}
		if (now < nextUpdate)
		{
			continue;
		}
		service.Update(now);
		nextUpdate = now + kEvery;
		if (now >= nextSay)
		{
			const Service::Numbers numbers = service.GetNumbers();
			if (numbers.m_players)
			{
				printf("%zu players, %zu lobbies, %llu packets and %llu kB in the last minute\n", numbers.m_players,
					numbers.m_lobbies, static_cast<unsigned long long>(numbers.m_packets - before.m_packets),
					static_cast<unsigned long long>((numbers.m_bytes - before.m_bytes) / 1024));
				fflush(stdout);
			}
			before = numbers;
			nextSay = now + kSay;
		}
	}
}
