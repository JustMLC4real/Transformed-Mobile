#include "calls.h"
#include "client.h"
#include "guest.h"
#include "next_game.h"
#include "online_calls.h"
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>

using namespace online;

namespace
{
	std::atomic<bool> g_wantsToInvite{false};
	std::atomic<uint32_t> g_invitation{0}; // the question for the friend's lobby

	const char* FromEnvironment(const char* name)
	{
		const char* const text = getenv(name);
		return text ? text : "";
	}

	// (a space is %20 there, as the settings have spaces between them)
	std::string WithSpaces(std::string text)
	{
		for (size_t at; (at = text.find("%20")) != std::string::npos;)
		{
			text.replace(at, 3, " ");
		}
		return text;
	}

	// Racers and tracks have the same numbers only for those with the same mods.
	uint64_t ContentNumber()
	{
		uint64_t number = 0xCBF29CE484222325ull; // (FNV-1a)
		for (const char* letter = FromEnvironment("SASRT_MODS"); *letter; ++letter)
		{
			number = (number ^ static_cast<uint8_t>(*letter)) * 0x100000001B3ull;
		}
		return number;
	}

	std::atomic<Client*> g_client{nullptr}; // once the game asked for it

	// What the player chose for this game. On iOS the process may have another game after it (ForgetOnline).
	struct Choice
	{
		std::unique_ptr<Client> m_client; // null when the player didn't choose to play with others
		std::string m_invite = WithSpaces(FromEnvironment("SASRT_ONLINE_INVITE"));
		std::string m_friendsCode = FromEnvironment("SASRT_ONLINE_CODE"); // until it was asked for
	};

	std::mutex g_choosing;
	Choice* g_choice; // (stays when the process ends with the game)

	std::unique_ptr<Client> MakeClient()
	{
		const std::string way = FromEnvironment("SASRT_ONLINE");
		Client::Options options;
		if (way == "internet")
		{
			options.m_server = FromEnvironment("SASRT_ONLINE_SERVER");
			const size_t colon = options.m_server.find(':');
			if (colon != std::string::npos)
			{
				options.m_port = static_cast<uint16_t>(atoi(options.m_server.c_str() + colon + 1));
				options.m_server.erase(colon);
			}
		}
		if (way != "wifi" && options.m_server.empty())
		{
			return nullptr;
		}
		options.m_name = CleanName(WithSpaces(FromEnvironment("SASRT_ONLINE_NAME")));
		options.m_content = ContentNumber();
		options.m_say = [](const std::string& text) { Log("%s", text.c_str()); };
		Log("online: %s", way.c_str()); // (the server's name isn't for a log that players share)
		return std::make_unique<Client>(options);
	}

	// Only for the game's own calls: the choice isn't known yet when the app begins to ask what to tell the player.
	Choice& GetChoice()
	{
		const std::lock_guard<std::mutex> guard(g_choosing);
		if (!g_choice)
		{
			g_choice = new Choice;
			g_choice->m_client = MakeClient();
			g_client = g_choice->m_client.get();
		}
		return *g_choice;
	}

	Client* GetClient() { return GetChoice().m_client.get(); }

	// What the lobby says under its title, in the player's language: the app gives it, with a # for the code.
	std::string Invitation(const std::string& code)
	{
		const std::string& text = GetChoice().m_invite;
		const size_t at = text.find('#');
		return code.empty() || at == std::string::npos ? code : text.substr(0, at) + code + text.substr(at + 1);
	}

	// The game may hold a few at a time.
	const char* Keep(const std::string& text)
	{
		static thread_local std::string s_texts[8];
		static thread_local int s_next;
		s_next = (s_next + 1) % 8;
		s_texts[s_next] = text;
		return s_texts[s_next].c_str();
	}

	// Asks for the friend's lobby once there is a way to.
	void LookForFriend(Client& client)
	{
		std::string& code = GetChoice().m_friendsCode;
		if (!code.empty() && client.IsReady())
		{
			g_invitation = client.AskForList({{kCode, code}});
			code.clear();
		}
	}

	// For a test: SASRT_ONLINE_RUBBISH says how many of a hundred packets are spoilt on their way out, and after the ','
	// from which second on, to see what the others' games do with what a player of bad will may send.
	std::vector<uint8_t> Spoilt(const void* data, size_t size)
	{
		static const int s_percent = atoi(FromEnvironment("SASRT_ONLINE_RUBBISH"));
		const uint8_t* const first = static_cast<const uint8_t*>(data);
		std::vector<uint8_t> packet(first, first + size);
		static const char* const s_after = strchr(FromEnvironment("SASRT_ONLINE_RUBBISH"), ',');
		static const int64_t s_from = Milliseconds() + (s_after ? atoi(s_after + 1) * 1000 : 0);
		if (!s_percent || Milliseconds() < s_from || rand() % 100 >= s_percent)
		{
			return packet;
		}
		for (int left = rand() % 8 + 1; left > 0; --left)
		{
			packet[rand() % packet.size()] ^= static_cast<uint8_t>(rand() % 3 ? 1 << rand() % 8 : rand());
		}
		if (rand() % 10 == 0)
		{
			packet.resize(rand() % 300 + 1, static_cast<uint8_t>(rand()));
		}
		return packet;
	}

	int h_OnlineIsOn()
	{
		return GetClient() != nullptr;
	}

	int h_OnlineIsReady()
	{
		Client* const client = GetClient();
		return client && client->IsReady();
	}

	u64 h_OnlineNumber()
	{
		Client* const client = GetClient();
		return client ? client->Number() : 1;
	}

	const char* h_OnlineName()
	{
		Client* const client = GetClient();
		return client ? client->Name().c_str() : "Player";
	}

	const char* h_OnlineNameOf(u64 player)
	{
		Client* const client = GetClient();
		return client ? Keep(client->NameOf(player)) : "";
	}

	int h_OnlineNextEvent(OnlineEvent* event)
	{
		Client* const client = GetClient();
		if (!client)
		{
			return 0;
		}
		LookForFriend(*client);
		Event next;
		if (!client->NextEvent(&next))
		{
			return 0;
		}
		*event = {static_cast<int>(next.m_kind), next.m_isGood, next.m_question, next.m_lobby, next.m_count};
		if (next.m_question && next.m_question == g_invitation)
		{
			event->m_kind = OnlineEvent::kIsInvited;
			event->m_lobby = client->LobbyInList(0);
			Log("online: the friend's lobby is %s", event->m_lobby ? "there" : "not there");
		}
		return 1;
	}

	u32 h_OnlineAskForList(const char* const* namesAndTexts, int count)
	{
		Client* const client = GetClient();
		Texts filters;
		for (int i = 0; i < count; ++i)
		{
			filters.emplace_back(namesAndTexts[2 * i], namesAndTexts[2 * i + 1]);
		}
		return client ? client->AskForList(filters) : 0;
	}

	u32 h_OnlineCreateLobby(int type, int most)
	{
		Client* const client = GetClient();
		return client ? client->CreateLobby(static_cast<uint8_t>(type), static_cast<uint8_t>(most)) : 0;
	}

	u32 h_OnlineJoinLobby(u64 lobby)
	{
		Client* const client = GetClient();
		return client ? client->JoinLobby(lobby) : 0;
	}

	u64 h_OnlineLobbyInList(int place)
	{
		Client* const client = GetClient();
		return client ? client->LobbyInList(place) : 0;
	}

	const char* h_OnlineLobbyText(u64 lobby, const char* name)
	{
		Client* const client = GetClient();
		if (!client)
		{
			return "";
		}
		return Keep(strcmp(name, "invite") ? client->LobbyText(lobby, name) : Invitation(client->LobbyText(lobby, kCode)));
	}

	void h_OnlineLeave(u64 lobby)
	{
		if (Client* const client = GetClient())
		{
			client->Leave(lobby);
		}
	}

	void h_OnlineSetText(u64 lobby, const char* name, const char* text)
	{
		if (Client* const client = GetClient())
		{
			client->SetText(lobby, name, text);
		}
	}

	void h_OnlineSetLimit(u64 lobby, int most)
	{
		if (Client* const client = GetClient())
		{
			client->SetLimit(lobby, static_cast<uint8_t>(most));
		}
	}

	void h_OnlineSetGameServer(u64 lobby, u64 server)
	{
		if (Client* const client = GetClient())
		{
			client->SetGameServer(lobby, server);
		}
	}

	u64 h_OnlineGameServer(u64 lobby)
	{
		Client* const client = GetClient();
		return client ? client->GameServer(lobby) : 0;
	}

	u64 h_OnlineOwner(u64 lobby)
	{
		Client* const client = GetClient();
		return client ? client->Owner(lobby) : 0;
	}

	u64 h_OnlineMember(u64 lobby, int place)
	{
		Client* const client = GetClient();
		const std::vector<u64> members = client ? client->Members(lobby) : std::vector<u64>();
		return place >= 0 && place < static_cast<int>(members.size()) ? members[place] : 0;
	}

	int h_OnlineSend(u64 to, int isFromGameServer, int channel, const void* data, u32 size, int hasToArrive)
	{
		Client* const client = GetClient();
		if (!client || !size)
		{
			return 0;
		}
		const std::vector<uint8_t> packet = Spoilt(data, size);
		return client->Send(to, isFromGameServer != 0, static_cast<uint16_t>(channel), packet.data(), packet.size(),
			hasToArrive != 0);
	}

	u32 h_OnlineNextSize(int isForGameServer, int channel)
	{
		Client* const client = GetClient();
		return client ? static_cast<u32>(client->NextSize(isForGameServer != 0, static_cast<uint16_t>(channel))) : 0;
	}

	int h_OnlineNext(int isForGameServer, int channel, void* data, u32 most, u32* size, u64* from)
	{
		Client* const client = GetClient();
		GamePacket packet;
		if (!client || !client->Next(isForGameServer != 0, static_cast<uint16_t>(channel), &packet) ||
			packet.m_data.size() > most)
		{
			return 0;
		}
		memcpy(data, packet.m_data.data(), packet.m_data.size());
		*size = static_cast<u32>(packet.m_data.size());
		*from = packet.m_from;
		return 1;
	}

	void h_OnlineInvite()
	{
		g_wantsToInvite = true;
	}

#define ONLINE(name) {"Online" #name, (void*)&h_Online##name}
	const Export onlineCalls[] = {ONLINE(IsOn), ONLINE(IsReady), ONLINE(Number), ONLINE(Name), ONLINE(NameOf),
		ONLINE(NextEvent), ONLINE(AskForList), ONLINE(CreateLobby), ONLINE(JoinLobby), ONLINE(LobbyInList),
		ONLINE(LobbyText), ONLINE(Leave), ONLINE(SetText), ONLINE(SetLimit), ONLINE(SetGameServer), ONLINE(GameServer),
		ONLINE(Owner), ONLINE(Member), ONLINE(Send), ONLINE(NextSize), ONLINE(Next), ONLINE(Invite)};
	EXPORTS(onlineCalls);
} // namespace

void SetOnlineAway(bool isAway)
{
	const std::lock_guard<std::mutex> guard(g_choosing);
	if (Client* const client = g_client)
	{
		client->SetAway(isAway);
	}
}

bool IsInLobby()
{
	const std::lock_guard<std::mutex> guard(g_choosing);
	const Client* const client = g_client;
	return client && client->CurrentLobby();
}

std::string WithoutServer(const std::string& options)
{
	const std::string name = "SASRT_ONLINE_SERVER=";
	const size_t at = options.find(name);
	if (at == std::string::npos)
	{
		return options;
	}
	const size_t end = options.find(' ', at);
	return options.substr(0, at) + name + "..." + (end == std::string::npos ? "" : options.substr(end));
}

void ForgetOnline()
{
	const std::lock_guard<std::mutex> guard(g_choosing);
	g_client = nullptr;
	delete g_choice;
	g_choice = nullptr;
	g_invitation = 0;
	g_wantsToInvite = false;
}

std::string CodeToSend()
{
	const std::lock_guard<std::mutex> guard(g_choosing);
	Client* const client = g_client;
	return g_wantsToInvite.exchange(false) && client ? client->LobbyText(client->CurrentLobby(), kCode) : "";
}
