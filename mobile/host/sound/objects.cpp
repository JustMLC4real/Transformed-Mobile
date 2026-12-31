#include "objects.h"

namespace sound
{
	void Properties::Set(uint8_t property, Number value)
	{
		if (property < kProperties)
		{
			m_values[property] = value;
			m_present |= 1u << property;
		}
	}

	bool Node::IsUnder(Id ancestor) const
	{
		for (const Node* node = this; node; node = node->parent)
		{
			if (node->id == ancestor)
			{
				return true;
			}
		}
		return false;
	}

	const MusicTiming& Node::TimingOfMusic() const
	{
		const Node* node = this;
		while (!node->timing.isOwn && node->parent && node->parent->IsMusic())
		{
			node = node->parent;
		}
		return node->timing;
	}

	bool Bus::IsUnder(Id ancestor) const
	{
		for (const Bus* bus = this; bus; bus = bus->parent)
		{
			if (bus->id == ancestor)
			{
				return true;
			}
		}
		return false;
	}

	Id DialogueEvent::Choose(const Id* values, unsigned count) const
	{
		if (tree.empty() || count != arguments.size())
		{
			return 0;
		}
		return Choose(values, 0, 0);
	}

	// The branch of the value itself goes before the one for any other.
	Id DialogueEvent::Choose(const Id* values, size_t branch, size_t level) const
	{
		const Branch& from = tree[branch];
		if (level == arguments.size())
		{
			return from.node;
		}
		for (const Id wanted : {values[level], Id(0)})
		{
			for (size_t child = from.firstChild; child < size_t(from.firstChild) + from.children; ++child)
			{
				if (child < tree.size() && tree[child].value == wanted)
				{
					if (const Id node = Choose(values, child, level + 1))
					{
						return node;
					}
				}
			}
		}
		return 0;
	}
} // namespace sound
