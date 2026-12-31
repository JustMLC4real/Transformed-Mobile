// Which sounds a node comes down to, and the containers that go on: playlists, switches that are followed, sequences.
#include "engine.h"
#include <algorithm>
#include <iterator>

namespace sound
{
	// fade: in milliseconds, from silence. when: the frame at which it begins. depth: how many nodes above it were gone
	// through, against a node that is in itself.
	void Engine::Start(const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth)
	{
		const int kDeepest = 24;
		if (depth > kDeepest)
		{
			return;
		}
		switch (node.type)
		{
		case ObjectType::kSound:
			StartSound(node, playing, parent, fade, when);
			break;
		case ObjectType::kMotionObject:
			StartShaking(node, playing, fade);
			break;
		case ObjectType::kRandomContainer:
			if (node.random.isContinuous)
			{
				StartPlaylist(node, playing, parent, fade, when, depth);
			}
			else
			{
				StartAll({Pick(node)}, playing, parent, fade, when, depth);
			}
			break;
		case ObjectType::kSwitchContainer:
			StartSwitch(node, playing, parent, fade, when, depth);
			break;
		case ObjectType::kBlendContainer:
			StartAll(node.children, playing, parent, fade, when, depth);
			break;
		case ObjectType::kMusicSegment:
		case ObjectType::kMusicSwitch:
		case ObjectType::kMusicPlaylist:
			StartMusic(node, playing, fade);
			break;
		default:
			break;
		}
	}

	// These are children of a node at this depth.
	void Engine::StartAll(
		const std::vector<Id>& nodes, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth)
	{
		for (Id id : nodes)
		{
			if (const Node* const node = m_library.FindNode(id))
			{
				Start(*node, playing, parent, fade, when, depth + 1);
			}
		}
	}

	ActiveContainer& Engine::AddContainer(const Node& node, Playing& playing, ActiveContainer* parent)
	{
		m_containers.push_back(std::unique_ptr<ActiveContainer>(new ActiveContainer{&node, &playing, parent}));
		if (parent)
		{
			++parent->active;
		}
		return *m_containers.back();
	}

	// ---- switches

	void Engine::StartSwitch(
		const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth)
	{
		const Id value = m_values.ChoiceOf(node.choice, *playing.object);
		if (node.choice.isFollowed)
		{
			ActiveContainer& container = AddContainer(node, playing, parent);
			container.isFollowing = true;
			container.holdsPlaying = true;
			container.value = value;
			++playing.holds;
			parent = &container;
		}
		const auto chosen = node.choice.children.find(value);
		if (chosen != node.choice.children.end())
		{
			StartAll(chosen->second, playing, parent, fade, when, depth);
		}
	}

	// Goes over to the children of another value, when the game has changed it. Children of both play on.
	void Engine::FollowSwitch(ActiveContainer& container)
	{
		static const std::vector<Id> kNone;
		const SwitchChoice& choice = container.node->choice;
		const Id value = m_values.ChoiceOf(choice, *container.playing->object);
		if (value == container.value)
		{
			return;
		}
		const auto childrenOf = [&](Id wanted) -> const std::vector<Id>&
		{
			const auto found = choice.children.find(wanted);
			return found == choice.children.end() ? kNone : found->second;
		};
		const std::vector<Id>&from = childrenOf(container.value), &to = childrenOf(value);
		container.value = value;
		StopChildren(container, from, to);
		for (Id child : to)
		{
			if (std::find(from.begin(), from.end(), child) != from.end())
			{
				continue;
			}
			if (const Node* const node = m_library.FindNode(child))
			{
				const auto fades = choice.fades.find(child);
				const int fadeIn = fades == choice.fades.end() ? 0 : fades->second.in;
				Start(*node, *container.playing, &container, float(fadeIn), m_now);
			}
		}
	}

	// Stops what a switch has started, by these children but not by those.
	void Engine::StopChildren(
		ActiveContainer& container, const std::vector<Id>& children, const std::vector<Id>& except)
	{
		const SwitchChoice& choice = container.node->choice;
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			ActiveContainer* above = voice->container;
			while (above && above != &container)
			{
				above = above->parent;
			}
			if (!above)
			{
				continue;
			}
			for (Id child : children)
			{
				if (!voice->node->IsUnder(child) || std::find(except.begin(), except.end(), child) != except.end())
				{
					continue;
				}
				const auto fades = choice.fades.find(child);
				StopVoice(*voice, fades == choice.fades.end() ? 0 : float(fades->second.out));
				for (ActiveContainer* between = voice->container; between != &container; between = between->parent)
				{
					between->isOver = true;
				}
			}
		}
	}

	// ---- random containers

	// The next child of a container that plays only one of them; 0: none.
	Id Engine::Pick(const Node& node)
	{
		const RandomChoice& random = node.random;
		if (random.children.empty())
		{
			return node.children.empty() ? 0 : node.children[size_t(Random(0, 1) * 0.9999f * node.children.size())];
		}
		if (random.isInTurn)
		{
			return random.children[m_turns[node.id]++ % random.children.size()].node;
		}

		std::deque<Id>& recent = m_recentPicks[node.id];
		const std::vector<RandomChoice::Child> candidates = Candidates(random, recent);
		const auto weightOf = [](const RandomChoice::Child& child)
		{
			return std::max(1u, child.weight);
		};
		double sum = 0;
		for (const RandomChoice::Child& child : candidates)
		{
			sum += weightOf(child);
		}
		double place = Random(0, 1) * sum;
		Id pick = candidates.back().node;
		for (const RandomChoice::Child& child : candidates)
		{
			place -= weightOf(child);
			if (place <= 0)
			{
				pick = child.node;
				break;
			}
		}
		recent.push_back(pick);
		return pick;
	}

	// Those that may come next. recent: what was picked before, the last one at the end; what doesn't matter any more
	// is taken out of it.
	std::vector<RandomChoice::Child> Engine::Candidates(const RandomChoice& random, std::deque<Id>& recent) const
	{
		// Many lines of the commentator are only there in English; the original never picks one that isn't there.
		std::vector<RandomChoice::Child> all;
		std::copy_if(random.children.begin(), random.children.end(), std::back_inserter(all),
			[&](const RandomChoice::Child& child)
			{
				const Node* const node = m_library.FindNode(child.node);
				return !node || node->type != ObjectType::kSound || node->source.plugin;
			});
		if (all.empty())
		{
			return random.children;
		}
		std::vector<RandomChoice::Child> candidates;
		const auto addThoseNotRecent = [&]
		{
			for (const RandomChoice::Child& child : all)
			{
				if (std::find(recent.begin(), recent.end(), child.node) == recent.end())
				{
					candidates.push_back(child);
				}
			}
		};
		if (random.isShuffled)
		{
			addThoseNotRecent();
			if (candidates.empty()) // all have been: again from the beginning, but not the last one twice
			{
				const Id last = recent.empty() ? 0 : recent.back();
				recent.clear();
				for (const RandomChoice::Child& child : all)
				{
					if (child.node != last || all.size() == 1)
					{
						candidates.push_back(child);
					}
				}
			}
		}
		else
		{
			const size_t avoided = std::min<size_t>(random.recentAvoided, all.size() - 1);
			while (recent.size() > avoided)
			{
				recent.pop_front();
			}
			addThoseNotRecent();
		}
		return candidates.empty() ? all : candidates;
	}

	// ---- playlists: random containers that go on

	void Engine::StartPlaylist(
		const Node& node, Playing& playing, ActiveContainer* parent, float fade, int64_t when, int depth)
	{
		ActiveContainer& container = AddContainer(node, playing, parent);
		container.timesLeft = node.random.timesToPlay;
		MakeOrder(container);
		StartNext(container, fade, when, depth);
	}

	void Engine::MakeOrder(ActiveContainer& container)
	{
		const Node& node = *container.node;
		container.next = 0;
		container.order.clear();
		for (const RandomChoice::Child& child : node.random.children)
		{
			container.order.push_back(child.node);
		}
		if (node.random.children.empty())
		{
			container.order = node.children;
		}
		if (!node.random.isInTurn)
		{
			std::shuffle(container.order.begin(), container.order.end(), m_random);
		}
	}

	// Starts the next of the list that makes any sound.
	void Engine::StartNext(ActiveContainer& container, float fade, int64_t when, int depth)
	{
		const int kMostTries = 64, kMostSoundsInBuffer = 200; // (against a list that is over at once, again and again)
		for (int i = 0; i < kMostTries; ++i)
		{
			if (container.isOver || container.order.empty() || m_startedInBuffer > kMostSoundsInBuffer)
			{
				break;
			}
			if (container.next >= container.order.size())
			{
				if (container.timesLeft == 1)
				{
					break;
				}
				if (container.timesLeft)
				{
					--container.timesLeft;
				}
				MakeOrder(container);
			}
			const Node* const child = m_library.FindNode(container.order[container.next++]);
			if (!child)
			{
				continue;
			}
			const int before = container.active;
			++container.active; // (so that it isn't over while the child is being started)
			Start(*child, *container.playing, &container, fade, when, depth + 1);
			--container.active;
			if (container.active > before)
			{
				return;
			}
		}
		container.isOver = true;
		if (!container.active)
		{
			ChildIsOver(container.parent, when);
		}
	}

	// A sound or container that this one started is over. when: the frame at which that was, so that the next follows
	// without a gap.
	void Engine::ChildIsOver(ActiveContainer* container, int64_t when)
	{
		if (!container || --container->active > 0)
		{
			return;
		}
		if (container->sequence)
		{
			container->isOver = true;
			const auto found = m_sequences.find(container->sequence);
			if (found != m_sequences.end())
			{
				Sequence& sequence = *found->second;
				sequence.isBusy = false;
				Tell(*sequence.playing, Callback::kEndOfSequenceItem);
				AdvanceSequence(sequence);
			}
		}
		else if (container->isOver)
		{
			ChildIsOver(container->parent, when);
		}
		else if (!container->isFollowing) // (a switch waits for another value)
		{
			StartNext(*container, 0, when, 0);
		}
	}

	// ---- sequences

	// Starts the next item when there is none; ends the sequence after the last one.
	void Engine::AdvanceSequence(Sequence& sequence)
	{
		Playing& playing = *sequence.playing;
		while (sequence.isStarted && !sequence.isBusy && !sequence.items.empty())
		{
			const Node* const node = m_library.FindNode(sequence.items.front());
			sequence.items.pop_front();
			if (!node)
			{
				continue;
			}
			ActiveContainer& container = AddContainer(*node, playing, nullptr);
			container.sequence = playing.id;
			sequence.isBusy = true;
			++container.active; // (so that it isn't over while it is being started)
			Start(*node, playing, &container, 0, m_now);
			if (--container.active == 0)
			{
				container.isOver = true;
				sequence.isBusy = false;
			}
		}
		if (sequence.isClosed && !sequence.isBusy && sequence.items.empty())
		{
			m_sequences.erase(Id(playing.id));
			Release(playing);
		}
	}
} // namespace sound
