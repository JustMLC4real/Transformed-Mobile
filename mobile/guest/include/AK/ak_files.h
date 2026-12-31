// Wwise's memory and file streams. The host reads the sound files itself, so nothing here does anything: the game's own
// classes for it only have to compile. Part of ak_min.h.
#pragma once
#include "ak_types.h"

#define AKCOMPANYID_AUDIOKINETIC 0
#define AKCOMPANYID_AUDIOKINETIC_EXTERNAL 1
#define AKCODECID_BANK 0
#define AKCODECID_XMA 2
#define AKCODECID_VORBIS 4
#define AKCODECID_FILE_PACKAGE 11

// ---- a file, and reading from it

enum AkOpenMode
{
	AK_OpenModeRead,
	AK_OpenModeWrite,
	AK_OpenModeWriteOvrwr,
	AK_OpenModeReadWrite
};

struct AkFileSystemFlags
{
	AkUInt32 uCompanyID, uCodecID, uCustomParamSize;
	void* pCustomParam;
	bool bIsLanguageSpecific, bIsFromRSX;
	AkFileID uCacheID;
};

struct AkFileDesc
{
	AkInt64 iFileSize;
	AkUInt32 uSector, uCustomParamSize;
	void* pCustomParam;
	AkFileHandle hFile;
	AkDeviceID deviceID;
};

struct AkIoHeuristics
{
	AkReal32 fDeadline;
	AkPriority priority;
};

struct AkIOTransferInfo
{
	AkUInt64 uFilePosition;
	AkUInt32 uBufferSize, uRequestedSize;
};

struct AkAsyncIOTransferInfo;
typedef void (*AkIOCallback)(AkAsyncIOTransferInfo*, AKRESULT);

struct AkAsyncIOTransferInfo : AkIOTransferInfo
{
	AkIOCallback pCallback;
	void *pBuffer, *pCookie, *pUserData;
};

struct AkDeviceDesc
{
	AkDeviceID deviceID;
};

namespace AK
{
	// ---- memory

	// (the game's own: SlAudio_Wwise_Platform.cpp)
	void* AllocHook(size_t);
	void FreeHook(void*);
	void* VirtualAllocHook(void*, size_t, DWORD, DWORD);
	void VirtualFreeHook(void*, size_t, DWORD);

	namespace MemoryMgr
	{
		// clang-format off
		inline AKRESULT Init(AkMemSettings*) { return AK_Success; }
		inline bool IsInitialized() { return false; }
		inline void Term() {}
		inline AkMemPoolId CreatePool(void*, AkUInt32, AkUInt32, AkUInt32, AkUInt32 = 0) { return AK_INVALID_POOL_ID; }
		inline AKRESULT DestroyPool(AkMemPoolId) { return AK_Success; }
		inline AKRESULT CheckPoolId(AkMemPoolId) { return AK_Fail; }
		inline AKRESULT SetPoolName(AkMemPoolId, const AkOSChar*) { return AK_Success; }
		inline AkUInt32 GetPoolAttributes(AkMemPoolId) { return 0; }
		inline AkUInt32 GetBlockSize(AkMemPoolId) { return 0; }
		inline void* GetBlock(AkMemPoolId) { return 0; }
		inline AKRESULT ReleaseBlock(AkMemPoolId, void*) { return AK_Success; }
		inline void* Malloc(AkMemPoolId, size_t) { return 0; }
		inline AKRESULT Free(AkMemPoolId, void*) { return AK_Success; }

		// clang-format on
	} // namespace MemoryMgr

	// ---- streams

	struct IAkStdStream
	{
		virtual void Destroy() = 0;
		virtual void* GetFileDescriptor() = 0;
		virtual AkUInt32 GetBlockSize() = 0;
		virtual AKRESULT Read(void*, AkUInt32, bool, AkPriority, AkReal32, AkUInt32&) = 0;
		virtual AKRESULT SetStreamName(const AkOSChar*) = 0;
	};

	struct IAkStreamMgr
	{
		static IAkStreamMgr* Get() { return 0; }

		virtual void Destroy() = 0;
		virtual AKRESULT CreateStd(const AkOSChar*, AkFileSystemFlags*, AkOpenMode, IAkStdStream*&, bool) = 0;
		virtual AKRESULT CreateStd(AkFileID, AkFileSystemFlags*, AkOpenMode, IAkStdStream*&, bool) = 0;
	};

	namespace StreamMgr
	{
		// The game derives its own file reader from these four.
		struct IAkFileLocationResolver
		{
			virtual ~IAkFileLocationResolver() {}

			virtual AKRESULT Open(const AkOSChar*, AkOpenMode, AkFileSystemFlags*, bool&, AkFileDesc&) = 0;
			virtual AKRESULT Open(AkFileID, AkOpenMode, AkFileSystemFlags*, bool&, AkFileDesc&) = 0;
		};

		struct IAkLowLevelIOHook
		{
			virtual ~IAkLowLevelIOHook() {}

			virtual AKRESULT Close(AkFileDesc&) = 0;
			virtual AkUInt32 GetBlockSize(AkFileDesc&) = 0;
			virtual void GetDeviceDesc(AkDeviceDesc&) = 0;
			virtual AkUInt32 GetDeviceData() = 0;
		};

		struct IAkIOHookBlocking : IAkLowLevelIOHook
		{
			virtual AKRESULT Read(AkFileDesc&, const AkIoHeuristics&, void*, AkIOTransferInfo&) = 0;
			virtual AKRESULT Write(AkFileDesc&, const AkIoHeuristics&, void*, AkIOTransferInfo&) = 0;
		};

		struct IAkIOHookDeferred : IAkLowLevelIOHook
		{
			virtual AKRESULT Read(AkFileDesc&, const AkIoHeuristics&, AkAsyncIOTransferInfo&) = 0;
			virtual AKRESULT Write(AkFileDesc&, const AkIoHeuristics&, AkAsyncIOTransferInfo&) = 0;
			virtual void Cancel(AkFileDesc&, AkAsyncIOTransferInfo&, bool&) = 0;
		};

		// clang-format off
		inline IAkStreamMgr* Create(const AkStreamMgrSettings&) { return 0; }
		inline void GetDefaultSettings(AkStreamMgrSettings& settings) { memset(&settings, 0, sizeof(settings)); }
		inline void GetDefaultDeviceSettings(AkDeviceSettings& settings) { memset(&settings, 0, sizeof(settings)); }
		inline IAkFileLocationResolver* GetFileLocationResolver() { return 0; }
		inline void SetFileLocationResolver(IAkFileLocationResolver*) {}
		inline AkDeviceID CreateDevice(const AkDeviceSettings&, IAkLowLevelIOHook*) { return AK_INVALID_DEVICE_ID; }
		inline AKRESULT DestroyDevice(AkDeviceID) { return AK_Success; }

		// ---- the language of the speech: SetCurrentLanguage does something (guest/src/runtime/sound.cpp)

		typedef void (*AkLanguageChangeHandler)(const AkOSChar*, void*);
		AKRESULT SetCurrentLanguage(const AkOSChar*);
		inline const AkOSChar* GetCurrentLanguage() { return L""; }
		inline AKRESULT AddLanguageChangeObserver(AkLanguageChangeHandler, void*) { return AK_Success; }
		inline void RemoveLanguageChangeObserver(void*) {}

		// clang-format on
	} // namespace StreamMgr
} // namespace AK
