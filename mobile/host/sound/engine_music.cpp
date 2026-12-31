// Music: segments that are joined exactly, exit on entry, and that change on the beat. Every piece of music has a clock
// of its own, in frames.
#include "engine.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	void Engine::StartMusic(const Node& node, Playing& playing, float fade)
	{
		m_music.push_back(std::unique_ptr<PlayingMusic>(new PlayingMusic{&playing, &node}));
		++playing.holds;
		if (fade > 0)
		{
			m_music.back()->fade.FadeIn(fade);
		}
	}

	// Before each buffer: starts, joins and ends the segments of the next frames.
	void Engine::StepMusic(PlayingMusic& music)
	{
		if (music.pauses && music.pause.value <= 0)
		{
			return;
		}
		if (music.isStopping && music.fade.value <= 0)
		{
			for (const std::unique_ptr<Voice>& voice : m_voices)
			{
				if (voice->music == &music)
				{
					Finish(*voice, m_now);
				}
			}
			return;
		}

		const int64_t end = music.clock + kBufferFrames;
		if (!music.isStarted)
		{
			music.isStarted = true;
			SetPath(music, PathOf(*music.root, *music.playing->object), 0);
			if (const Node* const first = NextSegment(music))
			{
				music.segment = StartSegment(music, *first, music.clock, 0);
			}
			music.isChanging = false;
		}
		if ((music.seekTo >= 0 || music.seekToPart >= 0) && music.segment)
		{
			SeekMusic(music);
		}
		if (!music.isStopping && music.root->type == ObjectType::kMusicSwitch)
		{
			FollowMusicSwitch(music);
		}
		if (music.isChanging && music.changeAt < end)
		{
			ChangeMusic(music);
		}
		if (music.segment && music.segment->exit < end)
		{
			EndSegment(music, end);
		}
		else if (music.segment)
		{
			TellBeats(music, *music.segment, end);
		}
		const auto isGone = [&](const std::unique_ptr<PlayingSegment>& segment)
		{
			return segment.get() != music.segment && !segment->voices;
		};
		music.segments.erase(
			std::remove_if(music.segments.begin(), music.segments.end(), isGone), music.segments.end());
	}

	// After each buffer: music and its segments fade as a whole, a step for each buffer.
	void Engine::AdvanceMusicFades()
	{
		for (const std::unique_ptr<PlayingMusic>& music : m_music)
		{
			if (music->pauses && music->pause.value <= 0)
			{
				continue;
			}
			music->fade.Advance(kBufferFrames);
			music->pause.Advance(kBufferFrames);
			for (const std::unique_ptr<PlayingSegment>& segment : music->segments)
			{
				segment->fade.Advance(kBufferFrames);
				if (!segment->isStopping || segment->fade.value > 0)
				{
					continue;
				}
				for (const std::unique_ptr<Voice>& voice : m_voices)
				{
					if (voice->segment == segment.get())
					{
						Finish(*voice, m_now);
					}
				}
			}
			music->clock += kBufferFrames;
		}
	}

	// ---- what plays: a path of music switches, down to a playlist or a segment

	std::vector<const Node*> Engine::PathOf(const Node& root, const GameObject& object) const
	{
		const size_t kLongest = 16; // (against switches that hold themselves)
		std::vector<const Node*> path{&root};
		while (path.back() && path.back()->type == ObjectType::kMusicSwitch)
		{
			const SwitchChoice& choice = path.back()->choice;
			const auto found = choice.children.find(m_values.ChoiceOf(choice, object));
			const bool hasMusic = found != choice.children.end() && !found->second.empty() && path.size() <= kLongest;
			path.push_back(hasMusic ? m_library.FindNode(found->second[0]) : nullptr);
		}
		return path;
	}

	// jumpTo: the item of the playlist to begin with; 0: the first.
	void Engine::SetPath(PlayingMusic& music, const std::vector<const Node*>& path, Id jumpTo)
	{
		music.path = path;
		music.source = path.back();
		if (music.source && music.source->type == ObjectType::kMusicPlaylist)
		{
			music.walk.Start(music.source);
			if (jumpTo)
			{
				music.walk.JumpTo(jumpTo);
			}
		}
	}

	// Null when the music is over.
	const Node* Engine::NextSegment(PlayingMusic& music)
	{
		if (!music.source)
		{
			return nullptr;
		}
		if (music.source->type == ObjectType::kMusicSegment)
		{
			const Node* const only = music.source;
			music.source = nullptr;
			return only;
		}
		const Node* const segment = m_library.FindNode(music.walk.Next());
		if (!segment)
		{
			music.source = nullptr;
		}
		return segment;
	}

	// ---- segments

	// entry: on the clock of the music; it may have been already. Then the segment begins somewhere in the middle.
	PlayingSegment* Engine::StartSegment(PlayingMusic& music, const Node& node, int64_t entry, float fade)
	{
		const int64_t exit = entry + std::max<int64_t>(kBufferFrames, ToFrames(node.Length()));
		music.segments.push_back(std::unique_ptr<PlayingSegment>(new PlayingSegment{&node, entry, exit}));
		PlayingSegment& segment = *music.segments.back();
		if (fade > 0)
		{
			segment.fade.FadeIn(fade);
		}
		for (Id trackId : node.children)
		{
			if (const Node* const track = m_library.FindNode(trackId))
			{
				for (const Clip& clip : track->clips)
				{
					StartClip(music, segment, *track, clip);
				}
			}
		}
		return &segment;
	}

	void Engine::StartClip(PlayingMusic& music, PlayingSegment& segment, const Node& track, const Clip& clip)
	{
		const Source* source = nullptr;
		for (const Source& candidate : track.sources)
		{
			if (candidate.id == clip.source)
			{
				source = &candidate;
			}
		}
		const std::shared_ptr<const Wave> wave = source && source->IsWave() ? WaveOf(*source) : nullptr;
		if (!wave || !wave->samples)
		{
			return;
		}
		const int64_t segmentStart = segment.entry - ToFrames(segment.node->entry);
		const int64_t start = segmentStart + ToFrames(clip.start + clip.trimBegin);
		const int64_t stop = segmentStart + ToFrames(clip.start + clip.length + clip.trimEnd);
		if (stop <= music.clock)
		{
			return;
		}
		const int64_t missed = std::max<int64_t>(0, music.clock - start); // it should have begun already

		Voice& voice = AddVoice(track, *music.playing, wave, start + missed);
		voice.music = &music;
		voice.segment = &segment;
		voice.stop = stop;
		++music.voices;
		++segment.voices;
		voice.reader.SetTimesToPlay(clip.IsRepeated() ? PitchedReader::kEndless : 1);
		const double begin = clip.trimBegin * wave->rate / 1000 + double(missed) * wave->rate / kSampleRate;
		int64_t sample = llround(begin) % int64_t(wave->samples);
		if (sample < 0)
		{
			sample += wave->samples;
		}
		if (sample)
		{
			voice.reader.Seek(uint32_t(sample));
		}
	}

	void Engine::LeaveSegment(PlayingSegment* segment, float fade)
	{
		if (segment && !segment->isStopping)
		{
			segment->isStopping = true;
			segment->fade.GoTo(0, std::max(4.0f, fade));
		}
	}

	// The segment that plays is over within these frames.
	void Engine::EndSegment(PlayingMusic& music, int64_t end)
	{
		PlayingSegment& old = *music.segment;
		if (music.isInBetween)
		{
			music.isInBetween = false;
			Arrive(music, old.exit, nullptr);
		}
		else
		{
			const Node* const next = music.isStopping ? nullptr : NextSegment(music);
			music.segment = next ? StartSegment(music, *next, old.exit, 0) : nullptr;
		}
		TellBeats(music, old, end);
	}

	// To a moment counted from the entry of the segment that plays. It may be in one that comes later in the playlist.
	void Engine::SeekMusic(PlayingMusic& music)
	{
		const Node* node = music.segment->node;
		const double length = node->Length();
		double to = music.seekTo >= 0 ? music.seekTo : music.seekToPart * length;
		music.seekTo = -1;
		music.seekToPart = -1;
		LeaveSegment(music.segment, 4);
		while (to >= length && length > 0)
		{
			const Node* const next = NextSegment(music);
			to -= length;
			if (next)
			{
				node = next;
			}
			if (node->Length() > to)
			{
				break;
			}
		}
		music.segment = StartSegment(music, *node, music.clock - ToFrames(to), 0);
	}

	// ---- going over to other music

	// Looks whether the game has changed a switch or state, and if so, when and how the music goes over.
	void Engine::FollowMusicSwitch(PlayingMusic& music)
	{
		const std::vector<const Node*> path = PathOf(*music.root, *music.playing->object);
		const bool isUnderway = music.isChanging || music.isInBetween;
		if (path == (isUnderway ? music.nextPath : music.path))
		{
			return;
		}
		if (music.isChanging && path == music.path)
		{
			music.isChanging = false; // changed back in time
			return;
		}
		music.nextPath = path;
		if (music.isInBetween)
		{
			return;
		}
		music.rule = RuleFor(music, path);
		music.isChanging = true;
		music.changeAt = MomentOfChange(music);
	}

	// The rules are with the switch at which both paths part. The last one that fits counts: the more special ones come
	// later. Null: there is none.
	const TransitionRule* Engine::RuleFor(const PlayingMusic& music, const std::vector<const Node*>& path) const
	{
		size_t parting = 0;
		while (parting < path.size() && parting < music.path.size() && path[parting] == music.path[parting])
		{
			++parting;
		}
		const auto isOnPath = [&](int id, const std::vector<const Node*>& nodes)
		{
			return std::any_of(nodes.begin() + parting, nodes.end(),
				[&](const Node* node) { return node ? node->id == Id(id) : id == TransitionRule::kNothing; });
		};
		const auto isPlaying = [&](int id)
		{
			return music.segment && music.segment->node->id == Id(id);
		};

		const TransitionRule* fitting = nullptr;
		for (const TransitionRule& rule : (parting ? path[parting - 1] : music.root)->rules)
		{
			const bool fitsFrom =
				rule.from == TransitionRule::kAny || isPlaying(rule.from) || isOnPath(rule.from, music.path);
			const bool fitsTo = rule.to == TransitionRule::kAny || isOnPath(rule.to, path);
			if (fitsFrom && fitsTo)
			{
				fitting = &rule;
			}
		}
		return fitting;
	}

	int64_t Engine::MomentOfChange(const PlayingMusic& music) const
	{
		if (!music.segment || !music.rule)
		{
			return music.clock;
		}
		const PlayingSegment& segment = *music.segment;
		const MusicTiming& timing = segment.node->TimingOfMusic();
		// The next whole number of these lengths of time, all in milliseconds.
		const auto next = [&](double length, double offset)
		{
			const double now = (music.clock - segment.entry) * 1000.0 / kSampleRate - offset;
			return segment.entry + ToFrames(offset + ceil(now / length - 1e-6) * length);
		};
		int64_t moment = music.clock;
		switch (music.rule->sync)
		{
		case MusicSync::kGrid:
			moment = next(timing.Grid(), timing.gridOffset);
			break;
		case MusicSync::kBar:
			moment = next(timing.Bar(), 0);
			break;
		case MusicSync::kBeat:
			moment = next(timing.Beat(), 0);
			break;
		case MusicSync::kExit:
			moment = segment.exit;
			break;
		default:
			break;
		}
		return std::min(moment, segment.exit);
	}

	// The moment has come: to the segment in between, or to the new music itself.
	void Engine::ChangeMusic(PlayingMusic& music)
	{
		const TransitionRule* const rule = music.rule;
		const int64_t at = std::max(music.changeAt, music.clock);
		PlayingSegment* const old = music.segment;
		music.isChanging = false;
		const Node* const between = rule && rule->between ? m_library.FindNode(rule->between) : nullptr;
		if (between)
		{
			music.isInBetween = true;
			music.segment = StartSegment(music, *between, at, float(rule->betweenFadeIn));
		}
		else
		{
			Arrive(music, at, old);
		}
		LeaveSegment(old, rule ? float(rule->fadeOut) : 0);
	}

	// old: the segment that the new music comes instead of; null when there was one in between.
	void Engine::Arrive(PlayingMusic& music, int64_t at, const PlayingSegment* old)
	{
		const TransitionRule* const rule = music.rule;
		SetPath(music, music.nextPath, rule ? rule->jumpTo : 0);
		const Node* const node = NextSegment(music);
		if (!node)
		{
			music.segment = nullptr;
			return;
		}
		const bool isAtSameTime = rule && rule->entry == TransitionRule::kSameTime && old && !rule->jumpTo;
		int64_t entry = isAtSameTime ? old->entry : at;
		if (entry < at)
		{
			const int64_t length = std::max<int64_t>(1, ToFrames(node->Length()));
			entry = at - (at - entry) % length;
		}
		music.segment = StartSegment(music, *node, entry, rule ? float(rule->fadeIn) : 0);
	}

	// ---- telling the game about the beat

	void Engine::TellBeats(PlayingMusic& music, PlayingSegment& segment, int64_t end)
	{
		const Playing& playing = *music.playing;
		if (!(playing.callbacks & Callback::kAllMusic))
		{
			return;
		}
		const MusicTiming& timing = segment.node->TimingOfMusic();
		const double beat = timing.Beat(), grid = timing.Grid();
		if (!segment.isEntryTold)
		{
			if (segment.entry >= end)
			{
				return;
			}
			segment.isEntryTold = true;
			if (segment.entry < music.clock) // begun in the middle
			{
				const double passed = (music.clock - segment.entry) * 1000.0 / kSampleRate;
				segment.nextBeat = int64_t(ceil(passed / beat));
				segment.nextGrid = int64_t(ceil(passed / grid));
			}
			Tell(playing, Callback::kMusicEntry, &timing);
		}
		const int64_t to = std::min(end, segment.exit);
		for (; segment.entry + ToFrames(segment.nextBeat * beat) < to; ++segment.nextBeat)
		{
			Tell(playing, Callback::kMusicBeat, &timing);
			if (segment.nextBeat % timing.beatsPerBar == 0)
			{
				Tell(playing, Callback::kMusicBar, &timing);
			}
		}
		for (; segment.entry + ToFrames(timing.gridOffset + segment.nextGrid * grid) < to; ++segment.nextGrid)
		{
			Tell(playing, Callback::kMusicGrid, &timing);
		}
		if (segment.exit < end)
		{
			Tell(playing, Callback::kMusicExit, &timing);
		}
	}
} // namespace sound
