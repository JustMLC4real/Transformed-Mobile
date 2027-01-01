// How many races a server can take: pretends to be that many full lobbies, in which everybody sends to everybody as often
// as in a race, and tells how much arrived. (scripts/build_server.py test builds it.)
//
// usage: online_load <server> <port> <lobbies> [players in each] [seconds]
#include "../../host/online/client.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>

using namespace online;

namespace
{
	const size_t kRacer = 52; // bytes: what the game sends of a racer each time, with what goes with it (measured)

	template <class Done>
	bool Until(const Done& isDone)
	{
		const int64_t until = Milliseconds() + 15000;
		while (!isDone())
		{
			if (Milliseconds() > until)
			{
				return false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		return true;
	}

	uint64_t Enter(Client& player, uint32_t question)
	{
		Event event = {};
		Until([&] { return player.NextEvent(&event) && event.m_question == question; });
		return event.m_isGood ? event.m_lobby : 0;
	}
} // namespace

int main(int count, char** arguments)
{
	if (count < 4)
	{
		puts("usage: online_load <server> <port> <lobbies> [players in each] [seconds]");
		return 2;
	}
	Client::Options options;
	options.m_server = arguments[1];
	options.m_port = static_cast<uint16_t>(atoi(arguments[2]));
	const int lobbies = atoi(arguments[3]), players = count > 4 ? atoi(arguments[4]) : 10;
	const int seconds = count > 5 ? atoi(arguments[5]) : 10;
	std::vector<std::vector<std::unique_ptr<Client>>> all(lobbies);
	for (auto& lobby : all)
	{
		for (int i = 0; i < players; ++i)
		{
			lobby.emplace_back(new Client(options));
		}
	}
	for (auto& lobby : all)
	{
		if (!Until([&] { return lobby[0]->IsReady(); }))
		{
			puts("the server doesn't answer, or is full");
			return 1;
		}
		const uint64_t number = Enter(*lobby[0], lobby[0]->CreateLobby(2, static_cast<uint8_t>(players)));
		for (int i = 1; i < players; ++i)
		{
			if (!Until([&] { return lobby[i]->IsReady(); }) || Enter(*lobby[i], lobby[i]->JoinLobby(number)) != number)
			{
				puts("one can't get in");
				return 1;
			}
		}
		Until([&] { return lobby[0]->Members(number).size() == static_cast<size_t>(players); });
	}
	printf("%d lobbies of %d are there\n", lobbies, players);

	long long sent = 0, arrived = 0;
	const uint8_t racer[kRacer] = {1};
	const auto empty = [&]
	{
		GamePacket packet;
		for (auto& lobby : all)
		{
			for (auto& player : lobby)
			{
				while (player->Next(false, 1234, &packet))
				{
					++arrived;
				}
			}
		}
	};
	const int64_t start = Milliseconds();
	int64_t latest = 0;
	for (int step = 0; step < 60 * seconds; ++step)
	{
		const int64_t due = start + step * 1000LL / 60;
		const int64_t now = Milliseconds();
		latest = std::max(latest, now - due);
		if (now < due)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(due - now));
		}
		for (auto& lobby : all)
		{
			for (auto& from : lobby)
			{
				for (auto& to : lobby)
				{
					sent += from != to && from->Send(to->Number(), false, 1234, racer, sizeof racer, false);
				}
			}
		}
		empty();
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(500));
	empty();
	printf("%lld packets a second; %.2f%% lost; this side was at most %lld ms late\n", sent / seconds,
		100.0 * (sent - arrived) / sent, static_cast<long long>(latest));
}
