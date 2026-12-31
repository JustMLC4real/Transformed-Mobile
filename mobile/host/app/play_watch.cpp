// Watches over the game while it is played: whether the picture is still a picture, the frames still come, and a race
// stays as fast as it began. It goes to the log; and what is certainly wrong also to a file, one word a line, so that
// the app can offer to report it at the next start (android/java/nl/sasrt/TroubleOffer.java). Nothing else is done about
// it.
//
//   SASRT_WATCH=<file>    unset: nothing is watched
#include "play_watch.h"
#include "run.h"
#include <algorithm>
#include <atomic>
#include <fcntl.h>
#include <pthread.h>
#include <set>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	const double kLongAgo = -1000;
	const double kStillRacing = 1; // seconds since the last update of a race

	const double kPictureEvery = 10;
	const double kNoPicture = .85; // so much of it in one colour (the rest: the speed, the map and the buttons)
	const int kTimesNoPicture = 3; // one after another: a flash or a fade is one colour, too

	const double kHangs = 15; // seconds without a frame, in a race

	const size_t kMinute = 60 * 1000; // ms of frames, for a line in the log

	std::atomic<double> g_raceUpdateAt{kLongAgo}, g_frameAt{kLongAgo};
	std::atomic<bool> g_wasRacing; // when the last frame came

	void Found(const char* what)
	{
		static std::set<std::string> s_found;
		if (!s_found.insert(what).second)
		{
			return;
		}
		Log("WATCH: %s", what);
		const int file = open(getenv("SASRT_WATCH"), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
		if (file >= 0)
		{
			dprintf(file, "%s\n", what);
			close(file);
		}
	}

	// Its own thread, as the others stand still when there is something to tell.
	void* WatchForHang(void*)
	{
		double awayAt = Seconds();
		while (true)
		{
			sleep(1);
			const double now = Seconds();
			if (!HostInFront())
			{
				awayAt = now;
			}
			if (g_wasRacing && now - std::max(g_frameAt.load(), awayAt) > kHangs)
			{
				Found("hang");
				return nullptr;
			}
		}
	}

	bool IsOn()
	{
		if (!getenv("SASRT_WATCH"))
		{
			return false;
		}
		static const bool s_isStarted = []
		{
			pthread_t thread;
			return pthread_create(&thread, nullptr, WatchForHang, nullptr) == 0;
		}();
		return s_isStarted;
	}

	// The frames of a minute's racing in one line, so that a log shows when it became slower.
	class Pace
	{
	public:
		void Add(double milliseconds)
		{
			m_frames.push_back(float(milliseconds));
			m_sum += milliseconds;
			if (m_sum < kMinute)
			{
				return;
			}
			std::sort(m_frames.begin(), m_frames.end());
			const auto at = [&](double part)
			{
				return m_frames[size_t(double(m_frames.size() - 1) * part)];
			};
			const float kSlow = 34;
			const auto slow = m_frames.end() - std::upper_bound(m_frames.begin(), m_frames.end(), kSlow);
			Log("minute %d of racing: a frame %.1f ms, the slowest of twenty %.1f, longer than %.0f: %.1f%%",
				++m_minutes, at(.5), at(.95), kSlow, 100.0 * double(slow) / double(m_frames.size()));
			m_frames.clear();
			m_sum = 0;
		}

	private:
		std::vector<float> m_frames;
		double m_sum = 0;
		int m_minutes = 0;
	};
} // namespace

void WatchRaceUpdate()
{
	g_raceUpdateAt = Seconds();
}

void WatchFrame()
{
	static Pace s_pace;
	if (!IsOn())
	{
		return;
	}
	const double now = Seconds();
	const bool isRacing = now - g_raceUpdateAt < kStillRacing;
	if (isRacing && g_wasRacing && now - g_frameAt < kStillRacing)
	{
		s_pace.Add((now - g_frameAt) * 1000);
	}
	g_wasRacing = isRacing;
	g_frameAt = now;
}

bool WatchWantsPicture()
{
	static double s_lastAt;
	if (!IsOn() || !g_wasRacing || Seconds() - s_lastAt < kPictureEvery)
	{
		return false;
	}
	s_lastAt = Seconds();
	return true;
}

void WatchPicture(const SmallPicture& picture)
{
	static int s_times;
	s_times = ShareOfOneColour(picture) > kNoPicture ? s_times + 1 : 0;
	if (s_times == kTimesNoPicture)
	{
		Log("the picture has been %06x for a while", unsigned(picture[picture.size() / 2] & 0xffffff));
		Found("nopicture");
	}
}
