// Tries the service and the phone's side of it together, on this computer, over a network that loses, doubles and
// changes the order of packets; and throws rubbish at both. (test/online/online_test.py builds and runs it.)
#include "../../host/online/client.h"
#include <cstdio>
#include <cstdlib>
#include <functional>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace online;

namespace
{
	int g_wrong;

	void Check(bool isRight, const char* what)
	{
		printf("%s: %s\n", isRight ? "right" : "WRONG", what);
		g_wrong += !isRight;
		fflush(stdout);
	}

	bool Until(const std::function<bool()>& isThere, int64_t most = 8000)
	{
		const int64_t until = Milliseconds() + most;
		while (!isThere())
		{
			if (Milliseconds() > until)
			{
				return false;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		return true;
	}

	// A service on this computer, behind a bad network.
	class Server
	{
	public:
		Server(uint16_t port, int lost) : m_lost(lost)
		{
			if (!m_socket.Open(port, false))
			{
				printf("port %d can't be used\n", port);
				exit(1);
			}
			m_thread = std::thread([this] { Run(); });
		}

		~Server()
		{
			m_goesOn = false;
			m_thread.join();
		}

		Service::Numbers GetNumbers()
		{
			const std::lock_guard<std::mutex> guard(m_lock);
			return m_numbers;
		}

		void CutOff(bool isCut) { m_isCut = isCut; }

	private:
		bool IsLost() { return m_isCut || static_cast<int>(rand() % 100) < m_lost; }

		void Run()
		{
			std::vector<uint8_t> late;
			Address lateTo;
			const auto send = [&](const Address& to, const void* data, size_t size)
			{
				if (IsLost())
				{
					return;
				}
				if (m_lost && late.empty() && rand() % 10 == 0) // goes after the next one
				{
					late.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
					lateTo = to;
					return;
				}
				m_socket.Send(to, data, size);
				if (m_lost && rand() % 20 == 0)
				{
					m_socket.Send(to, data, size);
				}
				if (!late.empty())
				{
					m_socket.Send(lateTo, late.data(), late.size());
					late.clear();
				}
			};
			Service service(send, {});
			while (m_goesOn)
			{
				uint8_t data[2048];
				Address from;
				const int size = m_socket.Receive(data, sizeof data, &from, 2);
				if (size > 0 && !IsLost())
				{
					service.Take(from, data, static_cast<size_t>(size), Milliseconds());
				}
				service.Update(Milliseconds());
				const std::lock_guard<std::mutex> guard(m_lock);
				m_numbers = service.GetNumbers();
			}
		}

		const int m_lost;
		Socket m_socket;
		std::atomic<bool> m_goesOn{true}, m_isCut{false};
		std::mutex m_lock;
		Service::Numbers m_numbers = {};
		std::thread m_thread;
	};

	struct Phone
	{
		explicit Phone(const char* name, uint16_t port, uint64_t content = 1, const char* server = "127.0.0.1")
		{
			Client::Options options;
			options.m_server = server;
			options.m_port = port;
			options.m_name = name;
			options.m_content = content;
			m_client.reset(new Client(options));
		}

		Client* operator->() { return m_client.get(); }

		// The answer to a question.
		Event Answer(uint32_t question)
		{
			Event event = {}, found = {};
			Until(
				[&]
				{
					while (m_client->NextEvent(&event))
					{
						if (event.m_question == question)
						{
							found = event;
							return true;
						}
					}
					return false;
				});
			return found;
		}

		std::unique_ptr<Client> m_client;
	};

	const Texts kFilters = {{"type", "1536"}, {"internal", "live"}};

	uint64_t MakeLobby(Phone& host)
	{
		const uint64_t lobby = host.Answer(host->CreateLobby(2, 10)).m_lobby;
		for (const auto& text : kFilters)
		{
			host->SetText(lobby, text.first, text.second);
		}
		host->SetGameServer(lobby, host->Number() | kIsGameServer);
		return lobby;
	}

	uint64_t FindLobby(Phone& phone, const Texts& filters = kFilters)
	{
		const Event event = phone.Answer(phone->AskForList(filters));
		return event.m_isGood && event.m_count ? phone->LobbyInList(0) : 0;
	}

	void TryInternet(uint16_t port, int lost)
	{
		printf("-- by a server, %d%% lost each way\n", lost);
		Server server(port, lost);
		Phone a("Anna", port), b("Bo", port), c("Cas", port), other("Other mods", port, 2);
		std::this_thread::sleep_for(std::chrono::milliseconds(300));
		Check(a->IsReady() && server.GetNumbers().m_players == 0, "who asks nothing doesn't talk to the service");
		const uint64_t lobby = MakeLobby(a);
		Check(lobby != 0, "a lobby is made");
		Check(a->Owner(lobby) == a->Number() && a->GameServer(lobby), "its maker is the owner");
		Check(Until([&] { return FindLobby(b) == lobby; }), "another finds it");
		Check(b->LobbyText(lobby, "internal") == "live", "with what it says");
		Check(FindLobby(other) == 0, "one with other mods doesn't");
		Check(FindLobby(b, {{"type", "9"}}) == 0, "nor one who looks for another kind of race");
		Check(b.Answer(b->JoinLobby(lobby)).m_isGood, "the other gets in");
		Check(b->Members(lobby).size() == 2 && b->NameOf(a->Number()) == "Anna", "and sees who is there");
		Check(FindLobby(c, {{kCode, "ZZZZZ"}}) == 0, "a wrong code finds nothing");
		Check(FindLobby(c, {{kCode, a->LobbyText(lobby, kCode)}}) == lobby, "the right one finds the lobby");
		Check(c.Answer(c->JoinLobby(lobby)).m_isGood, "and that one gets in too");
		Check(!other.Answer(other->JoinLobby(lobby)).m_isGood, "one with other mods can't get in");
		b->SetText(lobby, "internal", "changed");

		// what has to arrive does, in order
		for (int i = 0; i < 60; ++i)
		{
			b->Send(a->Number() | kIsGameServer, false, 0, &i, sizeof i, true);
		}
		int next = 0;
		Until(
			[&]
			{
				GamePacket packet;
				while (a->Next(true, 0, &packet))
				{
					next += packet.m_data.size() == sizeof next && !memcmp(packet.m_data.data(), &next, sizeof next) &&
							packet.m_from == b->Number();
				}
				return next == 60;
			});
		Check(next == 60, "60 packets that have to arrive do, in order, at the server of the race");
		const char answer[] = "welcome";
		a->Send(b->Number(), true, 0, answer, sizeof answer, true);
		GamePacket got;
		Check(Until([&] { return b->Next(false, 0, &got); }) && got.m_from == (a->Number() | kIsGameServer), "and it answers");

		// the race itself: 60 a second
		int arrived[2] = {};
		const int kSent = 300;
		uint8_t racer[120] = {7};
		for (int i = 0; i < kSent; ++i)
		{
			a->Send(b->Number(), false, 1234, racer, sizeof racer, false);
			a->Send(c->Number(), false, 1234, racer, sizeof racer, false);
			std::this_thread::sleep_for(std::chrono::milliseconds(3));
			while (b->Next(false, 1234, &got))
			{
				arrived[0] += got.m_data.size() == sizeof racer && got.m_from == a->Number();
			}
			while (c->Next(false, 1234, &got))
			{
				++arrived[1];
			}
		}
		const double least = kSent * (1 - lost / 100.0) * (1 - lost / 100.0) * 0.8;
		printf("   %d and %d of %d arrived\n", arrived[0], arrived[1], kSent);
		Check(arrived[0] > least && arrived[1] > least, "the racers' packets arrive, but for what the network loses");
		Check(!b->Send(other->Number(), false, 1234, racer, sizeof racer, false), "nothing goes to who isn't in the lobby");
		Check(a->LobbyText(lobby, "internal") == "live", "only the owner can change the lobby");

		// the host goes
		a.m_client.reset();
		Check(Until(
				  [&]
				  {
					  return b->Owner(lobby) == b->Number() && c->Owner(lobby) == b->Number();
				  },
				  15000),
			"when the owner goes, the one after it takes over");
		b->SetAway(true);
		// (should its goodbye get lost, the service waits 10 seconds more)
		Check(Until([&] { return c->Owner(lobby) == c->Number(); }, 20000), "and the last one after that, when the app goes to the background");
		c->Leave(lobby);
		Check(Until([&] { return server.GetNumbers().m_lobbies == 0; }), "an empty lobby is gone");
	}

	// Android takes the network from an app in the background within seconds.
	void TryAway(uint16_t port, bool tellsSo)
	{
		Server server(port, 0);
		Phone a("Anna", port);
		const uint64_t lobby = MakeLobby(a);
		const std::string code = a->LobbyText(lobby, kCode);
		if (tellsSo)
		{
			a->SetAway(true);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1500));
		server.CutOff(true);
		std::this_thread::sleep_for(std::chrono::seconds(14)); // (the service forgets others after 10)
		server.CutOff(false);
		a->SetAway(false);
		if (!tellsSo)
		{
			Check(!a->LobbyText(lobby, kCode).size() && !a->IsReady(), "who loses the service hears that it is gone");
			Check(Until([&] { return a->IsReady(); }), "and can play again later");
			return;
		}
		Phone b("Bo", port);
		Check(Until([&] { return FindLobby(b, {{kCode, code}}) == lobby; }) && b.Answer(b->JoinLobby(lobby)).m_isGood,
			"a lobby is still there when its maker was away to send the code");
		Check(a->IsReady() && Until([&] { return a->Members(lobby).size() == 2; }) && b->Owner(lobby) == a->Number(),
			"and its maker is still in it");
	}

	void TryNobody()
	{
		printf("-- by a server that isn't there\n");
		Phone a("Anna", 28009);
		Check(a->IsReady(), "the game may try");
		Check(!a.Answer(a->AskForList(kFilters)).m_isGood && !a->IsReady(), "then it hears that there is none");
	}

	void TryNearby()
	{
		printf("-- within one network, without a server\n");
		Phone a("Anna", 0, 1, ""), b("Bo", 0, 1, ""), other("Other mods", 0, 2, "");
		Check(FindLobby(b) == 0, "nobody is there yet");
		const uint64_t lobby = MakeLobby(a);
		Check(lobby != 0, "a lobby is made in the phone itself");
		Check(Until([&] { return FindLobby(b) == lobby; }), "another finds it");
		Check(FindLobby(other) == 0, "one with other mods doesn't");
		Check(b.Answer(b->JoinLobby(lobby)).m_isGood && b->Owner(lobby) == a->Number(), "and gets in");
		const char text[] = "hello";
		b->Send(a->Number(), false, 1234, text, sizeof text, false);
		GamePacket got;
		Check(Until([&] { return a->Next(false, 1234, &got); }) && got.m_from == b->Number(), "packets arrive");
		a->Leave(lobby);
		Check(Until([&] { return b->CurrentLobby() == 0; }, 12000), "when its maker goes, it is over");
		const uint64_t second = MakeLobby(b);
		Check(Until([&] { return FindLobby(a) == second; }) && a.Answer(a->JoinLobby(second)).m_isGood,
			"then the other can make one");
	}

#ifndef _WIN32
	// Makes every UDP socket of this process useless, as iOS does with those of an app that sleeps.
	void TakeSocketsAway()
	{
		const int nothing = open("/dev/null", O_RDWR);
		for (int file = STDERR_FILENO + 1; file < 256; ++file)
		{
			int kind = 0;
			socklen_t size = sizeof kind;
			if (!getsockopt(file, SOL_SOCKET, SO_TYPE, &kind, &size) && kind == SOCK_DGRAM)
			{
				dup2(nothing, file);
			}
		}
		close(nothing);
	}

	void TryLostSockets()
	{
		printf("-- sockets that the system takes away\n");
		Phone a("Anna", 0, 1, ""), b("Bo", 0, 1, "");
		const uint64_t lobby = MakeLobby(a);
		Check(Until([&] { return FindLobby(b) == lobby; }) && b.Answer(b->JoinLobby(lobby)).m_isGood, "two are in a lobby");
		TakeSocketsAway();
		const char text[] = "hello";
		GamePacket got;
		const bool arrives = Until(
			[&]
			{
				b->Send(a->Number(), false, 1234, text, sizeof text, false);
				return a->Next(false, 1234, &got);
			});
		Check(arrives && b->Owner(lobby) == a->Number(), "they get new ones, and go on in it");
	}
#endif

	// Anything may come from the internet. Nothing of it may crash the service, or give a place in it.
	void TryRubbish()
	{
		printf("-- rubbish\n");
		size_t sent = 0;
		std::vector<uint8_t> last;
		Service service(
			[&](const Address&, const void* data, size_t size)
			{
				++sent;
				last.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
			},
			{});
		const Address from = Address::V4(0x01020304, 5);
		const char kinds[] = "HCWXDRQFL";
		for (int i = 0; i < 300000; ++i)
		{
			std::vector<uint8_t> data(rand() % 1300 + 1);
			for (size_t j = 0; j < data.size() && j < 90; ++j)
			{
				data[j] = static_cast<uint8_t>(rand());
			}
			data[0] = kinds[rand() % 9];
			service.Take(from, data.data(), data.size(), i / 100);
		}
		Check(service.GetNumbers().m_players == 0, "nobody gets in with rubbish");

		// one who is in, and then sends rubbish in well-made mail
		const auto hello = [&](uint64_t cookie)
		{
			Writer text;
			text.Number(kHello).Number(kMagic).Number(kVersion).Number<uint64_t>(1).Number(cookie).Number<uint64_t>(77);
			text.Number<uint64_t>(1).Text("X\n").FillTo(kLeastHello);
			service.Take(from, text.m_bytes.data(), text.m_bytes.size(), 5000);
			Reader answer(last.data(), last.size());
			answer.Number<uint8_t>(), answer.Number<uint64_t>();
			return answer.Number<uint64_t>();
		};
		const uint64_t token = hello(hello(0));
		Check(service.GetNumbers().m_players == 1, "one who answers the question does");
		uint16_t number = 0;
		for (int i = 0; i < 200000; ++i)
		{
			Writer packet;
			packet.Number(kMail).Number(token).Number(number).Number<uint16_t>(static_cast<uint16_t>(rand() % 3 ? i : 0));
			const int messages = rand() % 3 + 1;
			for (int j = 0; j < messages; ++j, ++number)
			{
				const uint16_t size = static_cast<uint16_t>(rand() % 60 + 1);
				packet.Number(size).Number<uint8_t>(static_cast<uint8_t>(rand() % 12));
				for (int k = 1; k < size; ++k)
				{
					packet.Number<uint8_t>(static_cast<uint8_t>(rand() % 4 ? 0 : rand()));
				}
			}
			service.Take(from, packet.m_bytes.data(), packet.m_bytes.size(), 5000 + i);
			service.Update(5000 + i);
		}
		Check(service.GetNumbers().m_players <= 1, "and can't break it with rubbish either");
		service.Update(1000000);
		Check(service.GetNumbers().m_players == 0 && service.GetNumbers().m_lobbies == 0, "who is quiet is forgotten");

		Mail mail;
		for (int i = 0; i < 300000; ++i)
		{
			uint8_t data[64];
			for (uint8_t& one : data)
			{
				one = static_cast<uint8_t>(rand() % 3 ? 0 : rand());
			}
			Reader reader(data, rand() % sizeof data);
			mail.Read(reader);
		}
		Check(true, "nor can the mail");
	}
} // namespace

int main()
{
	srand(1);
	std::thread rubbish(TryRubbish), away(TryAway, 28003, true), lost(TryAway, 28004, false);
	rubbish.join();
	TryInternet(28001, 0);
	TryInternet(28002, 20);
	TryNobody();
	TryNearby();
	away.join();
	lost.join();
#ifndef _WIN32
	TryLostSockets();
#endif
	printf(g_wrong ? "%d WRONG\n" : "all right\n", g_wrong);
	return g_wrong != 0;
}
