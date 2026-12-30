// The part of the stand-in for Wwise (guest/include/AK) that calls back into the game. As in the original it does that
// from the game's own sound thread, which calls RenderAudio over and over: the host only gives what has to be told.
#include <AK/ak_min.h>

namespace
{
	// AkCallbackType: from here on they are about music, and come with other information
	const AkUInt32 kFirstOfMusic = AK_MusicPlayStarted;

	// a bank that was loaded or unloaded, and that the game has yet to hear about
	struct Waiting
	{
		AkUInt32 id, result;
		AkBankCallbackFunc call;
		void* cookie;
	};

	const int kMostBanks = 256;
	Waiting s_banks[kMostBanks];
	int s_bankCount;

	CRITICAL_SECTION* Lock()
	{
		static CRITICAL_SECTION s_lock;
		static bool s_made = (InitializeCriticalSection(&s_lock), true);
		return s_made ? &s_lock : 0;
	}

	struct Hold
	{
		Hold() { EnterCriticalSection(Lock()); }

		~Hold() { LeaveCriticalSection(Lock()); }
	};

	void CallBackAboutBanks()
	{
		while (s_bankCount)
		{
			const Waiting first = s_banks[0];
			--s_bankCount;
			for (int i = 0; i < s_bankCount; ++i)
			{
				s_banks[i] = s_banks[i + 1];
			}
			first.call(first.id, (AKRESULT)first.result, AK_DEFAULT_POOL_ID, first.cookie);
		}
	}
} // namespace

namespace AK
{
	namespace SoundEngine
	{
		AkCallbackFunc g_eventCallback;

		AKRESULT Banked(AkUInt32 id, int what, AkBankCallbackFunc callback, void* cookie)
		{
			const int result = what == kOnlyCallBack ? AK_Success : h_SndBank(id, what);
			if (result != AK_Success && result != AK_BankAlreadyLoaded)
			{
				return AK_Fail;
			}
			Hold hold;
			if (callback && s_bankCount < kMostBanks)
			{
				Waiting& waiting = s_banks[s_bankCount++];
				waiting.id = id;
				waiting.result = result;
				waiting.call = callback;
				waiting.cookie = cookie;
			}
			return AK_Success;
		}

		AKRESULT RenderAudio()
		{
			h_SndCommit();
			Hold hold;
			CallBackAboutBanks();
			AkTold told;
			while (h_SndTake(&told))
			{
				if (!g_eventCallback || !told.cookie)
				{
					continue;
				}
				if (told.type < kFirstOfMusic)
				{
					AkEventCallbackInfo info;
					info.pCookie = (void*)told.cookie;
					info.gameObjID = told.object;
					info.playingID = told.play;
					info.eventID = told.event;
					g_eventCallback((AkCallbackType)told.type, &info);
				}
				else
				{
					AkMusicSyncCallbackInfo info;
					info.pCookie = (void*)told.cookie;
					info.gameObjID = told.object;
					info.playingID = told.play;
					info.musicSyncType = (AkCallbackType)told.type;
					info.fBeatDuration = told.beat;
					info.fBarDuration = told.bar;
					info.fGridDuration = told.grid;
					info.fGridOffset = told.offset;
					g_eventCallback((AkCallbackType)told.type, &info);
				}
			}
			return AK_Success;
		}

		void Cancel(void* cookie, AkPlayingID play)
		{
			Hold hold;
			if (cookie)
			{
				int kept = 0;
				for (int i = 0; i < s_bankCount; ++i)
				{
					if (s_banks[i].cookie != cookie)
					{
						s_banks[kept++] = s_banks[i];
					}
				}
				s_bankCount = kept;
			}
			h_SndForget(CookieNumber(cookie), play);
		}

		namespace DynamicSequence
		{
			// There is one list, lent to whoever has the lock: what is put in it goes straight to the host.
			static Playlist s_list;

			Playlist* LockPlaylist(AkPlayingID play)
			{
				EnterCriticalSection(Lock());
				s_list.m_id = play;
				return &s_list;
			}

			AKRESULT UnlockPlaylist(AkPlayingID)
			{
				LeaveCriticalSection(Lock());
				return AK_Success;
			}
		} // namespace DynamicSequence
	} // namespace SoundEngine

	namespace StreamMgr
	{
		// (the names of languages are plain ASCII)
		AKRESULT SetCurrentLanguage(const AkOSChar* wideName)
		{
			char name[64];
			int length = 0;
			for (; wideName[length] && length < 63; ++length)
			{
				name[length] = (char)wideName[length];
			}
			name[length] = 0;
			h_SndLanguage(name);
			return AK_Success;
		}
	} // namespace StreamMgr
} // namespace AK

// ---- Wwise's sum of a name, which the game's own tables have too: FNV-1 of the name in lower case. (The host has the
// one for names in bytes, h_SndHash.)

unsigned int AK::SoundEngine::GetIDFromString(const wchar_t* name)
{
	const unsigned int kStart = 2166136261u, kPrime = 16777619u;
	unsigned int sum = kStart;
	for (; *name; ++name)
	{
		unsigned letter = *name;
		if (letter >= 'A' && letter <= 'Z')
		{
			letter += 'a' - 'A';
		}
		sum = sum * kPrime ^ (unsigned char)letter;
	}
	return sum;
}
