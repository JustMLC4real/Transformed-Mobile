// Wwise's types, constants and structures. Part of ak_min.h.
#pragma once
#include "../windows.h"
#include <alloca.h>

// ---- numbers and names

typedef unsigned char AkUInt8;
typedef unsigned short AkUInt16;
typedef unsigned int AkUInt32;
typedef unsigned long long AkUInt64;
typedef signed char AkInt8;
typedef short AkInt16;
typedef int AkInt32;
typedef long long AkInt64;
typedef float AkReal32;
typedef wchar_t AkOSChar;
typedef uintptr_t AkUIntPtr;

// Wwise calls events, sounds, buses and so on by a number: a sum of the name (h_SndHash).
typedef AkUInt32 AkUniqueID;
typedef AkUInt32 AkArgumentValueID, AkAuxBusID, AkBankID, AkDeviceID, AkFileID, AkGameObjectID, AkPlayingID, AkRtpcID;
typedef AkUInt32 AkStateGroupID, AkStateID, AkSwitchGroupID, AkSwitchStateID;
typedef AkInt32 AkMemPoolId, AkTimeMs;
typedef AkInt8 AkPriority;
typedef AkReal32 AkRtpcValue;
typedef HANDLE AkFileHandle;

static const AkGameObjectID AK_INVALID_GAME_OBJECT = (AkGameObjectID)-1;
#define AK_INVALID_DEVICE_ID ((AkDeviceID)(-1))
#define AK_INVALID_POOL_ID (-1)
#define AK_INVALID_PLAYING_ID (0)
#define AK_DEFAULT_POOL_ID (-1)
#define AK_DEFAULT_PRIORITY 50

// ---- how a call went

enum AKRESULT
{
	AK_NotImplemented = 0,
	AK_Success = 1,
	AK_Fail = 2,
	AK_PartialSuccess = 3,
	AK_NoMoreData = 17,
	AK_InvalidLanguage = 21,
	AK_DataReady = 45,
	AK_NoDataReady = 46,
	AK_InsufficientMemory = 52,
	AK_Cancelled = 53,
	AK_FileNotFound = 66,
	AK_BankAlreadyLoaded = 69
};

// ---- small functions

#define AkAlloca(size) alloca(size)
#define AkMax(a, b) ((a) > (b) ? (a) : (b))
#define AkmmioFOURCC(a, b, c, d)                                                                                       \
	((AkUInt32)(AkUInt8)(a) | ((AkUInt32)(AkUInt8)(b) << 8) | ((AkUInt32)(AkUInt8)(c) << 16) |                         \
		((AkUInt32)(AkUInt8)(d) << 24))

// ---- places in the world

struct AkVector
{
	AkReal32 X, Y, Z;
};

struct AkSoundPosition
{
	AkVector Position, Orientation;
};

struct AkListenerPosition
{
	AkVector OrientationFront, OrientationTop, Position;
};

// ---- loudness

struct AkSpeakerVolumes
{
	AkReal32 fFrontLeft, fFrontRight, fCenter, fRearLeft, fRearRight, fLfe;
};

// how much of an object's sound goes to an extra bus, for the echo of a tunnel for instance
struct AkAuxSendValue
{
	AkAuxBusID auxBusID;
	AkReal32 fControlValue;
};

enum AkCurveInterpolation
{
	AkCurveInterpolation_Linear = 4
};

// ---- what the engine tells the game

// Those from AK_MusicPlayStarted on come with an AkMusicSyncCallbackInfo, the others with an AkEventCallbackInfo.
enum AkCallbackType
{
	AK_EndOfEvent = 1,
	AK_EndOfDynamicSequenceItem = 2,
	AK_Marker = 4,
	AK_Duration = 8,
	AK_MusicPlayStarted = 0x80,
	AK_MusicSyncBeat = 0x100,
	AK_MusicSyncBar = 0x200,
	AK_MusicSyncEntry = 0x400,
	AK_MusicSyncExit = 0x800,
	AK_MusicSyncGrid = 0x1000,
	AK_MusicSyncUserCue = 0x2000,
	AK_MusicSyncPoint = 0x4000,
	AK_MusicSyncAll = 0xFF00
};

struct AkCallbackInfo
{
	void* pCookie;
	AkGameObjectID gameObjID;
};

struct AkEventCallbackInfo : AkCallbackInfo
{
	AkPlayingID playingID;
	AkUniqueID eventID;
};

struct AkMusicSyncCallbackInfo : AkCallbackInfo
{
	AkPlayingID playingID;
	AkCallbackType musicSyncType;
	AkReal32 fBeatDuration, fBarDuration, fGridDuration, fGridOffset;
};

typedef void (*AkCallbackFunc)(AkCallbackType, AkCallbackInfo*);
typedef void (*AkBankCallbackFunc)(AkUInt32, AKRESULT, AkMemPoolId, void*);

// ---- settings: the game fills them in and nothing here reads them

typedef void (*AkAssertHook)(const char*, const char*, int);

enum AkSoundQuality
{
	AkSoundQuality_High,
	AkSoundQuality_Low
};

enum AkMemPoolAttributes
{
	AkNoAlloc = 0,
	AkMalloc = 1,
	AkFixedSizeBlocksMode = 8
};

struct AkThreadProperties
{
	int nPriority;
	DWORD dwAffinityMask;
	AkUInt32 uStackSize;
};

struct AkInitSettings
{
	AkAssertHook pfnAssertHook;
	AkUInt32 uMaxNumPaths, uMaxNumTransitions, uDefaultPoolSize;
	AkReal32 fDefaultPoolRatioThreshold;
	AkUInt32 uCommandQueueSize;
	AkMemPoolId uPrepareEventMemoryPoolID;
	bool bEnableGameSyncPreparation;
	AkUInt32 uMonitorPoolSize, uMonitorQueuePoolSize;
};

struct AkPlatformInitSettings
{
	HWND hWnd;
	AkThreadProperties threadLEngine, threadBankManager;
	AkUInt32 uLEngineDefaultPoolSize;
	AkReal32 fLEngineDefaultPoolRatioThreshold;
	AkUInt16 uNumRefillsInVoice;
	AkSoundQuality eAudioQuality;
	bool bGlobalFocus;
};

struct AkMusicSettings
{
	AkReal32 fStreamingLookAheadRatio;
};

struct AkMemSettings
{
	AkUInt32 uMaxNumPools;
};

struct AkStreamMgrSettings
{
	AkUInt32 uMemorySize;
};

#define AK_SCHEDULER_DEFERRED_LINED_UP 2

struct AkDeviceSettings
{
	void* pIOMemory;
	AkUInt32 uIOMemorySize, uIOMemoryAlignment, ePoolAttributes, uGranularity, uSchedulerTypeFlags;
	AkThreadProperties threadProperties;
	AkReal32 fTargetAutoStmBufferLength;
	AkUInt32 uMaxConcurrentIO;
	AkReal32 fMaxCacheRatio;
};
