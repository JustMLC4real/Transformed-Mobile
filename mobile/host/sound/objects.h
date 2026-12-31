// The objects of the sound banks: how the game's sounds hang together. Wwise's own names are given where they differ.
#pragma once
#include "curve.h"
#include "ramp.h"
#include "sound.h"
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace sound
{
	enum class ObjectType : uint8_t
	{
		kState = 1,
		kSound = 2,
		kAction = 3,
		kEvent = 4,
		kRandomContainer = 5, // plays one of its children, or all in turn; "random / sequence container"
		kSwitchContainer = 6, // plays the children that belong to a switch or a state
		kActorMixer = 7,      // plays nothing: holds what its children have in common
		kBus = 8,
		kBlendContainer = 9, // plays all its children at once, with curves that fade between them; "layer container"
		kMusicSegment = 10,
		kMusicTrack = 11,    // of a segment: pieces of sounds, each at its moment
		kMusicSwitch = 12,   // plays the music that belongs to a switch or a state
		kMusicPlaylist = 13, // plays segments in turn
		kAttenuation = 14,
		kDialogueEvent = 15,
		kMotionBus = 16,
		kMotionObject = 17, // shakes a controller
		kSharedEffect = 18,
		kOwnEffect = 19,    // of a single object; of these only the ways to shake a controller count
		kAuxiliaryBus = 20, // game objects send a part of their sound to it, for an echo
	};

	// ---- what every node and bus can have

	enum Property : uint8_t
	{
		kVolume = 0,  // decibels
		kPitch = 2,   // cents: 1200 is an octave
		kLowPass = 3, // how dull: 0 to 100
		kBusVolume = 4,
		kPriority = 5,
		kTimesToPlay = 7,
		kPan = 11,          // -100 is left, 100 is right
		kDelay = 14,        // milliseconds
		kFade = 15,         // milliseconds
		kSendVolume = 22,   // of what goes to the auxiliary buses; "game-defined auxiliary send volume"
		kOutputVolume = 23, // "output bus volume"
		kProperties = 32
	};

	// Some properties are whole numbers, others are not; the bank doesn't say which.
	struct Number
	{
		uint32_t bits = 0;

		int32_t Int() const { return int32_t(bits); }

		float Float() const
		{
			float value;
			memcpy(&value, &bits, sizeof(value));
			return value;
		}
	};

	class Properties
	{
	public:
		// A random amount that is added, another one each time.
		struct Range
		{
			uint8_t property;
			Number low, high;
		};

		std::vector<Range> ranges;

		void Set(uint8_t property, Number value);

		bool Has(Property property) const { return m_present >> property & 1; }

		// 0 when it isn't there.
		float Float(Property property) const { return m_values[property].Float(); }

		int32_t Int(Property property) const { return m_values[property].Int(); }

	private:
		Number m_values[kProperties];
		uint32_t m_present = 0; // a bit for each
	};

	// What an RTPC can change. (Not numbered as the properties are.)
	enum RtpcTarget : uint32_t
	{
		kRtpcVolume = 0,
		kRtpcPitch = 2,
		kRtpcLowPass = 3,
		kRtpcBusVolume = 4,
		kRtpcPan = 20,
		kRtpcOutputVolume = 22,
	};

	struct RtpcUse
	{
		Id rtpc;
		uint32_t target; // a RtpcTarget
		Curve curve;
	};

	// The properties that a node or bus gets while a state is on.
	struct StateUse
	{
		struct Settings
		{
			Id state, properties;
		};

		Id group;
		std::vector<Settings> settings;
	};

	// At most so many sounds at the same time.
	struct VoiceLimit
	{
		unsigned most = 0;            // 0: no limit
		bool isNewestStopped = false; // of those with the same priority; otherwise the oldest
	};

	// ---- nodes

	struct Source
	{
		Id id = 0;
		uint32_t plugin = 0;    // what makes the sound; the lowest four bits say of what kind that is
		uint32_t streaming = 0; // 0: it is in the bank; 1: in a package; 2: in a package, with its start in the bank

		bool IsWave() const { return (plugin & 15) == 1; } // not made by a plug-in
	};

	// What a random container does.
	struct RandomChoice
	{
		struct Child
		{
			Id node;
			unsigned weight; // how likely
		};

		std::vector<Child> children; // empty: all children of the node, equally likely
		bool isInTurn = false;       // not at random
		bool isShuffled = false;     // each once before any comes again
		unsigned recentAvoided = 0;  // otherwise: the last so many aren't chosen
		bool isContinuous = false;   // goes on with the next when one is over
		unsigned timesToPlay = 1;    // the whole list, when it is continuous; 0: endlessly
	};

	// What a switch container or a music switch does.
	struct SwitchChoice
	{
		struct Fades
		{
			int out, in; // milliseconds
		};

		bool isByState = false;
		Id group = 0;
		Id standard = 0;                        // the choice for a value that isn't there
		bool isFollowed = false;                // goes over to other children when the switch changes while it plays
		std::map<Id, std::vector<Id>> children; // for each value
		std::map<Id, Fades> fades;              // for each child
	};

	// Of a blend container.
	struct BlendLayer
	{
		Id rtpc;                      // the value on which the loudness of the children depends
		std::map<Id, Curve> children; // from 0 to 1
		std::vector<RtpcUse> rtpcs;
	};

	// ---- music. Moments are in milliseconds.

	struct MusicTiming
	{
		bool isOwn = false; // otherwise that of the node above counts
		float beatsPerMinute = 120;
		unsigned beatsPerBar = 4, beatValue = 4; // the time signature
		double grid = 0, gridOffset = 0;         // another division of time, on which music can change

		double Beat() const { return 60000.0 / beatsPerMinute * 4 / beatValue; }

		double Bar() const { return Beat() * beatsPerBar; }

		double Grid() const { return grid > 0 ? grid : Bar(); }
	};

	// A sound in a music track. It is heard from start + trimBegin up to start + length + trimEnd, in the time of the
	// segment: a positive trimBegin and a negative trimEnd cut parts off, the other way around it is repeated.
	struct Clip
	{
		Id source;
		double start, length; // of the whole sound
		double trimBegin, trimEnd;

		bool IsRepeated() const { return trimBegin < 0 || trimEnd > 1; }
	};

	struct PlaylistItem
	{
		Id id;
		Id segment;        // 0: a list of the items that follow
		unsigned children; // so many of them
		int timesToPlay;   // 0: endlessly
	};

	// At which moment the music that plays gives way to other music.
	enum class MusicSync : uint32_t
	{
		kImmediate = 0,
		kGrid = 1,
		kBar = 2,
		kBeat = 3,
		kExit = 7, // of the segment
	};

	// How music goes over from one node to another; "transition rule". Times are fades.
	struct TransitionRule
	{
		static const int kAny = -1, kNothing = 0;
		static const unsigned kSameTime = 1;

		int from, to; // a node, kAny or kNothing
		int fadeOut, fadeIn;
		MusicSync sync;
		Id jumpTo;      // the item of a playlist at which it begins; 0: the first
		unsigned entry; // kSameTime: at the moment in the segment at which the old music was; otherwise at its start
		Id between;     // a segment that is played in between; 0: none
		int betweenFadeIn;
	};

	// ---- a node: what all have, and what only some types have

	enum class BelowThreshold : uint8_t
	{
		kPlayOn = 0,
		kStop = 1,
		kPlayUnheard = 2, // costs nothing until it can be heard again; "virtual voice"
	};

	// Where a sound that went on unheard is when it can be heard again.
	enum class ComeBack : uint8_t
	{
		kFromStart = 0,
		kWhereItWouldBe = 1,
		kWhereItWas = 2,
	};

	struct Node
	{
		ObjectType type;
		Id id = 0;
		Id busId = 0; // 0: that of the node above
		Id parentId = 0;
		Node* parent = nullptr;
		std::vector<Id> children;
		Properties properties;
		std::vector<StateUse> states;
		std::vector<RtpcUse> rtpcs;

		// These count for all below it. An "own" one comes instead of that of the node above.
		bool hasOwnPriority = false;
		bool hasOwnPlace = false;
		bool is3d = false;
		bool isAtObject = false; // of a 3D one: its place is that of the game object
		Id attenuation = 0;
		bool hasOwnSends = false;
		bool usesSends = false; // to the auxiliary buses that the game says
		VoiceLimit limit;
		bool isLimitForAll = false; // over all game objects together, and not for each
		bool hasOwnLimit = false;
		bool hasOwnThreshold = false;
		BelowThreshold belowThreshold = BelowThreshold::kPlayOn;
		ComeBack comeBack = ComeBack::kFromStart;

		Source source;                  // kSound, kMotionObject: the id is that of a Shake
		RandomChoice random;            // kRandomContainer
		SwitchChoice choice;            // kSwitchContainer, kMusicSwitch
		std::vector<BlendLayer> layers; // kBlendContainer

		MusicTiming timing;                // kMusicSegment, kMusicSwitch, kMusicPlaylist
		std::vector<TransitionRule> rules; // kMusicSwitch, kMusicPlaylist
		double entry = 0, exit = 0;        // kMusicSegment: where it is joined to what comes before and after
		std::vector<Clip> clips;           // kMusicTrack
		std::vector<Source> sources;       // kMusicTrack
		std::vector<PlaylistItem> items;   // kMusicPlaylist

		bool IsMusic() const { return type >= ObjectType::kMusicSegment && type <= ObjectType::kMusicPlaylist; }

		double Length() const { return exit - entry; }

		bool IsUnder(Id ancestor) const; // or is it
		const MusicTiming& TimingOfMusic() const;
	};

	// ---- buses

	struct Bus
	{
		// Makes another bus softer while something plays on this one: music under a voice.
		struct Duck
		{
			Id bus;
			float volume;        // decibels
			int fadeOut, fadeIn; // milliseconds
		};

		Id id = 0;
		Id parentId = 0;
		Bus* parent = nullptr;
		Properties properties;
		std::vector<StateUse> states;
		std::vector<RtpcUse> rtpcs;
		VoiceLimit limit;
		bool hasOwnLimit = false; // the limits of the buses above it don't count for what is on this one
		std::vector<Duck> ducks;
		int duckRecovery = 0; // milliseconds that the other buses stay soft
		std::vector<Id> effects;

		// Set while playing: by actions, and by the game.
		Ramp mute; // 1: heard
		bool isPaused = false;
		float speakerVolume = 1;

		bool IsUnder(Id ancestor) const; // or is it
	};

	struct Effect
	{
		uint32_t plugin; // which effect
		std::vector<uint8_t> settings;
	};

	// How a controller shakes; "motion generator".
	struct Shake
	{
		static const uint32_t kPlugin = 0x1950005;

		float period = 0; // seconds: so long is a motor's curve
		// Instead of one period, it can last for these together, in seconds.
		bool isByEnvelope = false;
		float attack = 0, decay = 0, sustain = 0, release = 0;
		float sustainLevel = 1; // from the decay on
		Curve motors[2];        // the heavy and the light one: how strong, 0 to 1, by the seconds in the period

		float Length() const { return isByEnvelope ? attack + decay + sustain + release : period; }

		float StrengthOf(int motor, float seconds) const;
	};

	struct Attenuation
	{
		// By the distance.
		enum Use
		{
			kDistanceVolume,
			kDistanceSendVolume,
			kDistanceLowPass,
			kSpread, // how much it comes from all sides: 0 to 100
			kUses
		};

		int8_t curveFor[kUses] = {-1, -1, -1, -1}; // -1: none
		std::vector<Curve> curves;

		bool Has(Use use) const { return curveFor[use] >= 0 && curveFor[use] < int(curves.size()); }

		// 0 without such a curve.
		float At(Use use, float distance) const { return Has(use) ? curves[curveFor[use]].At(distance) : 0; }
	};

	// ---- what the game posts

	enum class ActionType : uint8_t
	{
		kStop = 1,
		kPause = 2,
		kResume = 3,
		kPlay = 4,
		kMute = 6,
		kUnmute = 7,
	};

	struct Action
	{
		ActionType type;
		uint8_t scope; // 2: of all game objects, 3: of this one, 4: all of all game objects, 5: all of this one
		Id target = 0; // a node, or a bus
		bool isTargetBus = false;
		Properties properties;
		std::vector<Id> exceptions;

		bool IsForAllObjects() const { return scope == 2 || scope == 4; }

		bool IsForAllTargets() const { return scope >= 4; }
	};

	// Chooses a spoken line by what is going on: a tree, in which each level is one argument (who, what, where, ...).
	struct DialogueEvent
	{
		struct Branch
		{
			Id value;                      // of the argument; 0: any other
			Id node;                       // on the last level: what to play
			uint16_t firstChild, children; // on the others: the next level's branches, by their number in the tree
		};

		std::vector<Id> arguments;
		std::vector<Branch> tree; // the root first

		Id Choose(const Id* values, unsigned count) const; // a node; 0: nothing
	private:
		Id Choose(const Id* values, size_t branch, size_t level) const;
	};
} // namespace sound
