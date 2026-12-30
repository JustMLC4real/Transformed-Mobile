// What is playing at this moment.
#pragma once
#include "game_values.h"
#include "low_pass.h"
#include "objects.h"
#include "pitched_reader.h"
#include "playlist_walk.h"
#include "ramp.h"
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace sound
{
	// What the game hears back about an event that it posted. The game reads it as it is here (guest/include/AK).
	struct Callback
	{
		// A bit for each: the game says with every post which of them it wants.
		enum Type : uint32_t
		{
			kEndOfEvent = 1,
			kEndOfSequenceItem = 2,
			kMusicBeat = 0x100,
			kMusicBar = 0x200,
			kMusicEntry = 0x400,
			kMusicExit = 0x800,
			kMusicGrid = 0x1000,
			kAllMusic = 0xff00
		};

		uint64_t cookie; // the pointer that the game gave with the post
		uint32_t type;
		Id object, playing, event;
		float beat, bar, grid, gridOffset; // of music: how long these take, in seconds
	};

	// One post of an event, or one sequence. It lasts as long as something holds it: a sound, a container, an action
	// that waits.
	struct Playing
	{
		Id id, event;
		GameObject* object;
		uint32_t callbacks; // those that the game wants
		uint64_t cookie;
		int holds;
	};

	// A container that isn't done once it has started: a playlist, or a switch that is followed.
	struct ActiveContainer
	{
		const Node* node;
		Playing* playing;
		ActiveContainer* parent;  // the one that it was started by, or null
		std::vector<Id> order{};  // of a playlist: the nodes to play
		size_t next = 0;          // the place in it
		unsigned timesLeft = 0;   // 0: endlessly
		int active = 0;           // sounds and containers that it started and that go on
		bool isOver = false;      // starts nothing more
		bool isFollowing = false; // a switch
		bool holdsPlaying = false;
		Id value = 0;    // of the switch
		Id sequence = 0; // the sequence of which this is an item
	};

	// A row of nodes that the game puts together itself: spoken lines one after the other. "Dynamic sequence".
	struct Sequence
	{
		Playing* playing;
		std::deque<Id> items{};
		bool isStarted = false, isClosed = false; // closed: over after the last item
		bool isBusy = false;                      // with an item
	};

	// A segment of music that sounds, or will. Moments are frames on the clock of the music.
	struct PlayingSegment
	{
		const Node* node;
		int64_t entry, exit;
		Ramp fade{};
		int64_t nextBeat = 0, nextGrid = 0; // to be told, counted from the entry
		bool isEntryTold = false;
		bool isStopping = false;
		int voices = 0;
	};

	struct PlayingMusic
	{
		Playing* playing;
		const Node* root;
		int64_t clock = 0; // frames that were played; stands still during a pause
		Ramp fade{}, pause{};
		int pauses = 0;
		bool isStarted = false, isStopping = false;
		int voices = 0;

		std::vector<const Node*> path{}; // from the root by the switches to what plays; it ends in null for nothing
		const Node* source = nullptr;    // the playlist or segment that gives the next segment; null: nothing more
		PlaylistWalk walk{};
		PlayingSegment* segment = nullptr;                       // the one that counts
		std::vector<std::unique_ptr<PlayingSegment>> segments{}; // with those that fade away

		// Going over to other music.
		bool isChanging = false; // at changeAt
		int64_t changeAt = 0;
		std::vector<const Node*> nextPath{};
		const TransitionRule* rule = nullptr;
		bool isInBetween = false; // in the segment between the old music and the new

		// Asked by the game: a moment in milliseconds, or a part of the segment. Below 0: nothing.
		int seekTo = -1;
		float seekToPart = -1;
	};

	// One sound that plays.
	struct Voice
	{
		const Node* node;
		Playing* playing;
		PitchedReader reader;
		ActiveContainer* container = nullptr;
		PlayingMusic* music = nullptr;     // music has a clock and fades of its own
		PlayingSegment* segment = nullptr; // of the music

		int64_t order = 0;                        // which was started first
		int64_t start = 0, stop = INT64_MAX;      // in frames: of the engine, or of the music
		float volume = 0, pitch = 0, lowPass = 0; // the random parts, chosen once
		Ramp fade, pause;
		int pauses = 0;

		bool isNew = true; // hasn't been in the mix yet
		bool isStopping = false;
		bool isOver = false;
		bool isHeard = false;      // loud enough
		bool isWaiting = false;    // until it can be heard again: a "virtual voice"
		double samplesUnheard = 0; // of the wave, that went by while it wasn't

		LowPass filter;
		float left = 0, right = 0, send = 0; // the gains at the end of the last buffer
		float loudness = 0;                  // in decibels

		Voice(const Node* newNode, Playing* newPlaying, std::shared_ptr<const Wave> wave)
			: node(newNode), playing(newPlaying), reader(std::move(wave))
		{
		}
	};

	// What shakes the controllers of the players that hear its object.
	struct Shaking
	{
		const Node* node;
		Playing* playing;
		const Shake* shake;
		int64_t played = 0;     // frames
		bool isEndless = false; // until it is stopped
		Ramp fade{};
		int pauses = 0;
		bool isStopping = false;
	};
} // namespace sound
