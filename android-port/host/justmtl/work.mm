#include "work.h"
#include "measure.h"
#include "pass_times.h"
#include "show_times.h"
#include <algorithm>

namespace justmtl
{
	Work& g_work = *new Work; // (never taken down: Metal's threads go on until the very end)

	static constexpr u32 kShelf = 1 << 20;

	// ---- batches

	Work::Batch& Work::Current()
	{
		if (m_hasBatch)
		{
			return m_current;
		}
		while (!m_running.empty() && IsDone(m_running.front().number))
		{
			Batch& batch = m_running.front();
			for (Room& room : batch.rooms)
			{
				GiveRoom(room);
			}
			batch.rooms.clear();
			batch.shelf = 0;
			batch.shelfAt = 0;
			batch.commands = batch.before = nil;
			m_spare.push_back(std::move(batch));
			m_running.pop_front();
		}
		if (m_spare.empty())
		{
			m_current = {};
		}
		else
		{
			m_current = std::move(m_spare.back());
			m_spare.pop_back();
		}
		m_current.number = m_now;
		m_hasBatch = true;
		return m_current;
	}

	id<MTLRenderCommandEncoder> Work::BeginStep(MTLRenderPassDescriptor* step)
	{
		EndStep();
		@autoreleasepool
		{
			Batch& batch = Current();
			batch.commands = batch.commands ?: [g_chip.queue commandBuffer];
			m_step = [batch.commands renderCommandEncoderWithDescriptor:step];
		}
		return m_step;
	}

	void Work::EndStep()
	{
		[m_step endEncoding];
		[m_copies endEncoding];
		m_step = nil;
		m_copies = nil;
	}

	void Work::EndStep(const std::string& name)
	{
		EndStep();
		Batch& batch = Current();
		if (batch.before) // (it has to come first)
		{
			[m_copiesBefore endEncoding];
			m_copiesBefore = nil;
			[batch.before commit];
			batch.before = nil;
		}
		pass_times::Add(batch.commands, name);
		[batch.commands commit];
		batch.commands = nil;
	}

	id<MTLBlitCommandEncoder> Work::Copies()
	{
		if (!m_copies)
		{
			EndStep();
			@autoreleasepool
			{
				Batch& batch = Current();
				batch.commands = batch.commands ?: [g_chip.queue commandBuffer];
				m_copies = [batch.commands blitCommandEncoder];
			}
		}
		return m_copies;
	}

	id<MTLBlitCommandEncoder> Work::Before()
	{
		if (!m_copiesBefore)
		{
			@autoreleasepool
			{
				Batch& batch = Current();
				batch.before = [g_chip.queue commandBuffer];
				m_copiesBefore = [batch.before blitCommandEncoder];
			}
		}
		return m_copiesBefore;
	}

	void Work::Submit(Signal, Signal shown)
	{
		const Timed timed(Counter::kBatches);
		EndStep();
		@autoreleasepool
		{
			Batch& batch = Current();
			if (batch.before)
			{
				[m_copiesBefore endEncoding];
				m_copiesBefore = nil;
				[batch.before commit];
			}
			batch.commands = batch.commands ?: [g_chip.queue commandBuffer];
			if (shown)
			{
				if (show_times::IsWanted())
				{
					show_times::Follow(shown);
				}
				[batch.commands presentDrawable:shown];
				++m_framesShown;
			}
			const u64 number = batch.number;
			const bool isLast = shown != nil;
			[batch.commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
				if (done.error)
				{
					Log("the chip did not do a batch: %s", done.error.localizedDescription.UTF8String);
				}
				if (show_times::IsWanted())
				{
					show_times::AddWork(done.GPUStartTime, done.GPUEndTime, isLast);
				}
				Done(number, done.GPUStartTime, done.GPUEndTime);
			}];
			[batch.commands commit];
			m_running.push_back(std::move(batch));
			m_current = {};
			m_hasBatch = false;
			++m_now;
		}
	}

	// ---- waiting

	void Work::Done(u64 number, double start, double end)
	{
		{
			std::lock_guard<std::mutex> hold(m_doneLock);
			m_idleTime += m_lastEnd ? std::max(start - m_lastEnd, 0.0) : 0;
			m_lastEnd = std::max(m_lastEnd, end);
			m_done.store(std::max(number, m_done.load()), std::memory_order_release);
		}
		m_isDone.notify_all();
	}

	void Work::Wait(u64 number)
	{
		if (IsDone(number))
		{
			return;
		}
		const Timed timed(Counter::kWaits);
		std::unique_lock<std::mutex> hold(m_doneLock);
		m_isDone.wait(hold, [&] { return IsDone(number); });
	}

	u64 Work::IdleTime()
	{
		std::lock_guard<std::mutex> hold(m_doneLock);
		return u64(m_idleTime * 1e6);
	}

	// ---- what a batch uses

	Space Work::Take(u32 size, u32 alignment)
	{
		Batch& batch = Current();
		while (true)
		{
			if (batch.shelf == batch.shelves.size())
			{
				batch.shelves.push_back(TakeRoom(std::max(size, kShelf), RoomKind::kForChip));
			}
			const Room& shelf = batch.shelves[batch.shelf];
			const u64 at = (shelf.at + batch.shelfAt + alignment - 1) / alignment * alignment;
			if (at + size <= shelf.at + shelf.size)
			{
				batch.shelfAt = at + size - shelf.at;
				return {shelf.buffer, at, shelf.data + (at - shelf.at)};
			}
			if (!shelf.data)
			{
				Log("no memory for %u bytes", size);
				abort();
			}
			++batch.shelf;
			batch.shelfAt = 0;
		}
	}

	void Work::Drop(Room room)
	{
		Current().rooms.push_back(room);
	}
} // namespace justmtl
