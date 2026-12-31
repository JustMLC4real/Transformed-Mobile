// Starting and ending a sound, and which one goes when there are too many.
#include "engine.h"
#include <algorithm>
#include <sys/mman.h>

namespace sound
{
	namespace
	{
		// Which sound matters more, 0 to 100.
		float PriorityOf(const Node& sound)
		{
			const float kStandard = 50;
			const Node* node = &sound;
			while (node->parent && !node->hasOwnPriority)
			{
				node = node->parent;
			}
			return node->properties.Has(kPriority) ? node->properties.Float(kPriority) : kStandard;
		}

		// The bus whose limit counts as well. The game's weapons have a limit of their own, so that the engines of the
		// boats don't silence them.
		const Bus* LimitAbove(const Bus& bus)
		{
			return bus.hasOwnLimit ? nullptr : bus.parent;
		}
	} // namespace

	void Engine::StartSound(const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when)
	{
		if (!node.source.IsWave())
		{
			return;
		}
		const std::shared_ptr<const Wave> wave = WaveOf(node.source);
		if (!wave || !HasRoom(node, *playing.object))
		{
			return;
		}
		Voice& voice = AddVoice(node, playing, wave, when);
		voice.container = parent;
		if (parent)
		{
			++parent->active;
		}
		if (fade > 0)
		{
			voice.fade.FadeIn(fade);
		}
		const unsigned times = node.properties.Has(kTimesToPlay) ? unsigned(node.properties.Int(kTimesToPlay)) : 1;
		voice.reader.SetTimesToPlay(times);
		if (wave->hasLoop && times != 1)
		{
			voice.reader.UseLoopOfWave();
		}
	}

	// Null when it isn't there, or its bank isn't loaded.
	std::shared_ptr<const Wave> Engine::WaveOf(const Source& source)
	{
		const Media* const media = m_library.FindMedia(source, m_language);
		if (!media)
		{
			++m_statistics.notFound;
			return nullptr;
		}
		std::weak_ptr<const Wave>& known = m_waves[media->data];
		if (std::shared_ptr<const Wave> wave = known.lock())
		{
			return wave;
		}
		const auto wave = std::make_shared<Wave>();
		if (!wave->Open(media->data, media->size, m_library.codebooks))
		{
			++m_statistics.notFound;
			return nullptr;
		}
		known = wave;

		// Has the first part of it read from the storage already, so that the sound thread doesn't have to wait for it.
		const uintptr_t kPage = 16384; // the largest that a device has
		const size_t kReadAhead = 1 << 20;
		const uintptr_t start = reinterpret_cast<uintptr_t>(media->data) & ~(kPage - 1);
		madvise(reinterpret_cast<void*>(start), std::min(media->size, kReadAhead) + kPage, MADV_WILLNEED);
		return wave;
	}

	// Makes room for one more under the limits of the node, of those above it and of its buses. false: there is none.
	bool Engine::HasRoom(const Node& node, const GameObject& object)
	{
		const float priority = PriorityOf(node);
		for (const Node* above = &node; above; above = above->parent)
		{
			const bool isCounted = above->limit.most && (above->hasOwnLimit || !above->parent);
			const auto counts = [&](const Voice& voice)
			{
				return voice.node->IsUnder(above->id) && (above->isLimitForAll || voice.playing->object == &object);
			};
			if (isCounted && !MakeRoom(above->limit, priority, counts))
			{
				return false;
			}
		}
		for (const Bus* bus = m_library.BusOf(&node); bus; bus = LimitAbove(*bus))
		{
			const auto counts = [&](const Voice& voice)
			{
				const Bus* its = m_library.BusOf(voice.node);
				while (its && its != bus)
				{
					its = LimitAbove(*its);
				}
				return its != nullptr;
			};
			if (bus->limit.most && !MakeRoom(bus->limit, priority, counts))
			{
				return false;
			}
		}
		return true;
	}

	// When there are as many as the limit allows, the one with the lowest priority stops. false: that would be the new
	// one. What waits until it can be heard doesn't count: during the countdown that are all layers of the engine, and
	// the revs come instead of them.
	bool Engine::MakeRoom(const VoiceLimit& limit, float priority, const std::function<bool(const Voice&)>& counts)
	{
		unsigned count = 0;
		Voice* least = nullptr;
		float lowest = 0;
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			if (voice->isOver || voice->isStopping || voice->isWaiting || !counts(*voice))
			{
				continue;
			}
			++count;
			const float its = PriorityOf(*voice->node);
			const auto goesFirst = [&]
			{
				return limit.isNewestStopped ? voice->order > least->order : voice->order < least->order;
			};
			if (!least || its < lowest || (its == lowest && goesFirst()))
			{
				least = voice.get();
				lowest = its;
			}
		}
		if (count < limit.most)
		{
			return true;
		}
		if (!least || lowest > priority || (lowest == priority && limit.isNewestStopped))
		{
			return false;
		}
		least->isStopping = true;
		least->fade.GoTo(0, kQuickestStop);
		return true;
	}

	Voice& Engine::AddVoice(const Node& node, Playing& playing, std::shared_ptr<const Wave> wave, int64_t when)
	{
		m_voices.push_back(std::make_unique<Voice>(&node, &playing, std::move(wave)));
		Voice& voice = *m_voices.back();
		voice.start = when;
		voice.order = ++m_voicesStarted;
		for (const Node* above = &node; above; above = above->parent)
		{
			for (const Properties::Range& range : above->properties.ranges)
			{
				const float amount = Random(range.low.Float(), range.high.Float());
				if (range.property == kVolume)
				{
					voice.volume += amount;
				}
				if (range.property == kPitch)
				{
					voice.pitch += amount;
				}
				if (range.property == kLowPass)
				{
					voice.lowPass += amount;
				}
			}
		}
		++playing.holds;
		++m_startedInBuffer;
		++m_statistics.started;
		m_statistics.mostAtOnce = std::max(m_statistics.mostAtOnce, unsigned(m_voices.size()));
		return voice;
	}

	// when: the frame at which it was over; what comes after it begins there.
	void Engine::Finish(Voice& voice, int64_t when)
	{
		if (voice.isOver)
		{
			return;
		}
		voice.isOver = true;
		if (voice.music)
		{
			--voice.music->voices;
			--voice.segment->voices;
		}
		ChildIsOver(voice.container, when);
		Release(*voice.playing);
	}
} // namespace sound
