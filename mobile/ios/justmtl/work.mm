#include "work.h"
#include "measure.h"
#include "notes.h"
#include "pass_times.h"
#include "show_times.h"
#include <algorithm>

namespace justmtl
{
	Work& g_work = *new Work; // (never taken down: Metal's threads go on until the very end)

	static constexpr u32 kShelf = 1 << 20;

	// ---- for who carries out the notes

	namespace
	{
		// What Metal is being told now.
		struct Lists
		{
			id<MTLCommandBuffer> commands, before;
			id<MTLRenderCommandEncoder> step;
			id<MTLBlitCommandEncoder> copies, copiesBefore;
		};

		Lists& s_lists = *new Lists;

		id<MTLCommandBuffer> OpenList()
		{
			s_lists.commands = s_lists.commands ?: [g_chip.queue commandBuffer];
			return s_lists.commands;
		}

		void SendBefore()
		{
			[s_lists.copiesBefore endEncoding];
			[s_lists.before commit];
			s_lists.copiesBefore = nil;
			s_lists.before = nil;
		}
	} // namespace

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

	Commands Work::BeginStep(MTLRenderPassDescriptor* step)
	{
		EndStep();
		Current();
		m_isInStep = true;
		notes::Keep(
			[step]
			{
				s_lists.step = [OpenList() renderCommandEncoderWithDescriptor:step];
				SetEncoder(s_lists.step);
			});
		return [StepEncoder only];
	}

	void Work::EndStep()
	{
		if (m_isInStep || m_isCopying)
		{
			m_isInStep = m_isCopying = false;
			notes::Keep(
				[]
				{
					[s_lists.step endEncoding];
					[s_lists.copies endEncoding];
					s_lists.step = nil;
					s_lists.copies = nil;
				});
		}
	}

	void Work::EndStep(const std::string& name)
	{
		EndStep();
		m_isCopyingBefore = false;
		notes::Keep(
			[name]
			{
				SendBefore(); // (it has to come first)
				id<MTLCommandBuffer> const commands = OpenList();
				pass_times::Add(commands, name);
				[commands commit];
				s_lists.commands = nil;
			});
	}

	CopyEncoder* Work::Copies()
	{
		if (!m_isCopying)
		{
			EndStep();
			Current();
			m_isCopying = true;
			notes::Keep(
				[]
				{
					s_lists.copies = [OpenList() blitCommandEncoder];
					SetEncoder(s_lists.copies, false);
				});
		}
		return [CopyEncoder only];
	}

	CopyEncoder* Work::Before()
	{
		if (!m_isCopyingBefore)
		{
			Current();
			m_isCopyingBefore = true;
			notes::Keep(
				[]
				{
					s_lists.before = [g_chip.queue commandBuffer];
					s_lists.copiesBefore = [s_lists.before blitCommandEncoder];
					SetEncoder(s_lists.copiesBefore, true);
				});
		}
		return [CopyEncoder before];
	}

	void Work::Submit(Signal, Signal shown)
	{
		EndStep();
		m_isCopyingBefore = false;
		m_framesShown += shown != nil;
		notes::Keep([this, shown, number = Current().number] { SendBatch(number, shown); });
		notes::Send();
		m_running.push_back(std::move(m_current));
		m_current = {};
		m_hasBatch = false;
		++m_now;
	}

	void Work::SendBatch(u64 number, Signal shown)
	{
		const Timed timed(Counter::kBatches);
		SendBefore();
		id<MTLCommandBuffer> const commands = OpenList();
		if (shown)
		{
			if (show_times::IsWanted())
			{
				show_times::Follow(shown);
			}
			[commands presentDrawable:shown];
		}
		const bool isLast = shown != nil;
		[commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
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
		[commands commit];
		s_lists.commands = nil;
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
