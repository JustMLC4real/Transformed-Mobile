// What Metal has to do, noted by the thread that draws and given to Metal by a thread of its own: that costs a part of the time of
// drawing, and the game goes on meanwhile. Metal gets the same commands in the same order as without this. (JustVK's file of this
// name does the same for Vulkan.)
//
// SASRT_DRAWSATONCE=1: the thread that draws does it all by itself.
#pragma once
#include "driver.h"
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace justmtl::notes
{
	// What each note starts with; what it has to do comes after it.
	struct Note
	{
		void (*carryOut)(Note& note); // after which it is gone
		size_t size;
	};

	extern bool g_isNoting;

	// Memory for a note, after those before it.
	void* Take(size_t size);

	// call: is done later, after all that was noted before. A picture or a buffer that it uses needs no holding on to: those stay
	// until all is done that was noted while they were there (Picture, Work::Drop).
	template <class Call>
	void Keep(Call&& call)
	{
		struct Own : Note
		{
			std::decay_t<Call> call;

			static void CarryOut(Note& note)
			{
				Own& own = static_cast<Own&>(note);
				own.call();
				own.~Own();
			}
		};

		static_assert(alignof(Own) <= alignof(u64));
		if (!g_isNoting)
		{
			@autoreleasepool
			{
				call();
			}
			return;
		}
		const size_t size = (sizeof(Own) + alignof(u64) - 1) & ~(alignof(u64) - 1);
		new (Take(size)) Own{{Own::CarryOut, size}, std::forward<Call>(call)};
	}

	// Once the ways are chosen (ways.h).
	void Start();
	// All that was noted until now is on its way to Metal. (Else that happens each time that there are many.)
	void Send();
} // namespace justmtl::notes
