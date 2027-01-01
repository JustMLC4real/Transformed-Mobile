// Playing with others, where the game thinks that it does so by Steam: lobbies, the server of a race and sending packets,
// made of the host's functions (host/online). The game's own network code is as it was, and doesn't know the difference.
//
// On Steam a race has a server apart from its players, which checks them. Here as there it is in the host's own game;
// the service has made sure already who everybody is.
#include <steam_api.h>
#include <stdio.h>
#include <string.h>
#include "../../../host/online/online_calls.h"

namespace
{
	const unsigned long long kIsGameServer = 1ull << 63; // (as in host/online/packet.h)

	struct Waiting
	{
		CCallbackBase* m_who;
		const void* m_kind;	   // of what is told unasked, or else:
		SteamAPICall_t m_call; // the question
	};

	// There are some twenty at a time. (A plain list: some are made before the game's own constructors have run.)
	const int kMostWaiting = 128;
	Waiting g_waiting[kMostWaiting];
	int g_numWaiting;

	SteamAPICall_t g_lastCreated; // the question for a lobby of one's own: its answer is another one than for joining

	void Put(const Waiting& waiting)
	{
		if (g_numWaiting < kMostWaiting)
		{
			g_waiting[g_numWaiting++] = waiting;
		}
	}

	// To all that want this kind. One may make another or end it meanwhile.
	template <class P>
	void Tell(P told)
	{
		const void* const kind = SteamAnswers::KindOf<P>();
		CCallbackBase* who[kMostWaiting];
		int count = 0;
		for (int i = 0; i < g_numWaiting; ++i)
		{
			if (g_waiting[i].m_kind == kind)
			{
				who[count++] = g_waiting[i].m_who;
			}
		}
		for (int i = 0; i < count; ++i)
		{
			for (int j = 0; j < g_numWaiting; ++j)
			{
				if (g_waiting[j].m_who == who[i] && g_waiting[j].m_kind == kind)
				{
					who[i]->Run(&told);
					break;
				}
			}
		}
	}

	// To the one that asked.
	void Answer(SteamAPICall_t call, void* answer)
	{
		for (int i = 0; i < g_numWaiting; ++i)
		{
			if (!g_waiting[i].m_kind && g_waiting[i].m_call == call)
			{
				CCallbackBase* const who = g_waiting[i].m_who;
				g_waiting[i] = g_waiting[--g_numWaiting];
				who->Run(answer, !answer, call);
				return;
			}
		}
	}

	// ---- leaderboards: a question for one has this in its number, and says itself what is asked

	const SteamAPICall_t kIsBoard = 1ull << 40;
	SteamAPICall_t g_numBoardQuestions;

	void AnswerBoard(SteamAPICall_t call)
	{
		const SteamLeaderboard_t kBoard = 1;
		switch (call & 3)
		{
		case SteamAnswers::kFindBoard:
		{
			LeaderboardFindResult_t found = {kBoard, 1};
			Answer(call, &found);
			break;
		}
		case SteamAnswers::kReadBoard:
		{
			LeaderboardScoresDownloaded_t read = {kBoard, 0, 0};
			Answer(call, &read);
			break;
		}
		case SteamAnswers::kWriteBoard:
		{
			LeaderboardScoreUploaded_t written = {1, kBoard, 0, 0, 0, 0};
			Answer(call, &written);
			break;
		}
		}
	}

	void AnswerBoards()
	{
		for (int i = g_numWaiting; i-- > 0;)
		{
			if (i < g_numWaiting && !g_waiting[i].m_kind && (g_waiting[i].m_call & kIsBoard))
			{
				AnswerBoard(g_waiting[i].m_call);
			}
		}
	}

	const unsigned long long kNoSuchLobby = 1;

	void Take(const OnlineEvent& event)
	{
		switch (event.m_kind)
		{
		case OnlineEvent::kListIsThere:
		{
			LobbyMatchList_t list = {(uint32)event.m_count};
			Answer(event.m_question, event.m_isGood ? &list : 0);
			break;
		}
		case OnlineEvent::kIsInLobby:
			if (event.m_question == g_lastCreated)
			{
				LobbyCreated_t created = {event.m_isGood ? k_EResultOK : k_EResultFail, event.m_lobby};
				Answer(event.m_question, &created);
			}
			else
			{
				LobbyEnter_t entered = {
					event.m_lobby, 0, false, event.m_isGood ? (uint32)k_EChatRoomEnterResponseSuccess : 0u};
				Answer(event.m_question, &entered);
			}
			break;
		case OnlineEvent::kTextsChanged:
			Tell(LobbyDataUpdate_t{event.m_lobby, event.m_lobby, 1});
			break;
		case OnlineEvent::kIsInvited:
			// (when there is none with that code it tries one that isn't there, and says so as the PC version does)
			Tell(GameLobbyJoinRequested_t{CSteamID(event.m_lobby ? event.m_lobby : kNoSuchLobby), CSteamID()});
			break;
		}
	}

	// ---- the next question for a list

	const int kMostFilters = 4;
	char g_filters[kMostFilters][2][64];
	int g_numFilters;

	// ---- the server of a race: what it says, it says at the next SteamAPI_RunCallbacks

	bool g_logsOn;
	const int kMostAtDoor = 16;
	CSteamID g_atDoor[kMostAtDoor]; // let in, but not told yet
	int g_numAtDoor;
} // namespace

// ---- answers

void SteamAnswers::Add(CCallbackBase* waiting, const void* kind)
{
	Put({waiting, kind, 0});
}

void SteamAnswers::Remove(CCallbackBase* waiting)
{
	for (int i = 0; i < g_numWaiting; ++i)
	{
		if (g_waiting[i].m_who == waiting)
		{
			g_waiting[i--] = g_waiting[--g_numWaiting];
		}
	}
}

SteamAPICall_t SteamAnswers::AskEmptyBoard(BoardQuestion question)
{
	return OnlineIsOn() ? kIsBoard | ++g_numBoardQuestions << 2 | question : 0;
}

// A question with the number 0 is one that there is no answer to here, such as for a friend's ghost: it fails.
bool SteamAnswers::Await(CCallbackBase* waiting, SteamAPICall_t call)
{
	if (!OnlineIsOn())
	{
		return false;
	}
	Put({waiting, 0, call});
	return true;
}

void SteamAPI_RunCallbacks()
{
	if (!OnlineIsOn())
	{
		return;
	}
	OnlineEvent event;
	while (OnlineNextEvent(&event))
	{
		Take(event);
	}
	for (int left = g_numWaiting; left > 0; --left)
	{
		Answer(0, 0);
	}
	AnswerBoards();
	if (g_logsOn)
	{
		g_logsOn = false;
		Tell(SteamServersConnected_t());
	}
	while (g_numAtDoor)
	{
		Tell(ValidateAuthTicketResponse_t{g_atDoor[--g_numAtDoor], k_EAuthSessionResponseOK});
	}
}

// ---- the player

bool ISteamUser::BLoggedOn()
{
	return OnlineIsReady() != 0;
}

CSteamID ISteamUser::GetSteamID()
{
	return CSteamID(OnlineNumber());
}

const char* ISteamFriends::GetPersonaName()
{
	return OnlineName();
}

const char* ISteamFriends::GetFriendPersonaName(CSteamID player)
{
	return OnlineNameOf(player.ConvertToUint64());
}

void ISteamFriends::ActivateGameOverlay(const char* page)
{
	if (!strcmp(page, "LobbyInvite") || !strcmp(page, "Friends")) // (there is no list of friends to show)
	{
		OnlineInvite();
	}
}

// ---- lobbies

void ISteamMatchmaking::AddRequestLobbyListStringFilter(const char* name, const char* text, ELobbyComparison)
{
	if (g_numFilters < kMostFilters)
	{
		char(*const filter)[64] = g_filters[g_numFilters++];
		snprintf(filter[0], sizeof filter[0], "%s", name);
		snprintf(filter[1], sizeof filter[1], "%s", text);
	}
}

// (a lobby's numbers are texts too)
void ISteamMatchmaking::AddRequestLobbyListNumericalFilter(const char* name, int number, ELobbyComparison comparison)
{
	char text[16];
	snprintf(text, sizeof text, "%d", number);
	AddRequestLobbyListStringFilter(name, text, comparison);
}

SteamAPICall_t ISteamMatchmaking::RequestLobbyList()
{
	const char* texts[2 * kMostFilters];
	for (int i = 0; i < 2 * g_numFilters; ++i)
	{
		texts[i] = g_filters[i / 2][i % 2];
	}
	const int count = g_numFilters;
	g_numFilters = 0;
	return OnlineAskForList(texts, count);
}

CSteamID ISteamMatchmaking::GetLobbyByIndex(int place)
{
	return CSteamID(OnlineLobbyInList(place));
}

SteamAPICall_t ISteamMatchmaking::CreateLobby(ELobbyType type, int most)
{
	return g_lastCreated = OnlineCreateLobby(type, most);
}

SteamAPICall_t ISteamMatchmaking::JoinLobby(CSteamID lobby)
{
	return OnlineJoinLobby(lobby.ConvertToUint64());
}

void ISteamMatchmaking::LeaveLobby(CSteamID lobby)
{
	OnlineLeave(lobby.ConvertToUint64());
}

int ISteamMatchmaking::GetNumLobbyMembers(CSteamID lobby)
{
	int count = 0;
	while (OnlineMember(lobby.ConvertToUint64(), count))
	{
		++count;
	}
	return count;
}

CSteamID ISteamMatchmaking::GetLobbyMemberByIndex(CSteamID lobby, int place)
{
	return CSteamID(OnlineMember(lobby.ConvertToUint64(), place));
}

CSteamID ISteamMatchmaking::GetLobbyOwner(CSteamID lobby)
{
	return CSteamID(OnlineOwner(lobby.ConvertToUint64()));
}

bool ISteamMatchmaking::SetLobbyMemberLimit(CSteamID lobby, int most)
{
	OnlineSetLimit(lobby.ConvertToUint64(), most);
	return true;
}

const char* ISteamMatchmaking::GetLobbyData(CSteamID lobby, const char* name)
{
	return OnlineLobbyText(lobby.ConvertToUint64(), name);
}

bool ISteamMatchmaking::SetLobbyData(CSteamID lobby, const char* name, const char* text)
{
	OnlineSetText(lobby.ConvertToUint64(), name, text);
	return true;
}

void ISteamMatchmaking::SetLobbyGameServer(CSteamID lobby, uint32, uint16, CSteamID server)
{
	OnlineSetGameServer(lobby.ConvertToUint64(), server.ConvertToUint64());
}

bool ISteamMatchmaking::GetLobbyGameServer(CSteamID lobby, uint32*, uint16*, CSteamID* server)
{
	*server = CSteamID(OnlineGameServer(lobby.ConvertToUint64()));
	return server->IsValid();
}

// ---- packets

bool ISteamNetworking::SendP2PPacket(CSteamID to, const void* data, uint32 size, EP2PSend how, int channel)
{
	return OnlineSend(to.ConvertToUint64(), m_isOfGameServer, channel, data, size, how >= k_EP2PSendReliable) != 0;
}

bool ISteamNetworking::IsP2PPacketAvailable(uint32* size, int channel)
{
	*size = OnlineNextSize(m_isOfGameServer, channel);
	return *size != 0;
}

bool ISteamNetworking::ReadP2PPacket(void* data, uint32 most, uint32* size, CSteamID* from, int channel)
{
	unsigned long long sender = 0;
	const bool isThere = OnlineNext(m_isOfGameServer, channel, data, most, size, &sender) != 0;
	*from = CSteamID(sender);
	return isThere;
}

// ---- the server of a race

bool SteamGameServer_Init(uint32, uint16, uint16, uint16, EServerMode, const char*)
{
	return OnlineIsOn() != 0;
}

CSteamID ISteamGameServer::GetSteamID()
{
	return CSteamID(OnlineNumber() | kIsGameServer);
}

void ISteamGameServer::LogOnAnonymous()
{
	g_logsOn = true;
}

EBeginAuthSessionResult ISteamGameServer::BeginAuthSession(const void*, int, CSteamID player)
{
	if (g_numAtDoor == kMostAtDoor || (player != CSteamID(OnlineNumber()) && !*OnlineNameOf(player.ConvertToUint64())))
	{
		return k_EBeginAuthSessionResultInvalidTicket;
	}
	g_atDoor[g_numAtDoor++] = player;
	return k_EBeginAuthSessionResultOK;
}
