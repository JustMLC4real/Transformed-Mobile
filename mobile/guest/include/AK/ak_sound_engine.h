// AK::SoundEngine and what belongs to it: playing sounds. Each function passes its call on to the host (ak_host.h);
// what calls back into the game is in guest/src/runtime/sound.cpp. Part of ak_min.h.
#pragma once
#include "ak_types.h"
#include "ak_host.h"

namespace AK
{
	namespace MusicEngine
	{
		inline AKRESULT Init(AkMusicSettings*)
		{
			return AK_Success;
		}

		inline void GetDefaultInitSettings(AkMusicSettings& settings)
		{
			settings.fStreamingLookAheadRatio = 1;
		}

		inline void Term() {}
	} // namespace MusicEngine

	// the shaking of a game pad by events
	namespace MotionEngine
	{
		template <class... Any>
		inline AKRESULT RegisterMotionDevice(Any...)
		{
			return AK_Success;
		}

		inline AKRESULT AddPlayerMotionDevice(AkUInt8 player, AkUInt32, AkUInt32)
		{
			h_SndShaker(player, 1, -1);
			return AK_Success;
		}

		inline void RemovePlayerMotionDevice(AkUInt8 player, AkUInt32, AkUInt32)
		{
			h_SndShaker(player, 0, -1);
		}

		inline void SetPlayerListener(AkUInt8 player, AkUInt8 listener)
		{
			h_SndShaker(player, -1, listener);
		}

		inline void SetPlayerVolume(AkUInt8, AkReal32) {} // (the game only ever says 1)
	} // namespace MotionEngine

	namespace SoundEngine
	{
		// ---- what is in guest/src/runtime/sound.cpp

		// The game has one function for everything it wants to be told, so one is kept: the last that was given.
		extern AkCallbackFunc g_eventCallback;

		// carries out the calls since the last time, then makes the callbacks that are due
		AKRESULT RenderAudio();

		// Loads or unloads a bank at once. RenderAudio tells the game about it: its own loading waits for that.
		const int kUnloadBank = 0, kLoadBank = 1, kOnlyCallBack = 2;
		AKRESULT Banked(AkUInt32 bank, int what, AkBankCallbackFunc callback, void* cookie);

		// no more callbacks with this cookie, or of this play (0: none)
		void Cancel(void* cookie, AkPlayingID play);

		inline AkUInt64 CookieNumber(void* cookie)
		{
			return (AkUInt64)cookie;
		}

		// ---- starting and stopping. The game starts the host's engine itself (SlAudio_Wwise.cpp, h_SndStart)

		inline AKRESULT Init(AkInitSettings*, AkPlatformInitSettings*)
		{
			return AK_Fail;
		}

		inline bool IsInitialized()
		{
			return false;
		}

		inline void Term() {}

		inline void GetDefaultInitSettings(AkInitSettings& settings)
		{
			memset(&settings, 0, sizeof(settings));
		}

		inline void GetDefaultPlatformInitSettings(AkPlatformInitSettings& settings)
		{
			memset(&settings, 0, sizeof(settings));
		}

		template <class... Any>
		inline AKRESULT RegisterPlugin(Any...)
		{
			return AK_Success;
		}

		template <class... Any>
		inline AKRESULT RegisterCodec(Any...)
		{
			return AK_Success;
		}

		// ---- names

		inline AkUInt32 GetIDFromString(const char* name)
		{
			return h_SndHash(name);
		}

		AkUInt32 GetIDFromString(const AkOSChar*); // (guest/src/runtime/sound.cpp)

		// ---- banks

		enum PreparationType
		{
			Preparation_Load,
			Preparation_Unload
		};

		enum AkBankContent
		{
			AkBankContent_StructureOnly,
			AkBankContent_All
		};

		inline AKRESULT LoadBank(
			const char* name, AkBankCallbackFunc callback, void* cookie, AkMemPoolId, AkBankID& bank)
		{
			bank = h_SndHash(name);
			return Banked(bank, kLoadBank, callback, cookie);
		}

		inline AKRESULT UnloadBank(const char* name, AkBankCallbackFunc callback, void* cookie, AkMemPoolId* = 0)
		{
			return Banked(h_SndHash(name), kUnloadBank, callback, cookie);
		}

		inline AKRESULT PrepareBank(PreparationType type, const char* name, AkBankCallbackFunc callback, void* cookie,
			AkBankContent = AkBankContent_All)
		{
			return Banked(h_SndHash(name), type == Preparation_Load ? kLoadBank : kUnloadBank, callback, cookie);
		}

		// (the sounds of an event come with their bank: there is nothing to prepare)
		inline AKRESULT PrepareEvent(PreparationType, AkUniqueID*, AkUInt32, AkBankCallbackFunc callback, void* cookie)
		{
			return Banked(0, kOnlyCallBack, callback, cookie);
		}

		inline AKRESULT ClearPreparedEvents()
		{
			return AK_Success;
		}

		// ---- events

		inline AkPlayingID PostEvent(
			AkUniqueID event, AkGameObjectID object, AkUInt32 toldTypes, AkCallbackFunc callback, void* cookie)
		{
			g_eventCallback = callback;
			return h_SndPost(event, object, cookie ? toldTypes : 0, CookieNumber(cookie));
		}

		inline AkPlayingID PostEvent(
			const char* event, AkGameObjectID object, AkUInt32 toldTypes, AkCallbackFunc callback, void* cookie)
		{
			return PostEvent(h_SndHash(event), object, toldTypes, callback, cookie);
		}

		inline AKRESULT SeekOnEvent(AkUniqueID event, AkGameObjectID object, AkReal32 part, bool)
		{
			h_SndSeek(event, object, -1, part);
			return AK_Success;
		}

		inline AKRESULT SeekOnEvent(AkUniqueID event, AkGameObjectID object, AkTimeMs time, bool)
		{
			h_SndSeek(event, object, (int)(time < 0 ? 0 : time), -1);
			return AK_Success;
		}

		inline void StopAll(AkGameObjectID object)
		{
			h_SndStop(object);
		}

		inline void StopPlayingID(AkPlayingID play, AkTimeMs fade, AkCurveInterpolation)
		{
			h_SndStopPlay(play, (int)fade);
		}

		inline void CancelBankCallbackCookie(void* cookie)
		{
			Cancel(cookie, 0);
		}

		inline void CancelEventCallback(AkPlayingID play)
		{
			Cancel(0, play);
		}

		inline void CancelEventCallbackCookie(void* cookie)
		{
			Cancel(cookie, 0);
		}

		// ---- what the sounds depend on: parameters, switches of an object, states of the whole game

		inline AKRESULT SetRTPCValue(AkRtpcID parameter, AkRtpcValue value, AkGameObjectID object)
		{
			h_SndRtpc(parameter, object, value, 0);
			return AK_Success;
		}

		inline AKRESULT SetRTPCValue(const char* parameter, AkRtpcValue value, AkGameObjectID object)
		{
			h_SndRtpc(h_SndHash(parameter), object, value, 0);
			return AK_Success;
		}

		inline AKRESULT ResetRTPCValue(AkRtpcID parameter, AkGameObjectID object)
		{
			h_SndRtpc(parameter, object, 0, 1);
			return AK_Success;
		}

		inline AKRESULT SetSwitch(AkSwitchGroupID group, AkSwitchStateID value, AkGameObjectID object)
		{
			h_SndSwitch(group, value, object);
			return AK_Success;
		}

		inline AKRESULT SetState(AkStateGroupID group, AkStateID value)
		{
			h_SndState(group, value);
			return AK_Success;
		}

		// ---- the objects that make sound

		inline AKRESULT RegisterGameObj(AkGameObjectID object, const char* = 0)
		{
			h_SndObject(object, 1);
			return AK_Success;
		}

		inline AKRESULT UnregisterGameObj(AkGameObjectID object)
		{
			h_SndObject(object, 0);
			return AK_Success;
		}

		inline AKRESULT SetPosition(AkGameObjectID object, const AkSoundPosition& position, AkUInt32 = 0)
		{
			h_SndPosition(object, &position.Position.X);
			return AK_Success;
		}

		inline AKRESULT SetAttenuationScalingFactor(AkGameObjectID object, float scale)
		{
			h_SndObjectScale(object, scale);
			return AK_Success;
		}

		inline AKRESULT SetObjectObstructionAndOcclusion(
			AkGameObjectID object, AkUInt32 listener, float obstruction, float occlusion)
		{
			h_SndObjectBlocked(object, listener, obstruction, occlusion);
			return AK_Success;
		}

		inline AKRESULT SetGameObjectAuxSendValues(AkGameObjectID object, AkAuxSendValue* sends, AkUInt32 count)
		{
			h_SndObjectSends(object, sends, count);
			return AK_Success;
		}

		inline AKRESULT SetAuxBusVolumes(AkAuxBusID bus, const AkSpeakerVolumes& volumes)
		{
			h_SndAuxVolume(bus, volumes.fFrontLeft);
			return AK_Success;
		}

		// ---- the listeners

		inline AKRESULT SetActiveListeners(AkGameObjectID object, AkUInt32 mask)
		{
			h_SndObjectListeners(object, mask);
			return AK_Success;
		}

		inline AKRESULT SetListenerPosition(const AkListenerPosition& position, AkUInt32 listener)
		{
			h_SndListener(listener, &position.OrientationFront.X);
			return AK_Success;
		}

		inline AKRESULT SetListenerPipeline(AkUInt32 listener, bool isOn, bool)
		{
			h_SndListenerMode(listener, isOn, -1);
			return AK_Success;
		}

		inline AKRESULT SetListenerSpatialization(AkUInt32 listener, bool isSpatial, AkSpeakerVolumes*)
		{
			h_SndListenerMode(listener, -1, isSpatial);
			return AK_Success;
		}

		// ---- the commentator: which line fits, and lines one after the other

		namespace DynamicDialogue
		{
			inline AkUniqueID ResolveDialogueEvent(
				AkUniqueID event, AkArgumentValueID* arguments, AkUInt32 count, AkPlayingID)
			{
				return h_SndDialogue(event, arguments, count);
			}
		} // namespace DynamicDialogue

		namespace DynamicSequence
		{
			enum DynamicSequenceType
			{
				DynamicSequenceType_SampleAccurate,
				DynamicSequenceType_NormalTransition
			};

			struct Playlist
			{
				AkPlayingID m_id;

				AKRESULT Enqueue(AkUniqueID node, AkTimeMs = 0, void* = 0)
				{
					h_SndSequenceAdd(m_id, node);
					return AK_Success;
				}
			};

			inline AkPlayingID Open(
				AkGameObjectID object, AkUInt32 toldTypes = 0, AkCallbackFunc callback = 0, void* cookie = 0)
			{
				if (callback)
				{
					g_eventCallback = callback;
				}
				return h_SndSequence(object, cookie ? toldTypes : 0, CookieNumber(cookie));
			}

			inline AKRESULT Close(AkPlayingID play)
			{
				h_SndSequenceClose(play);
				return AK_Success;
			}

			inline AKRESULT Play(AkPlayingID play)
			{
				h_SndSequencePlay(play);
				return AK_Success;
			}

			Playlist* LockPlaylist(AkPlayingID play);
			AKRESULT UnlockPlaylist(AkPlayingID);
		} // namespace DynamicSequence

		// ---- what is playing

		namespace Query
		{
			inline AkUniqueID GetEventIDFromPlayingID(AkPlayingID play)
			{
				return h_SndEventOf(play);
			}

			// plays 0: only counts them
			inline AKRESULT GetPlayingIDsFromGameObject(AkGameObjectID object, AkUInt32& count, AkPlayingID* plays)
			{
				const int all = h_SndPlaying(object, plays, plays ? (int)count : 0);
				if (!plays || (AkUInt32)all < count)
				{
					count = (AkUInt32)all;
				}
				return AK_Success;
			}
		} // namespace Query
	} // namespace SoundEngine
} // namespace AK
