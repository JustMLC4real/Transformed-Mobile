// How large the 3D scene is drawn, in percent of the screen's width and height; the menus, the race screen and the
// buttons are always at full size. The game asks for it (h_SceneScale).
//
// SASRT_SCENE=<percent> (25 to 100) sets it; without that it is 100. With SASRT_SCENE=auto it goes down in steps of 5
// while the video chip needs more than a 60th of a second for a frame, and up again when it has had room enough for a
// while. SASRT_SCENELOG=1 puts in the log what was measured, each second.
#include "scene_scale.h"
#include "stats.h"
#include "guest.h"
#include "run.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>

namespace
{
	const int kStep = 5, kLeast = 65;                               // percent
	const double kTooSlow = 16.2, kGoalDown = 15.2, kGoalUp = 14.2; // milliseconds for a frame
	const double kFullRate = 58.5;  // frames a second: when it is reached, nothing is wrong
	const double kLoadingRate = 15; // slower than this it is loading, and there is nothing to be learned
	const int kCalmPeriods = 4;     // with room enough, before it goes up
	const double kPixelsPart = .8;  // the part of the time that goes with the number of pixels

	int g_percent = 100;

	double Now() // seconds
	{
		return d3d9::Nanoseconds() / 1e9;
	}

	// What SASRT_SCENE sets; 0: it is to be worked out.
	std::atomic<int>& AskedPercent()
	{
		static const char* const asked = getenv("SASRT_SCENE");
		static std::atomic<int> percent = asked ? atoi(asked) : 100;
		return percent;
	}

	int FixedPercent()
	{
		const int percent = AskedPercent();
		return percent ? std::clamp(percent, 25, 100) : 0;
	}

	struct Speed
	{
		double milliseconds; // that the video chip works on a frame
		double rate;         // frames a second
	};

	// Gives the speed over the last second, once a second.
	class Meter
	{
	public:
		Meter() : m_start(Now()), m_idle(g_gpuIdleTime()) {}

		bool CountFrame(Speed& speed)
		{
			const double now = Now();
			++m_frames;
			if (now - m_start < 1)
			{
				return false;
			}
			const u64 idle = g_gpuIdleTime();
			const double busy = (now - m_start) * 1000 - double(idle - m_idle) / 1000;
			speed = {busy / m_frames, m_frames / (now - m_start)};
			m_start = now;
			m_idle = idle;
			m_frames = 0;
			return true;
		}

	private:
		double m_start;
		u64 m_idle; // microseconds, since the beginning
		int m_frames = 0;
	};

	// How long a frame would take at another size.
	double Expect(double milliseconds, int percent)
	{
		const double scale = double(percent) / g_percent;
		return milliseconds * (1 - kPixelsPart + kPixelsPart * scale * scale);
	}

	int ChoosePercent(const Speed& speed)
	{
		static int calmPeriods;
		int percent = g_percent;
		if (speed.milliseconds > kTooSlow && speed.rate < kFullRate)
		{
			while (percent > kLeast && Expect(speed.milliseconds, percent) > kGoalDown)
			{
				percent -= kStep;
			}
			calmPeriods = 0;
		}
		else if (g_percent < 100 && Expect(speed.milliseconds, g_percent + kStep) < kGoalUp)
		{
			if (++calmPeriods >= kCalmPeriods)
			{
				percent += kStep;
				calmPeriods = 0;
			}
		}
		else
		{
			calmPeriods = 0;
		}
		return percent;
	}

	// (the game asks before its first frame is shown: a fixed size holds from then, or its pictures are made twice)
	i32 h_SceneScale()
	{
		return FixedPercent() ? FixedPercent() : g_percent;
	}

	const Export sceneScale[] = {{"h_SceneScale", (void*)&h_SceneScale}};
	EXPORTS(sceneScale);
} // namespace

void SetSceneScale(int percent)
{
	AskedPercent() = percent;
}

void StepSceneScale()
{
	if (FixedPercent())
	{
		g_percent = FixedPercent();
		return;
	}
	if (!g_gpuIdleTime)
	{
		return;
	}
	static Meter meter;
	Speed speed;
	if (!meter.CountFrame(speed) || speed.rate < kLoadingRate)
	{
		return;
	}
	static const bool isLogged = getenv("SASRT_SCENELOG");
	if (isLogged)
	{
		Log("scene %d%%: %.1f ms, %.0f a second", g_percent, speed.milliseconds, speed.rate);
	}
	const int percent = ChoosePercent(speed);
	if (percent != g_percent)
	{
		Log("scene %d%% -> %d%% (%.1f ms, %.0f a second)", g_percent, percent, speed.milliseconds, speed.rate);
		g_percent = percent;
	}
}
