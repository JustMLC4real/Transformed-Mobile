// The engine: carries out what the game asks for, and makes the sound that comes of it.
//
// The game calls from any of its threads. Its calls are kept, and carried out all together after its own update
// (Commit), as Wwise does. Render, on the sound thread, carries them out and then makes the next buffer; everything
// that is private below runs there, except where a lock is mentioned.
//
//   engine.cpp              the calls, and a buffer from beginning to end
//   engine_actions.cpp      what an event does: play, stop, pause, mute
//   engine_containers.cpp   which sounds a node comes down to; playlists, switches and sequences that go on
//   engine_music.cpp        music: one segment after the other, on the beat
//   engine_voices.cpp       starting and ending a sound, and which one goes when there are too many
//   engine_mix.cpp          one sound: how loud, from which side, how high and dull; and into the mix
//   engine_shake.cpp        what a controller feels
#pragma once
#include "buses.h"
#include "game_values.h"
#include "library.h"
#include "limiter.h"
#include "playing.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace sound
{
	class Engine
	{
	public:
		Engine();

		// Its packages may only be added while nothing is being rendered.
		Library& GetLibrary() { return m_library; }

		void SetLanguage(const char* name); // as the packages call it, in upper or lower case

		// ---- the game's calls, from any thread

		// Whatever was asked before is carried out from now on.
		void Commit();

		bool LoadBank(Id bank); // false: it isn't in any package
		bool UnloadBank(Id bank);
		int TimesLoaded(Id bank) const; // -1: it isn't in any package

		// Events are posted on objects that were registered, or on kAllObjects. Registering makes an object as new, but
		// for its place.
		void RegisterObject(Id object);
		void UnregisterObject(Id object);

		// Gives the playing id; 0 when the event isn't in a loaded bank or the object isn't registered.
		// callbacks: a bit for each Callback::Type that the game wants to hear.
		Id Post(Id event, Id object, uint32_t callbacks, uint64_t cookie);

		std::vector<Id> PlayingOn(Id object);
		Id EventOf(Id playing); // 0: it is over
		void StopObject(Id object, float fadeMilliseconds = 0);
		void StopPlaying(Id playing, float fadeMilliseconds);

		// To a moment in milliseconds, or when that is below 0, to a part of the whole (0 to 1).
		void Seek(Id event, Id object, int milliseconds, float part);

		// Sequences are playing ids as well.
		Id OpenSequence(Id object, uint32_t callbacks, uint64_t cookie);
		void AddToSequence(Id sequence, Id node);
		void PlaySequence(Id sequence);
		void CloseSequence(Id sequence); // over after its last item

		// The node to be said for a dialogue event; 0: nothing.
		Id ChooseDialogue(Id event, const Id* arguments, unsigned count);

		void SetRtpc(Id rtpc, Id object, float value);
		void ResetRtpc(Id rtpc, Id object);
		void SetSwitch(Id group, Id value, Id object);
		void SetState(Id group, Id state);
		void SetPosition(Id object, const Vector& position);
		void SetDistanceScale(Id object, float scale);
		void SetBlocked(Id object, float obstruction, float occlusion);
		void SetSends(Id object, const std::vector<AuxiliarySend>& sends);
		void SetListenersOf(Id object, uint32_t listeners); // a bit for each
		void SetListener(int listener, const Vector& position, const Vector& front, const Vector& top);
		void SetListenerActive(int listener, bool isActive);
		void SetListenerSpatial(int listener, bool isSpatial);
		void SetBusSpeakerVolume(Id bus, float volume);
		void SetShaker(int player, bool isOn); // whether the player's controller shakes
		void SetShakerListener(int player, int listener);

		// The next thing that the game wanted to hear; false: nothing.
		bool TakeCallback(Callback& callback);

		// The game wants to hear nothing more of all posts with this cookie, or without one, of this playing id.
		void ForgetCallbacks(uint64_t cookie, Id playing);

		// ---- the sound thread

		// The next kBufferFrames frames: left, right, left, ...
		void Render(float* out);

		// How strong the motors of a player's controller go in that buffer, 0 to 1.
		struct Strength
		{
			float heavy = 0, light = 0;
			float top = 0; // what the stronger one is growing to: a phone's motor misses the steps on the way
		};

		static const int kPlayers = 4;

		Strength ShakingOf(int player) const { return m_shakers[player].strength; }

		// ---- for the log and the tests

		struct Statistics
		{
			unsigned started = 0, notFound = 0; // sounds
			unsigned mostAtOnce = 0;
			float peak = 0; // the loudest sample before the limiter; whoever shows it sets it back
		};

		Statistics m_statistics;

		int64_t Now() const { return m_now; }

		Id Language() const { return m_language; }

		size_t Voices() const { return m_voices.size(); }

		std::vector<std::string> Describe() const; // everything that plays, a line each

	private:
		using Condition = std::function<bool(const Playing&, const Node*)>;

		// ---- engine.cpp

		struct DelayedAction
		{
			int64_t at;
			const Action* action;
			Playing* playing;
		};

		void Do(std::function<void()> call); // at the next Commit
		Id NewPlaying(Id event, Id object);  // (under m_lock)
		Playing& Begin(Id id, Id event, Id object, uint32_t callbacks, uint64_t cookie);
		void Release(Playing& playing); // one hold less; at the last it is over
		void Tell(const Playing& playing, Callback::Type type, const MusicTiming* timing = nullptr);
		void ActOnSequence(Id sequence, const std::function<void(Sequence&)>& act);

		void CarryOutCalls();
		void CarryOutDelayedActions();
		void UpdateBuses();
		void RemoveWhatIsOver();
		float Random(float from, float to);

		// ---- engine_actions.cpp

		void CarryOut(const Action& action, Playing& playing, bool hasWaited);
		bool IsMeant(const Action& action, const Playing& by, const Playing& playing, const Node* node) const;
		void StopDelayedActions(const Action& action, const Playing& by);
		void PauseOrResume(const Action& action, const Playing& by, float fade);
		void StopWhere(const Condition& isMeant, float fade);
		void StopVoice(Voice& voice, float fade);
		void StopUnloaded();

		// ---- engine_containers.cpp

		void Start(
			const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth = 0);
		void StartAll(const std::vector<Id>& nodes, Playing& playing, ActiveContainer* parent, float fade, int64_t when,
			int depth);
		void StartPlaylist(
			const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth);
		void StartSwitch(
			const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth);
		ActiveContainer& AddContainer(const Node& node, Playing& playing, ActiveContainer* parent);
		Id Pick(const Node& node);
		std::vector<RandomChoice::Child> Candidates(const RandomChoice& random, std::deque<Id>& recent) const;
		void MakeOrder(ActiveContainer& container);
		void StartNext(ActiveContainer& container, float fade, int64_t when, int depth);
		void FollowSwitch(ActiveContainer& container);
		void StopChildren(ActiveContainer& container, const std::vector<Id>& children, const std::vector<Id>& except);
		void ChildIsOver(ActiveContainer* container, int64_t when);
		void AdvanceSequence(Sequence& sequence);

		// ---- engine_voices.cpp

		void StartSound(const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when);
		std::shared_ptr<const Wave> WaveOf(const Source& source);
		bool HasRoom(const Node& node, const GameObject& object);
		bool MakeRoom(const VoiceLimit& limit, float priority, const std::function<bool(const Voice&)>& counts);
		Voice& AddVoice(const Node& node, Playing& playing, std::shared_ptr<const Wave> wave, int64_t when);
		void Finish(Voice& voice, int64_t when);

		// ---- engine_music.cpp

		void StartMusic(const Node& node, Playing& playing, float fade);
		void StepMusic(PlayingMusic& music);
		void AdvanceMusicFades();
		std::vector<const Node*> PathOf(const Node& root, const GameObject& object) const;
		void SetPath(PlayingMusic& music, const std::vector<const Node*>& path, Id jumpTo);
		const Node* NextSegment(PlayingMusic& music);
		PlayingSegment* StartSegment(PlayingMusic& music, const Node& node, int64_t entry, float fade);
		void StartClip(PlayingMusic& music, PlayingSegment& segment, const Node& track, const Clip& clip);
		void LeaveSegment(PlayingSegment* segment, float fade);
		void SeekMusic(PlayingMusic& music);
		void FollowMusicSwitch(PlayingMusic& music);
		const TransitionRule* RuleFor(const PlayingMusic& music, const std::vector<const Node*>& path) const;
		int64_t MomentOfChange(const PlayingMusic& music) const;
		void ChangeMusic(PlayingMusic& music);
		void Arrive(PlayingMusic& music, int64_t at, const PlayingSegment* old);
		void EndSegment(PlayingMusic& music, int64_t end);
		void TellBeats(PlayingMusic& music, PlayingSegment& segment, int64_t end);

		// ---- engine_mix.cpp

		// What the bank, the states and the RTPCs say about a sound, all nodes above it together.
		struct Settings
		{
			float volume = 0, sendVolume = 0; // decibels
			float gain = 1;                   // from blend containers
			float pitch = 0, lowPass = 0;
			float pan = 0;
			bool isPanned = false;
			// The nodes whose settings count for these.
			const Node *place = nullptr, *sends = nullptr, *threshold = nullptr;
		};

		struct Heard
		{
			float left = 0, right = 0, send = 0; // gains
			float volume;                        // decibels, where it is loudest
			float lowPass;
		};

		void Mix(Voice& voice, float* out);
		void Play(Voice& voice, const Settings& settings, const Heard& heard, double step, int64_t clock, float* out);
		static bool IsBusPaused(const Bus* bus);
		Settings SettingsOf(const Voice& voice) const;
		void AddRtpcs(Settings& settings, const std::vector<RtpcUse>& uses, const GameObject& object) const;
		void AddLayers(Settings& settings, const Node& container, const Node& child, const GameObject& object) const;
		Heard HearFlat(const Settings& settings) const;
		Heard HearInSpace(const Settings& settings, const GameObject& object) const;
		static void ApplyFades(Voice& voice, float gain, unsigned channels, Heard& heard);
		bool GoOn(Voice& voice, const Node& rules, bool isHeard, double step);
		void AddToMix(const Voice& voice, const Heard& heard, int frames, float* out) const;
		void AddToSends(const Voice& voice, const Heard& heard, int first, int frames);

		// ---- engine_shake.cpp

		void StartShaking(const Node& node, Playing& playing, float fade);
		void StopShaking(Shaking& shaking, float fade);
		void ShakeControllers();

		Library m_library;
		Id m_language = 0;

		// Under m_lock: what the game's threads and the sound thread share.
		std::mutex m_lock;
		std::vector<std::function<void()>> m_calls, m_committedCalls;
		Id m_lastPlaying = 0;

		struct Posted
		{
			Id event, object;
		};

		std::map<Id, Posted> m_posted; // everything that isn't over
		std::set<Id> m_registeredObjects;

		// Under m_callbackLock.
		std::mutex m_callbackLock;
		std::deque<Callback> m_callbacks;
		std::set<uint64_t> m_silencedCookies; // until the sound thread knows as well

		// The rest belongs to the sound thread.
		int64_t m_now = 0; // frames made so far
		GameValues m_values;
		BusVolumes m_busVolumes;
		AuxiliaryBuses m_auxiliaryBuses;
		Limiter m_limiter;
		std::mt19937 m_random{12345};
		float m_samples[kBufferFrames * 2]; // of the sound that is being mixed

		std::unordered_map<Id, std::unique_ptr<Playing>> m_playing;
		std::vector<std::unique_ptr<Voice>> m_voices;
		std::vector<std::unique_ptr<Shaking>> m_shakings;
		std::vector<std::unique_ptr<ActiveContainer>> m_containers;
		std::vector<std::unique_ptr<PlayingMusic>> m_music;
		std::unordered_map<Id, std::unique_ptr<Sequence>> m_sequences;
		std::vector<DelayedAction> m_delayedActions;
		std::unordered_map<const uint8_t*, std::weak_ptr<const Wave>> m_waves; // those in use, by their data

		struct Shaker
		{
			bool isOn = false;
			int listener = 0;
			Strength strength;
		};

		Shaker m_shakers[kPlayers];

		std::unordered_map<Id, std::deque<Id>> m_recentPicks; // of each random container
		std::unordered_map<Id, size_t> m_turns;               // of each container that goes by turns
		int64_t m_voicesStarted = 0;
		int m_startedInBuffer = 0;
	};
} // namespace sound
