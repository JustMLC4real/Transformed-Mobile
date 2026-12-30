// What the game names of Wwise's plug-ins and of its designer's tool. The host has its own effects, so the game
// registers these for nothing: they only have to compile. Part of ak_min.h.
#pragma once
#include "ak_types.h"

// ---- plug-ins

enum AkPluginType
{
	AkPluginTypeNone,
	AkPluginTypeCodec,
	AkPluginTypeSource,
	AkPluginTypeEffect,
	AkPluginTypeMotionDevice,
	AkPluginTypeMotionSource
};

// (not Wwise's own numbers: nobody looks at them)
enum
{
	AKEFFECTID_ROOMVERB = 1,
	AKEFFECTID_SOUNDSEEDIMPACT,
	AKEFFECTID_PARAMETRICEQ,
	AKEFFECTID_DELAY,
	AKEFFECTID_PEAKLIMITER,
	AKSOURCEID_AUDIOINPUT,
	AKEFFECTID_METER,
	AKEFFECTID_MATRIXREVERB,
	AKSOURCEID_MOTIONGENERATOR,
	AKMOTIONDEVICEID_RUMBLE,
	AKSOURCEID_SILENCE
};

namespace AK
{
	class IAkPlugin;
	class IAkPluginMemAlloc;
	class IAkPluginParam;
} // namespace AK

#define SL_AK_PLUGIN(Create)                                                                                           \
	inline AK::IAkPlugin* Create(AK::IAkPluginMemAlloc*)                                                               \
	{                                                                                                                  \
		return 0;                                                                                                      \
	}                                                                                                                  \
	inline AK::IAkPluginParam* Create##Params(AK::IAkPluginMemAlloc*)                                                  \
	{                                                                                                                  \
		return 0;                                                                                                      \
	}
SL_AK_PLUGIN(CreateRoomVerbFX)
SL_AK_PLUGIN(CreateAkSoundSeedImpactFX)
SL_AK_PLUGIN(CreateParametricEQFX)
SL_AK_PLUGIN(CreateDelayFX)
SL_AK_PLUGIN(CreatePeakLimiterFX)
SL_AK_PLUGIN(CreateAudioInputSource)
SL_AK_PLUGIN(CreateMeterFX)
SL_AK_PLUGIN(CreateMatrixReverbFX)
SL_AK_PLUGIN(AkCreateMotionGenerator)
SL_AK_PLUGIN(CreateSilenceSource)
SL_AK_PLUGIN(CreateVorbisFilePlugin)
SL_AK_PLUGIN(CreateVorbisBankPlugin)
SL_AK_PLUGIN(AkCreateRumblePlugin)

// ---- sound that the game makes itself

#define AK_SPEAKER_SETUP_MONO 4
#define AK_INT 0
#define AK_NONINTERLEAVED 0

struct AkAudioFormat
{
	AkUInt32 uSampleRate, uChannelMask, uBitsPerSample, uBlockAlign, uTypeID, uInterleaveID;

	void SetAll(AkUInt32 sampleRate, AkUInt32 channelMask, AkUInt32 bitsPerSample, AkUInt32 blockAlign, AkUInt32 typeID,
		AkUInt32 interleaveID)
	{
		uSampleRate = sampleRate;
		uChannelMask = channelMask;
		uBitsPerSample = bitsPerSample;
		uBlockAlign = blockAlign;
		uTypeID = typeID;
		uInterleaveID = interleaveID;
	}
};

struct AkAudioBuffer
{
	void* pData;
	AkUInt32 uChannelMask;
	AKRESULT eState;
	AkUInt16 uMaxFrames, uValidFrames;

	void* GetInterleavedData() { return pData; }

	AkInt16* GetChannel(int) { return (AkInt16*)pData; }

	AkUInt16 MaxFrames() const { return uMaxFrames; }
};

template <class... Any>
inline void SetAudioInputCallbacks(Any...)
{
}

// ---- text

namespace AKPLATFORM
{
	inline AkInt32 AkWideCharToChar(const AkOSChar* from, AkUInt32 size, char* to)
	{
		AkUInt32 i = 0;
		for (; i + 1 < size && from[i]; ++i)
		{
			to[i] = (char)from[i];
		}
		if (size)
		{
			to[i] = 0;
		}
		return (AkInt32)i;
	}

	inline void SafeStrCpy(AkOSChar* to, const AkOSChar* from, size_t size)
	{
		size_t i = 0;
		for (; i + 1 < size && from[i]; ++i)
		{
			to[i] = from[i];
		}
		if (size)
		{
			to[i] = 0;
		}
	}
} // namespace AKPLATFORM

// ---- lists that the designer's tool hands over: never on a player's device

namespace AK
{
	namespace SoundFrame
	{
		struct IList
		{
			virtual ~IList() {}

			virtual int AddRef() = 0;
			virtual int Release() = 0;
		};

		struct IObject
		{
			virtual const AkOSChar* GetName() = 0;
			virtual AkUniqueID GetID() = 0;
		};

		struct IListOf : IList
		{
			virtual void Reset() = 0;
			virtual IObject* Next() = 0;
		};

		// clang-format off
		struct IArgumentList : IListOf {};
		struct IAuxBusList : IListOf {};
		struct IDialogueEventList : IListOf {};
		struct IEventList : IListOf {};
		struct IGameObjectList : IListOf {};
		struct IGameParameterList : IListOf {};
		struct ISoundObjectList : IListOf {};
		struct IStateGroupList : IListOf {};
		struct ISwitchGroupList : IListOf {};
		struct ITriggerList : IListOf {};

		// clang-format on
	} // namespace SoundFrame
} // namespace AK
