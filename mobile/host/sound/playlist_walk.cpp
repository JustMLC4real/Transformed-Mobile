#include "playlist_walk.h"

namespace sound
{
	void PlaylistWalk::Start(const Node* playlist)
	{
		m_playlist = playlist;
		m_steps.clear();
		m_children.assign(playlist->items.size(), {});
		if (!playlist->items.empty())
		{
			FindChildren(0, 1);
			m_steps.push_back({0});
		}
	}

	// In the bank an item's children come after it, each at once with its own children. next: the first item that has
	// no parent yet; gives the same after this item.
	size_t PlaylistWalk::FindChildren(size_t item, size_t next)
	{
		const std::vector<PlaylistItem>& items = m_playlist->items;
		for (unsigned i = 0; i < items[item].children && next < items.size(); ++i)
		{
			const size_t child = next;
			m_children[item].push_back(child);
			next = FindChildren(child, child + 1);
		}
		return next;
	}

	void PlaylistWalk::JumpTo(Id item)
	{
		if (m_playlist->items.empty())
		{
			return;
		}
		const std::vector<Step> before = m_steps;
		m_steps.clear();
		if (!Descend(0, item))
		{
			m_steps = before;
		}
	}

	// Adds the steps from this item down to the wanted one; false (and no steps) when that isn't below it.
	bool PlaylistWalk::Descend(size_t item, Id wanted)
	{
		m_steps.push_back({item});
		if (m_playlist->items[item].id == wanted)
		{
			return true;
		}
		for (size_t i = 0; i < m_children[item].size(); ++i)
		{
			m_steps.back().nextChild = i + 1;
			if (Descend(m_children[item][i], wanted))
			{
				return true;
			}
		}
		m_steps.pop_back();
		return false;
	}

	Id PlaylistWalk::Next()
	{
		const int kEndless = 0;
		for (int guard = 0; guard < 1000 && !m_steps.empty(); ++guard) // (an endless list can be without segments)
		{
			Step& step = m_steps.back();
			const PlaylistItem& item = m_playlist->items[step.item];
			const std::vector<size_t>& children = m_children[step.item];
			if (children.empty())
			{
				if (item.segment && (item.timesToPlay == kEndless || step.timesPlayed < item.timesToPlay))
				{
					++step.timesPlayed;
					return item.segment;
				}
				m_steps.pop_back();
				continue;
			}
			if (step.nextChild < children.size())
			{
				const size_t child = children[step.nextChild++];
				m_steps.push_back({child});
				continue;
			}
			++step.timesPlayed;
			if (item.timesToPlay == kEndless || step.timesPlayed < item.timesToPlay)
			{
				step.nextChild = 0;
			}
			else
			{
				m_steps.pop_back();
			}
		}
		return 0;
	}
} // namespace sound
