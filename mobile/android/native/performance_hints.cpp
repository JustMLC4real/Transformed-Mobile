// Android's performance hints: it is told what each frame costs and how many a second are wanted, so that it runs the
// chips fast enough for that and no faster. SASRT_HINT=0 leaves it out.
//
// The cost is the work alone: the processor time of the busiest thread and the busy time of the video chip. With the
// waiting for the 60 a second counted in, every frame would look like a full one, and the chips would be run faster
// (and warmer) for nothing.
//
// The functions are looked up by name, because not every Android that the app runs on has them.
#include "app/frame_cost.h"
#include "run.h"
#include <algorithm>
#include <dlfcn.h>
#include <stdlib.h>
#include <time.h>
#include <type_traits>

namespace
{
	int64_t Nanoseconds()
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		return int64_t(now.tv_sec) * 1000000000 + now.tv_nsec;
	}

	// The part of Android that takes the hints.
	class HintSession
	{
	public:
		// Whether this Android has them all.
		bool FindFunctions()
		{
			void* const library = dlopen("libandroid.so", RTLD_NOW);
			const auto find = [library](auto*& function, const char* name)
			{
				function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(library, name));
				return function != nullptr;
			};
			return find(m_getManager, "APerformanceHint_getManager") &&
				   find(m_createSession, "APerformanceHint_createSession") &&
				   find(m_report, "APerformanceHint_reportActualWorkDuration2") &&
				   find(m_createWork, "AWorkDuration_create") &&
				   find(m_setStart, "AWorkDuration_setWorkPeriodStartTimestampNanos") &&
				   find(m_setTotal, "AWorkDuration_setActualTotalDurationNanos") &&
				   find(m_setProcessor, "AWorkDuration_setActualCpuDurationNanos") &&
				   find(m_setVideoChip, "AWorkDuration_setActualGpuDurationNanos");
		}

		bool Open(const std::vector<int32_t>& threads, int64_t nanosecondsPerFrame)
		{
			void* const manager = m_getManager();
			m_session =
				manager ? m_createSession(manager, threads.data(), threads.size(), nanosecondsPerFrame) : nullptr;
			m_work = m_createWork();
			return m_session != nullptr;
		}

		void Tell(int64_t start, int64_t processor, int64_t videoChip)
		{
			m_setStart(m_work, start);
			m_setTotal(m_work, std::max(videoChip, processor));
			m_setProcessor(m_work, processor);
			m_setVideoChip(m_work, videoChip);
			m_report(m_session, m_work);
		}

	private:
		typedef void SetNanoseconds(void* work, int64_t value);

		void* (*m_getManager)();
		void* (*m_createSession)(void* manager, const int32_t* threads, size_t count, int64_t nanosecondsPerFrame);
		int64_t (*m_report)(void* session, void* work);
		void* (*m_createWork)();
		SetNanoseconds *m_setStart, *m_setTotal, *m_setProcessor, *m_setVideoChip;
		void *m_session, *m_work;
	};

	// The average cost of a frame, in the log now and then.
	class CostLog
	{
	public:
		void Add(int64_t frame, int64_t processor, int64_t videoChip)
		{
			m_frame += frame;
			m_processor += processor;
			m_videoChip += videoChip;
			if (++m_frames == kFrames)
			{
				const double kToMilliseconds = kFrames * 1e6;
				Log("a frame: %.1f ms, the busiest thread %.1f, the video chip %.1f", m_frame / kToMilliseconds,
					m_processor / kToMilliseconds, m_videoChip / kToMilliseconds);
				*this = CostLog();
			}
		}

	private:
		static const int kFrames = 600;
		int64_t m_frame = 0, m_processor = 0, m_videoChip = 0;
		int m_frames = 0;
	};

	class PerformanceHints
	{
	public:
		void FrameShown()
		{
			if (m_state == kOff)
			{
				return;
			}
			const int64_t now = Nanoseconds(), start = m_lastFrame;
			m_lastFrame = now;
			if (m_state == kWaiting)
			{
				if (m_framesWaited++ == kFramesBeforeStart)
				{
					m_state = Start() ? kOn : kOff;
				}
				return;
			}
			Tell(start, now - start);
		}

	private:
		enum State
		{
			kOff,
			kWaiting,
			kOn
		};

		// By then all threads are there.
		static const int kFramesBeforeStart = 100;

		// The start screen's frames a second; without a limit, as in its test, as many as a fast screen shows.
		static int WantedRate()
		{
			const char* const limit = getenv("SART_FRAMECAP");
			if (!limit)
			{
				return 60;
			}
			return atoi(limit) <= 0 ? 144 : atoi(limit);
		}

		bool Start()
		{
			const char* const setting = getenv("SASRT_HINT");
			if (setting && *setting == '0')
			{
				return false;
			}
			if (!m_session.FindFunctions() || !g_gpuIdleTime)
			{
				return false;
			}
			m_threads = WorkThreads();
			const bool isOpen = m_session.Open(m_threads, 1000000000 / WantedRate());
			Log("performance hints: %s, %zu threads", isOpen ? "on" : "not given", m_threads.size());
			if (!isOpen)
			{
				return false;
			}
			m_threadTimes.assign(m_threads.size(), 0);
			m_lastIdle = g_gpuIdleTime();
			return true;
		}

		void Tell(int64_t start, int64_t frame)
		{
			const int64_t kLongestFrame = 200000000; // what takes longer is loading
			const int64_t idle = g_gpuIdleTime();
			const int64_t videoChip = std::max(frame - (idle - m_lastIdle) * 1000, kLeastCost);
			m_lastIdle = idle;
			const int64_t processor = BusiestThread();
			if (frame > kLongestFrame)
			{
				return;
			}
			m_costLog.Add(frame, processor, videoChip);
			m_session.Tell(start, processor, videoChip);
		}

		// The processor time that the thread that worked most has used since the last frame.
		int64_t BusiestThread()
		{
			int64_t most = kLeastCost;
			for (size_t i = 0; i < m_threads.size(); ++i)
			{
				const int64_t time = ThreadTime(m_threads[i]);
				if (!time)
				{
					continue;
				}
				if (m_threadTimes[i])
				{
					most = std::max(most, time - m_threadTimes[i]);
				}
				m_threadTimes[i] = time;
			}
			return most;
		}

		static constexpr int64_t kLeastCost = 100000; // Android takes no 0

		State m_state = kWaiting;
		int m_framesWaited = 0;
		int64_t m_lastFrame = 0, m_lastIdle = 0;
		std::vector<int32_t> m_threads;
		std::vector<int64_t> m_threadTimes; // at the last frame
		HintSession m_session;
		CostLog m_costLog;
	};
} // namespace

void HintFrame()
{
	static PerformanceHints hints;
	hints.FrameShown();
}
