// What an event does.
#include "engine.h"
#include <algorithm>

namespace sound
{
	// hasWaited: its delay is over.
	void Engine::CarryOut(const Action& action, Playing& playing, bool hasWaited)
	{
		float delay = float(action.properties.Int(kDelay)), fade = float(action.properties.Int(kFade));
		for (const Properties::Range& range : action.properties.ranges)
		{
			const float low = float(range.low.Int()), high = float(range.high.Int());
			if (range.property == kDelay)
			{
				delay += Random(low, high);
			}
			if (range.property == kFade)
			{
				fade += Random(low, high);
			}
		}
		if (delay > 0 && !hasWaited)
		{
			++playing.holds;
			m_delayedActions.push_back({m_now + ToFrames(delay), &action, &playing});
			return;
		}

		switch (action.type)
		{
		case ActionType::kStop:
			StopWhere(
				[&](const Playing& other, const Node* node) { return IsMeant(action, playing, other, node); }, fade);
			StopDelayedActions(action, playing);
			break;
		case ActionType::kPause:
		case ActionType::kResume:
			PauseOrResume(action, playing, fade);
			break;
		case ActionType::kPlay:
			if (const Node* const node = m_library.FindNode(action.target))
			{
				Start(*node, playing, nullptr, fade, m_now);
			}
			break;
		case ActionType::kMute:
		case ActionType::kUnmute:
			if (Bus* const bus = action.isTargetBus ? m_library.FindBus(action.target) : nullptr)
			{
				bus->mute.GoTo(action.type == ActionType::kMute ? 0 : 1, fade);
			}
			break;
		}
	}

	// Whether an action, that came by one post, is meant for what plays at a node by another.
	bool Engine::IsMeant(const Action& action, const Playing& by, const Playing& playing, const Node* node) const
	{
		if (&playing == &by || (!action.IsForAllObjects() && playing.object != by.object))
		{
			return false;
		}
		for (Id exception : action.exceptions)
		{
			if (node && node->IsUnder(exception))
			{
				return false;
			}
		}
		if (action.IsForAllTargets())
		{
			return true;
		}
		if (action.isTargetBus)
		{
			const Bus* const bus = m_library.BusOf(node);
			return bus && bus->IsUnder(action.target);
		}
		return node && node->IsUnder(action.target);
	}

	// What was going to play is stopped before it has begun.
	void Engine::StopDelayedActions(const Action& action, const Playing& by)
	{
		for (size_t i = 0; i < m_delayedActions.size();)
		{
			const DelayedAction delayed = m_delayedActions[i];
			const Node* const node = m_library.FindNode(delayed.action->target);
			if (delayed.action->type == ActionType::kPlay && node && IsMeant(action, by, *delayed.playing, node))
			{
				m_delayedActions.erase(m_delayedActions.begin() + i);
				Release(*delayed.playing);
			}
			else
			{
				++i;
			}
		}
	}

	// What was paused twice must be resumed twice.
	void Engine::PauseOrResume(const Action& action, const Playing& by, float fade)
	{
		const bool isPause = action.type == ActionType::kPause;
		const auto apply = [&](auto& playing)
		{
			playing.pauses = std::max(0, playing.pauses + (isPause ? 1 : -1));
			playing.pause.GoTo(playing.pauses ? 0 : 1, std::max(10.0f, fade));
		};
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			if (!voice->music && IsMeant(action, by, *voice->playing, voice->node))
			{
				apply(*voice);
			}
		}
		for (const std::unique_ptr<PlayingMusic>& music : m_music)
		{
			if (IsMeant(action, by, *music->playing, music->root))
			{
				apply(*music);
			}
		}
		for (const std::unique_ptr<Shaking>& shaking : m_shakings)
		{
			if (IsMeant(action, by, *shaking->playing, shaking->node))
			{
				shaking->pauses = std::max(0, shaking->pauses + (isPause ? 1 : -1));
			}
		}
		if (Bus* const bus = action.isTargetBus ? m_library.FindBus(action.target) : nullptr)
		{
			bus->isPaused = isPause;
		}
	}

	void Engine::StopWhere(const Condition& isMeant, float fade)
	{
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			if (voice->music || !isMeant(*voice->playing, voice->node))
			{
				continue;
			}
			for (ActiveContainer* container = voice->container; container; container = container->parent)
			{
				container->isOver = true;
				const auto sequence = m_sequences.find(container->sequence);
				if (sequence != m_sequences.end())
				{
					sequence->second->items.clear();
				}
			}
			StopVoice(*voice, fade);
		}
		for (const std::unique_ptr<Shaking>& shaking : m_shakings)
		{
			if (isMeant(*shaking->playing, shaking->node))
			{
				StopShaking(*shaking, fade);
			}
		}
		for (const std::unique_ptr<ActiveContainer>& container : m_containers)
		{
			// (Asked in this order: a container that is over may have outlived its playing id.)
			if (container->isOver || container->sequence || !isMeant(*container->playing, container->node))
			{
				continue;
			}
			container->isOver = true;
			if (container->holdsPlaying)
			{
				container->holdsPlaying = false;
				Release(*container->playing);
			}
		}
		for (const std::unique_ptr<PlayingMusic>& music : m_music)
		{
			const auto isMeantAt = [&](const Node* node)
			{
				return isMeant(*music->playing, node);
			};
			if (isMeantAt(music->root) || std::any_of(music->path.begin(), music->path.end(), isMeantAt))
			{
				music->isStopping = true;
				music->isChanging = false;
				music->fade.GoTo(0, std::max(kQuickestStop, fade));
			}
		}
	}

	// Never at once, which would be heard as a click.
	void Engine::StopVoice(Voice& voice, float fade)
	{
		if (voice.isStopping && fade > kQuickestStop)
		{
			return;
		}
		voice.isStopping = true;
		voice.fade.GoTo(0, voice.isNew ? 0 : std::max(kQuickestStop, fade));
	}

	// The sounds whose bank the game has unloaded.
	void Engine::StopUnloaded()
	{
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			const Node& node = *voice->node;
			if (node.type == ObjectType::kSound && !node.source.streaming &&
				!m_library.FindMedia(node.source, m_language))
			{
				StopVoice(*voice, 10);
			}
		}
	}
} // namespace sound
