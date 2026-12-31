#include "stats.h"
#include "objects.h"
#include "run.h"
#include <algorithm>
#include <map>
#include <time.h>
#include <tuple>

namespace d3d9
{
	std::atomic<bool> g_isCounting;

	namespace
	{
		const size_t kMostLines = 14;

		std::atomic<Stat*> g_firstStat;

		struct LockTotal
		{
			int count = 0;
			u64 bytes = 0;
		};

		std::map<std::string, LockTotal> g_bufferLocks; // by what they are; g_objectLock guards it

		void ReportMethods(int frames)
		{
			std::vector<Stat*> stats;
			for (Stat* stat = g_firstStat; stat; stat = stat->next)
			{
				stats.push_back(stat);
			}
			std::sort(stats.begin(), stats.end(), [](Stat* a, Stat* b) { return a->time > b->time; });
			for (size_t i = 0; i < std::min(stats.size(), kMostLines); ++i)
			{
				const Stat& stat = *stats[i];
				if (stat.calls)
				{
					Log("    %-34s %8.1f calls a frame, %8.3f ms a frame", stat.name, double(stat.calls) / frames,
						stat.time / 1e6 / frames);
				}
			}
			for (Stat* const stat : stats)
			{
				stat->calls = 0;
				stat->time = 0;
			}
		}

		void ReportBufferLocks(int frames)
		{
			struct Line
			{
				u64 bytes;
				std::string text;
			};

			std::lock_guard<std::mutex> hold(g_objectLock);
			std::vector<Line> lines;
			for (const auto& [text, total] : g_bufferLocks)
			{
				lines.push_back({total.bytes, text + " x" + std::to_string(total.count)});
			}
			std::sort(lines.begin(), lines.end(),
				[](const Line& a, const Line& b) { return std::tie(a.bytes, a.text) > std::tie(b.bytes, b.text); });
			for (size_t i = 0; i < std::min(lines.size(), kMostLines); ++i)
			{
				Log("    locked %8.1f KB a frame: %s", double(lines[i].bytes) / 1024 / frames, lines[i].text.c_str());
			}
			g_bufferLocks.clear();
		}
	} // namespace

	u64 Nanoseconds()
	{
		timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		return u64(now.tv_sec) * 1000000000 + now.tv_nsec;
	}

	Stat::Stat(const char* name) : name(name), next(g_firstStat)
	{
		while (!g_firstStat.compare_exchange_weak(next, this))
		{
		}
	}

	void CountBufferLock(const char* kind, bool isWhole, u32 bufferSize, u32 usage, u32 flags, u32 lockedSize)
	{
		char text[100];
		snprintf(text, sizeof(text), "%s of %u, usage %x, flags %x, %s", isWhole ? "whole" : "part", bufferSize, usage,
			flags, kind);
		std::lock_guard<std::mutex> hold(g_objectLock);
		LockTotal& total = g_bufferLocks[text];
		++total.count;
		total.bytes += lockedSize;
	}
} // namespace d3d9

void HostD3DReport(int frames)
{
	if (d3d9::g_isCounting && frames)
	{
		d3d9::ReportMethods(frames);
		d3d9::ReportBufferLocks(frames);
	}
}
