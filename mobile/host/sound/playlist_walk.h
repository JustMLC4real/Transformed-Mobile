// Goes through a playlist of music, which is a tree: an item is a segment, or a list of items that is played as a
// whole.
#pragma once
#include "objects.h"
#include <cstddef>
#include <vector>

namespace sound
{
	class PlaylistWalk
	{
	public:
		void Start(const Node* playlist);

		// To this item; if it isn't there, nothing changes.
		void JumpTo(Id item);

		// The next segment; 0 at the end.
		Id Next();

	private:
		// An item that is being played, with those above it.
		struct Step
		{
			size_t item;
			size_t nextChild = 0;
			int timesPlayed = 0;
		};

		size_t FindChildren(size_t item, size_t next);
		bool Descend(size_t item, Id wanted);

		const Node* m_playlist = nullptr;
		std::vector<std::vector<size_t>> m_children; // of each item, by their numbers
		std::vector<Step> m_steps;
	};
} // namespace sound
