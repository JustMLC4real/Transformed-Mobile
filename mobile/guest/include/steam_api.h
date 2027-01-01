// A stand-in for Steamworks, the interface of Steam, as far as the game calls it: written from those calls, nothing of
// Valve's is here. The names are Steam's, and so are the values and sizes that the game counts on.
//
// There is no Steam on the phone. The game hears that it runs, and that there are no friends, voices, leaderboards or
// bought extras. Two things do work: the remote storage keeps the save game on the device
// (guest/src/runtime/steam_storage.cpp); and lobbies, the server of a race and sending packets go by a network of the
// port's own (guest/src/runtime/steam_online.cpp, host/online). For that the player has to choose it at the start; else the
// game hears that the player is not logged on.
#pragma once
#include <stddef.h>

// ---- numbers

typedef unsigned char uint8;
typedef unsigned short uint16;
typedef int int32;
typedef unsigned int uint32;
typedef unsigned long long uint64;

typedef uint32 AppId_t, HAuthTicket;
typedef uint64 SteamAPICall_t; // a question that is answered later
typedef uint64 SteamLeaderboard_t, SteamLeaderboardEntries_t;
typedef uint64 UGCHandle_t; // a file that a player shared: a ghost to race against
#define k_UGCHandleInvalid 0xffffffffffffffffull

// a player, or a lobby
class CSteamID
{
	uint64 m_id;

public:
	CSteamID() : m_id(0) {}

	CSteamID(uint64 id) : m_id(id) {}

	uint64 ConvertToUint64() const { return m_id; }

	bool IsValid() const { return m_id != 0; }

	bool operator==(const CSteamID& other) const { return m_id == other.m_id; }

	bool operator!=(const CSteamID& other) const { return m_id != other.m_id; }
};

enum EResult
{
	k_EResultOK = 1,
	k_EResultFail = 2,
	k_EResultInvalidParam = 8,
	k_EResultBusy = 10
};

// ---- answers. Sizes as in Steamworks (a table of functions, flags, the kind of answer, the object, the member
// function): the game's classes that hold one keep their layout

class CCallbackBase
{
public:
	virtual void Run(void*) {}

	virtual void Run(void*, bool, SteamAPICall_t) {}

	virtual int GetCallbackSizeBytes() { return 0; }

	uint8 m_nCallbackFlags;
	int m_iCallback;
};

// Who waits for which answer (steam_online.cpp). What kind something told unasked is, is the address of a variable.
namespace SteamAnswers
{
	void Add(CCallbackBase* waiting, const void* kind);
	void Remove(CCallbackBase* waiting);
	bool Await(CCallbackBase* waiting, SteamAPICall_t call); // false when nobody plays online: then nothing ever comes

	enum BoardQuestion
	{
		kFindBoard = 1,
		kReadBoard,
		kWriteBoard
	};

	SteamAPICall_t AskEmptyBoard(BoardQuestion question); // 0 when nobody plays online

	template <class P>
	const void* KindOf()
	{
		static const char s_kind = 0;
		return &s_kind;
	}
} // namespace SteamAnswers

// something that Steam tells unasked
template <class T, class P, bool IsServer = false>
class CCallback : public CCallbackBase
{
public:
	typedef void (T::*Fn)(P*);
	T* m_pObj;
	Fn m_fn;

	CCallback(T* object, Fn function) : m_pObj(object), m_fn(function)
	{
		SteamAnswers::Add(this, SteamAnswers::KindOf<P>());
	}

	CCallback(const CCallback&) = delete;
	CCallback& operator=(const CCallback&) = delete;

	~CCallback() { SteamAnswers::Remove(this); }

	void Register(T* object, Fn function)
	{
		m_pObj = object;
		m_fn = function;
	}

	void Run(void* told) override { (m_pObj->*m_fn)(static_cast<P*>(told)); }
};

// the answer to a question
template <class T, class P>
class CCallResult : public CCallbackBase
{
public:
	typedef void (T::*Fn)(P*, bool);
	SteamAPICall_t m_hAPICall;
	T* m_pObj;
	Fn m_fn;
	bool m_isActive;

	CCallResult() : m_hAPICall(0), m_pObj(0), m_fn(0), m_isActive(false) {}

	CCallResult(const CCallResult&) = delete;
	CCallResult& operator=(const CCallResult&) = delete;

	~CCallResult() { Cancel(); }

	void Set(SteamAPICall_t call, T* object, Fn function)
	{
		Cancel();
		m_hAPICall = call;
		m_pObj = object;
		m_fn = function;
		m_isActive = SteamAnswers::Await(this, call);
	}

	bool IsActive() const { return m_isActive; }

	void Cancel()
	{
		if (m_isActive)
		{
			SteamAnswers::Remove(this);
			m_isActive = false;
		}
	}

	// (without an answer the question has failed)
	void Run(void* answer, bool hasFailed, SteamAPICall_t) override
	{
		P nothing = {};
		m_isActive = false;
		(m_pObj->*m_fn)(answer ? static_cast<P*>(answer) : &nothing, hasFailed || !answer);
	}
};

// ---- the player, and talking to others

enum EVoiceResult
{
	k_EVoiceResultOK,
	k_EVoiceResultNotInitialized,
	k_EVoiceResultNotRecording,
	k_EVoiceResultNoData
};

struct GameOverlayActivated_t
{
	uint8 m_bActive;
};

struct ISteamUser
{
	bool BLoggedOn();
	CSteamID GetSteamID();

	// (the service knows who is who, so there is nothing to show)
	HAuthTicket GetAuthSessionTicket(void*, int, uint32* size)
	{
		*size = 0;
		return 1;
	}

	void CancelAuthTicket(HAuthTicket) {}

	void StartVoiceRecording() {}

	void StopVoiceRecording() {}

	template <class... Any>
	EVoiceResult GetAvailableVoice(uint32* size, Any...)
	{
		*size = 0;
		return k_EVoiceResultNoData;
	}

	template <class... Any>
	EVoiceResult GetVoice(Any...)
	{
		return k_EVoiceResultNoData;
	}

	template <class... Any>
	EVoiceResult DecompressVoice(Any...)
	{
		return k_EVoiceResultNoData;
	}
};

enum EPersonaState
{
	k_EPersonaStateOffline,
	k_EPersonaStateOnline
};

enum EFriendFlags
{
	k_EFriendFlagImmediate = 4
};

struct ISteamFriends
{
	const char* GetPersonaName();

	bool SetRichPresence(const char*, const char*) { return true; }

	int GetFriendCount(int) { return 0; }

	CSteamID GetFriendByIndex(int, int) { return CSteamID(); }

	const char* GetFriendPersonaName(CSteamID player);

	EPersonaState GetFriendPersonaState(CSteamID) { return k_EPersonaStateOffline; }

	void ActivateGameOverlay(const char* page);
};

// ---- the game itself

// The Collection, the only way the shop sells the game, comes with Metal Sonic, Outrun Bay and Ryo Hazuki.
// The Yogscast character is sold separately, and there is nobody to ask whether the player bought it.
struct ISteamApps
{
	enum
	{
		kMetalSonicAndOutrun = 229660,
		kRyoHazuki = 271030
	};

	bool BIsSubscribedApp(AppId_t app) { return app == kMetalSonicAndOutrun || app == kRyoHazuki; }

	const char* GetCurrentGameLanguage() { return ""; }
};

struct ISteamUtils
{
	AppId_t GetAppID() { return 212480; } // the game's own number in Steam's shop
};

// ---- achievements and leaderboards

enum ELeaderboardDataRequest
{
	k_ELeaderboardDataRequestGlobal,
	k_ELeaderboardDataRequestGlobalAroundUser,
	k_ELeaderboardDataRequestFriends
};

enum ELeaderboardSortMethod
{
	k_ELeaderboardSortMethodNone,
	k_ELeaderboardSortMethodAscending,
	k_ELeaderboardSortMethodDescending
};

enum ELeaderboardDisplayType
{
	k_ELeaderboardDisplayTypeNone,
	k_ELeaderboardDisplayTypeNumeric,
	k_ELeaderboardDisplayTypeTimeSeconds,
	k_ELeaderboardDisplayTypeTimeMilliSeconds
};

enum ELeaderboardUploadScoreMethod
{
	k_ELeaderboardUploadScoreMethodNone,
	k_ELeaderboardUploadScoreMethodKeepBest,
	k_ELeaderboardUploadScoreMethodForceUpdate
};

struct UserStatsReceived_t
{
	uint64 m_nGameID;
	EResult m_eResult;
	CSteamID m_steamIDUser;
};

struct UserStatsStored_t
{
	uint64 m_nGameID;
	EResult m_eResult;
};

struct UserAchievementStored_t
{
	uint64 m_nGameID;
	bool m_bGroupAchievement;
	char m_rgchAchievementName[128];
	uint32 m_nCurProgress, m_nMaxProgress;
};

struct LeaderboardFindResult_t
{
	SteamLeaderboard_t m_hSteamLeaderboard;
	uint8 m_bLeaderboardFound;
};

struct LeaderboardScoresDownloaded_t
{
	SteamLeaderboard_t m_hSteamLeaderboard;
	SteamLeaderboardEntries_t m_hSteamLeaderboardEntries;
	int m_cEntryCount;
};

struct LeaderboardScoreUploaded_t
{
	uint8 m_bSuccess;
	SteamLeaderboard_t m_hSteamLeaderboard;
	int32 m_nScore;
	uint8 m_bScoreChanged;
	int m_nGlobalRankNew, m_nGlobalRankPrevious;
};

struct LeaderboardUGCSet_t
{
	EResult m_eResult;
	SteamLeaderboard_t m_hSteamLeaderboard;
};

struct LeaderboardEntry_t
{
	CSteamID m_steamIDUser;
	int32 m_nGlobalRank, m_nScore, m_cDetails;
	UGCHandle_t m_hUGC;
};

struct ISteamUserStats
{
	bool RequestCurrentStats() { return false; }

	bool StoreStats() { return true; }

	uint32 GetNumAchievements() { return 0; }

	const char* GetAchievementName(uint32) { return ""; }

	const char* GetAchievementDisplayAttribute(const char*, const char*) { return ""; }

	bool SetAchievement(const char*) { return true; }

	bool ClearAchievement(const char*) { return true; }

	bool GetAchievement(const char*, bool* isAchieved)
	{
		*isAchieved = false;
		return true;
	}

	const char* GetLeaderboardName(SteamLeaderboard_t) { return ""; }

	int GetLeaderboardEntryCount(SteamLeaderboard_t) { return 0; }

	SteamAPICall_t AttachLeaderboardUGC(SteamLeaderboard_t, UGCHandle_t) { return 0; }

	// Who plays online finds all leaderboards, but nobody is on them: where one can't be read, the game's menu for
	// finding others waits for ever.
	template <class... Any>
	SteamAPICall_t FindOrCreateLeaderboard(Any...)
	{
		return SteamAnswers::AskEmptyBoard(SteamAnswers::kFindBoard);
	}

	template <class... Any>
	SteamAPICall_t DownloadLeaderboardEntries(Any...)
	{
		return SteamAnswers::AskEmptyBoard(SteamAnswers::kReadBoard);
	}

	template <class... Any>
	bool GetDownloadedLeaderboardEntry(Any...)
	{
		return false;
	}

	template <class... Any>
	SteamAPICall_t UploadLeaderboardScore(Any...)
	{
		return SteamAnswers::AskEmptyBoard(SteamAnswers::kWriteBoard);
	}
};

// ---- files that Steam keeps for the player

struct RemoteStorageFileShareResult_t
{
	EResult m_eResult;
	UGCHandle_t m_hFile;
};

struct RemoteStorageDownloadUGCResult_t
{
	EResult m_eResult;
	UGCHandle_t m_hFile;
	AppId_t m_nAppID;
	int32 m_nSizeInBytes;
	char* m_pchFileName;
	uint64 m_ulSteamIDOwner;
};

struct ISteamRemoteStorage
{
	// the save game (guest/src/runtime/steam_storage.cpp)
	bool FileWrite(const char* name, const void* data, int32 size);
	int32 FileRead(const char* name, void* data, int32 size); // gives how much was read
	bool FileExists(const char* name);
	bool FileDelete(const char* name);
	int32 GetFileCount(); // looks at the folder, for GetFileNameAndSize to go through
	const char* GetFileNameAndSize(int number, int32* size);

	bool GetQuota(int32* total, int32* available)
	{
		*total = *available = 100 << 20;
		return true;
	}

	// files of others
	SteamAPICall_t FileShare(const char*) { return 0; }

	template <class... Any>
	SteamAPICall_t UGCDownload(Any...)
	{
		return 0;
	}

	template <class... Any>
	int32 UGCRead(Any...)
	{
		return 0;
	}
};

// ---- finding others to race against: lobbies

enum ELobbyType
{
	k_ELobbyTypePrivate,
	k_ELobbyTypeFriendsOnly,
	k_ELobbyTypePublic,
	k_ELobbyTypeInvisible
};

enum ELobbyComparison
{
	k_ELobbyComparisonEqual = 0
};

enum ELobbyDistanceFilter
{
	k_ELobbyDistanceFilterClose,
	k_ELobbyDistanceFilterDefault,
	k_ELobbyDistanceFilterFar,
	k_ELobbyDistanceFilterWorldwide
};

enum EChatRoomEnterResponse
{
	k_EChatRoomEnterResponseSuccess = 1
};

enum EChatMemberStateChange
{
	k_EChatMemberStateChangeEntered = 1,
	k_EChatMemberStateChangeLeft = 2,
	k_EChatMemberStateChangeDisconnected = 4,
	k_EChatMemberStateChangeKicked = 8,
	k_EChatMemberStateChangeBanned = 16
};

struct LobbyMatchList_t
{
	uint32 m_nLobbiesMatching;
};

struct LobbyDataUpdate_t
{
	uint64 m_ulSteamIDLobby, m_ulSteamIDMember;
	uint8 m_bSuccess;
};

struct LobbyCreated_t
{
	EResult m_eResult;
	uint64 m_ulSteamIDLobby;
};

struct LobbyEnter_t
{
	uint64 m_ulSteamIDLobby;
	uint32 m_rgfChatPermissions;
	bool m_bLocked;
	uint32 m_EChatRoomEnterResponse;
};

struct LobbyChatUpdate_t
{
	uint64 m_ulSteamIDLobby, m_ulSteamIDUserChanged, m_ulSteamIDMakingChange;
	uint32 m_rgfChatMemberStateChange;
};

struct LobbyGameCreated_t
{
	uint64 m_ulSteamIDLobby, m_ulSteamIDGameServer;
	uint32 m_unIP;
	uint16 m_usPort;
};

struct GameLobbyJoinRequested_t
{
	CSteamID m_steamIDLobby, m_steamIDFriend;
};

struct ISteamMatchmaking
{
	// (for the next RequestLobbyList)
	void AddRequestLobbyListStringFilter(const char* name, const char* text, ELobbyComparison);
	void AddRequestLobbyListNumericalFilter(const char* name, int number, ELobbyComparison);

	void AddRequestLobbyListDistanceFilter(ELobbyDistanceFilter) {}

	SteamAPICall_t RequestLobbyList();
	CSteamID GetLobbyByIndex(int place);
	SteamAPICall_t CreateLobby(ELobbyType type, int most);
	SteamAPICall_t JoinLobby(CSteamID lobby);
	void LeaveLobby(CSteamID lobby);
	int GetNumLobbyMembers(CSteamID lobby);
	CSteamID GetLobbyMemberByIndex(CSteamID lobby, int place);
	CSteamID GetLobbyOwner(CSteamID lobby);
	bool SetLobbyMemberLimit(CSteamID lobby, int most);
	const char* GetLobbyData(CSteamID lobby, const char* name);
	bool SetLobbyData(CSteamID lobby, const char* name, const char* text);

	bool RequestLobbyData(CSteamID) { return false; } // (it comes with the list)

	void SetLobbyGameServer(CSteamID lobby, uint32 address, uint16 port, CSteamID server);
	bool GetLobbyGameServer(CSteamID lobby, uint32* address, uint16* port, CSteamID* server);
};

// ---- sending to other players

enum EP2PSend
{
	k_EP2PSendUnreliable,
	k_EP2PSendUnreliableNoDelay,
	k_EP2PSendReliable,
	k_EP2PSendReliableWithBuffering
};

struct P2PSessionRequest_t
{
	CSteamID m_steamIDRemote;
};

struct P2PSessionConnectFail_t
{
	CSteamID m_steamIDRemote;
	uint8 m_eP2PSessionError;
};

struct P2PSessionState_t
{
	uint8 m_bConnectionActive, m_bConnecting, m_eP2PSessionError, m_bUsingRelay;
	int32 m_nBytesQueuedForSend, m_nPacketsQueuedForSend;
	uint32 m_nRemoteIP;
	uint16 m_nRemotePort;
};

struct ISteamNetworking
{
	const bool m_isOfGameServer; // has the packets of the race's server; else the player's

	explicit ISteamNetworking(bool isOfGameServer = false) : m_isOfGameServer(isOfGameServer) {}

	bool SendP2PPacket(CSteamID to, const void* data, uint32 size, EP2PSend how, int channel = 0);
	bool IsP2PPacketAvailable(uint32* size, int channel = 0);
	bool ReadP2PPacket(void* data, uint32 most, uint32* size, CSteamID* from, int channel = 0);

	// Who is in the lobby may send.
	bool AcceptP2PSessionWithUser(CSteamID) { return true; }

	bool CloseP2PSessionWithUser(CSteamID) { return true; }

	// Nobody's address is known here.
	bool GetP2PSessionState(CSteamID, P2PSessionState_t* state)
	{
		*state = P2PSessionState_t();
		return false;
	}
};

// ---- being the server of a race

enum EServerMode
{
	eServerModeInvalid,
	eServerModeNoAuthentication,
	eServerModeAuthentication,
	eServerModeAuthenticationAndSecure
};

enum EBeginAuthSessionResult
{
	k_EBeginAuthSessionResultOK,
	k_EBeginAuthSessionResultInvalidTicket
};

enum EAuthSessionResponse
{
	k_EAuthSessionResponseOK,
	k_EAuthSessionResponseUserNotConnectedToSteam
};

struct SteamServersConnected_t
{
};

struct SteamServerConnectFailure_t
{
	EResult m_eResult;
};

struct SteamServersDisconnected_t
{
	EResult m_eResult;
};

struct GSPolicyResponse_t
{
	uint8 m_bSecure;
};

struct ValidateAuthTicketResponse_t
{
	CSteamID m_SteamID;
	EAuthSessionResponse m_eAuthSessionResponse;
};

struct ISteamGameServer
{
	CSteamID GetSteamID();
	void LogOnAnonymous();

	void LogOff() {}

	bool BLoggedOn() { return false; }

	bool BSecure() { return true; }

	// Lets those in who are in the lobby.
	EBeginAuthSessionResult BeginAuthSession(const void* ticket, int size, CSteamID player);

	void EndAuthSession(CSteamID) {}

	bool BUpdateUserData(CSteamID, const char*, uint32) { return false; }

	void SetProduct(const char*) {}

	void SetGameDescription(const char*) {}

	void SetModDir(const char*) {}

	void SetServerName(const char*) {}

	void SetMapName(const char*) {}

	void SetMaxPlayerCount(int) {}

	void SetBotPlayerCount(int) {}

	void SetPasswordProtected(bool) {}

	void EnableHeartbeats(bool) {}
};

// (the game only asks whether it is there)
struct ISteamClient
{
};

// ---- where the game gets all of these

#define SL_STEAM_INTERFACE(Interface, Get)                                                                             \
	inline Interface* Get()                                                                                            \
	{                                                                                                                  \
		static Interface s_instance;                                                                                   \
		return &s_instance;                                                                                            \
	}
SL_STEAM_INTERFACE(ISteamClient, SteamClient)
SL_STEAM_INTERFACE(ISteamUser, SteamUser)
SL_STEAM_INTERFACE(ISteamFriends, SteamFriends)
SL_STEAM_INTERFACE(ISteamApps, SteamApps)
SL_STEAM_INTERFACE(ISteamUtils, SteamUtils)
SL_STEAM_INTERFACE(ISteamUserStats, SteamUserStats)
SL_STEAM_INTERFACE(ISteamRemoteStorage, SteamRemoteStorage)
SL_STEAM_INTERFACE(ISteamMatchmaking, SteamMatchmaking)
SL_STEAM_INTERFACE(ISteamNetworking, SteamNetworking)
SL_STEAM_INTERFACE(ISteamGameServer, SteamGameServer)

inline bool SteamAPI_Init()
{
	return true;
}

inline ISteamNetworking* SteamGameServerNetworking()
{
	static ISteamNetworking s_instance(true);
	return &s_instance;
}

// Gives the answers that have come since.
void SteamAPI_RunCallbacks();

bool SteamGameServer_Init(uint32 address, uint16 steamPort, uint16 gamePort, uint16 queryPort, EServerMode mode, const char* version);

inline void SteamGameServer_Shutdown() {}

inline void SteamGameServer_RunCallbacks() {}
