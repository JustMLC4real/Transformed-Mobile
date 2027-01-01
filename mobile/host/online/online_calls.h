// What the game's side of playing together asks of the host: the functions of client.h in plain C. The game's stand-in for
// Steam is made of them (guest/src/runtime/steam_online.cpp). Both sides include this file.
//
// The player's choice comes in the environment:
//   SASRT_ONLINE         "wifi": with phones in the same network; "internet": by a server; else there is no playing together
//   SASRT_ONLINE_SERVER  for the internet: the server's name, and after a ':' its port if it isn't the usual one
//   SASRT_ONLINE_NAME    the player's name, with %20 for a space
//   SASRT_ONLINE_INVITE  what the lobby says to get a friend in, with # for its code; the lobby's text "invite" gives it
//   SASRT_ONLINE_CODE    the code of a friend's lobby, to go there at once
#pragma once

struct OnlineEvent
{
	enum Kind
	{
		kListIsThere,  // m_count lobbies
		kIsInLobby,	   // or not
		kTextsChanged, // of the lobby that the player is in
		kIsInvited	   // the friend's lobby was found
	};

	int m_kind;
	int m_isGood;
	unsigned int m_question;
	unsigned long long m_lobby;
	int m_count;
};

extern "C"
{
	int OnlineIsOn();	 // did the player choose it?
	int OnlineIsReady(); // and is there a server, or a network?
	unsigned long long OnlineNumber();
	const char* OnlineName();
	const char* OnlineNameOf(unsigned long long player);
	int OnlineNextEvent(OnlineEvent* event);

	// Questions; the event has the same number.
	unsigned int OnlineAskForList(const char* const* namesAndTexts, int count);
	unsigned int OnlineCreateLobby(int type, int most);
	unsigned int OnlineJoinLobby(unsigned long long lobby);

	// A text that is given stays good for the next few calls on the same thread.
	unsigned long long OnlineLobbyInList(int place);
	const char* OnlineLobbyText(unsigned long long lobby, const char* name);
	void OnlineLeave(unsigned long long lobby);
	void OnlineSetText(unsigned long long lobby, const char* name, const char* text);
	void OnlineSetLimit(unsigned long long lobby, int most);
	void OnlineSetGameServer(unsigned long long lobby, unsigned long long server);
	unsigned long long OnlineGameServer(unsigned long long lobby);
	unsigned long long OnlineOwner(unsigned long long lobby);
	unsigned long long OnlineMember(unsigned long long lobby, int place); // 0 past the last one

	int OnlineSend(unsigned long long to, int isFromGameServer, int channel, const void* data, unsigned int size, int hasToArrive);
	unsigned int OnlineNextSize(int isForGameServer, int channel);
	int OnlineNext(int isForGameServer, int channel, void* data, unsigned int most, unsigned int* size, unsigned long long* from);

	void OnlineInvite(); // the player wants to send a friend the lobby's code
}
