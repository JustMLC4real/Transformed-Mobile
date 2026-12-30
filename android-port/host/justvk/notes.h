// The commands for the graphics chip, noted by the thread that draws and given to the driver by the one that sends
// (work.h). A driver takes long for a command, half of the time that drawing costs; the game goes on meanwhile. The
// driver gets the same commands in the same order as without this, and all that write or send them come from one
// thread.
//
// None of the callers knows of it: vk's own functions for commands are exchanged for those that note them.
#pragma once
#include "driver.h"
#include <memory>

namespace justvk::notes
{
	// A piece of memory with commands, the one after the other, and with all that they point to.
	class Page
	{
	public:
		explicit Page(size_t size) : m_data(new u64[size / sizeof(u64)]), m_size(size) {}

		// nullptr: it is full. (It never moves: commands point into it.)
		void* Take(size_t size);
		// Gives all of it to the driver, after which it is empty.
		void CarryOut();

		bool IsEmpty() const { return !m_used; }

		bool IsUsual() const;

	private:
		const std::unique_ptr<u64[]> m_data;
		const size_t m_size;
		size_t m_used = 0;
	};

	// From now on commands are noted. Once the driver's functions are known.
	void Start();
	// What isn't yet given to the thread that sends; nullptr: nothing. All of a batch has to be before it is sent.
	std::unique_ptr<Page> TakePage();
	// To be used again. For any thread.
	void GiveBack(std::unique_ptr<Page> page);
} // namespace justvk::notes
