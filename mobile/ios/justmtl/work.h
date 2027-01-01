// The work that is given to the graphics chip, one batch after another, and what has to stay until such a batch is done. All of
// this is for whoever holds the device (device9.h), unless it says otherwise.
#pragma once
#include "encoders.h"
#include "memory.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace justmtl
{
	// A place for data that only the batch of this moment needs.
	struct Space
	{
		__unsafe_unretained id<MTLBuffer> buffer;
		u64 at;
		u8* data;
	};

	class Work
	{
	public:
		// The batch that is being made. It gets a higher number each time.
		u64 Now() const { return m_now; }

		// ---- its commands

		// A step of drawing, until something else is begun.
		Commands BeginStep(MTLRenderPassDescriptor* step);
		void EndStep();
		// For measuring (pass_times.h): the step that ended gets a list of commands of its own.
		void EndStep(const std::string& name);
		// For copying, after what was drawn so far. No step may be going on.
		CopyEncoder* Copies();
		// The same, but it comes before all others: filling pictures that the batch didn't use yet.
		CopyEncoder* Before();

		// Sends it off. shown: the window's picture to show when it is done; may be nil. (The other is JustVK's.)
		void Submit(Signal, Signal shown);

		// ---- whether it is done; for any thread

		bool IsDone(u64 number) const { return m_done.load(std::memory_order_acquire) >= number; }

		// It must have been sent off.
		void Wait(u64 number);

		// How many pictures the window took so far.
		u32 FramesShown() const { return m_framesShown; }

		// Microseconds that the chip had nothing to do, since the beginning.
		u64 IdleTime();

		// ---- what it uses

		Space Take(u32 size, u32 alignment = 16);
		// It goes back when all is done that was started until now.
		void Drop(Room room);

	private:
		struct Batch
		{
			u64 number = 0;
			std::vector<Room> shelves;
			size_t shelf = 0;
			u64 shelfAt = 0;
			std::vector<Room> rooms;
		};

		Batch& Current();
		// (by who carries out the notes)
		void SendBatch(u64 number, Signal shown);
		void Done(u64 number, double start, double end);

		u64 m_now = 1;
		bool m_hasBatch = false;
		Batch m_current;
		std::deque<Batch> m_running; // sent off, the oldest first
		std::vector<Batch> m_spare;
		bool m_isInStep = false, m_isCopying = false, m_isCopyingBefore = false; // as far as is noted

		std::atomic<u32> m_framesShown{0};
		std::mutex m_doneLock;
		std::condition_variable m_isDone;
		std::atomic<u64> m_done{0};
		double m_idleTime = 0, m_lastEnd = 0; // seconds
	};

	extern Work& g_work;
} // namespace justmtl
