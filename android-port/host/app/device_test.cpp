// The start screen's test (LauncherActivity): how long each picture level takes this device for a frame of a race.
//
// Every level draws the very same frames. The race drives by itself at the lowest level, which needs the least memory;
// at some heavy places the world is held still (guest/src/test/DeviceTest.cpp) and is drawn at each level in turn, from
// the lowest up, until one is too slow. The race is the same on every device, and so are the places. What the game's
// own work costs, which stands still then, is measured while driving. Then the race goes on for a trial at the highest
// level that should keep to 60 frames a second, each of them on the screen now; if it doesn't, at the one below it, and
// so on.
//
//   SASRT_TEST=<file>        where the result goes: a line for each level, <name>=<video chip>,<processor>,
//   milliseconds
//                            a frame. trying=<name>: the game ended while that level was drawn.
//   SASRT_TESTLEVELS=<name>:<VAR>=<value>,<VAR>=<value>;<name>:...    the levels, the lowest first
//   SASRT_TESTSTOP=<ms>      no level is tried above one that takes the video chip longer
//   SASRT_TESTSPOTS=<n>,...  other places: updates (60 a second) since the race began
//   SASRT_TESTTRIAL=1        for testing: the trials begin at the highest level, whatever was measured
//
// At the end the time of each step of drawing goes to the log, for the highest level tried; then the game ends.
#include "device_test.h"
#include "d3d9/scene_scale.h"
#include "frame_cost.h"
#include "run.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	const char* const kUsualSpots = "300,540,780,1260"; // (the heaviest of those that were tried)
	const double kUpdatesASecond = 60;

	// Seconds, from a change on, until the times are right again: at its first use a level's programs are still made.
	const double kSettleFirst = 1.5, kSettle = .4, kSettleDriving = 1.5;
	const int kSettleFrames = 8;
	const double kMeasured = 1, kMostMeasured = 3;
	const int kFewestFrames = 10;
	// The picture stands still while a level is measured. So few of its frames go to the screen, as waiting for that
	// would make all levels that are faster than the screen look the same.
	const u32 kShowEvery = 100; // ms
	const double kPassesMeasured = 4, kMostPassesMeasured = 8;

	// The trial: what holds a device back when each frame goes to its screen can't be seen while the picture stands
	// still.
	const double kSettleTrial = 2, kTrial = 6;
	const double kTrialFrame = 1000 / 60.0;                // the limit during it, in ms
	const double kMissed = 1.1;                            // so much longer than that, a level doesn't keep to it
	const double kHotVideoChip = 1.4, kHotProcessor = 1.2; // as FrameRates.java
	const double kLastPicture = .6;                        // with the bar full

	// The parts of the test's bar.
	const double kLoadingPart = .25, kTrialPart = .1, kPassesPart = .05, kUsualLoading = 12;
	const double kDrivingPart = .35; // of the way to a spot and what is done there

	// A level is still tried when the processor takes about as long as this: a higher level is as fast then.
	const double kAsSlowAsProcessor = 1.07;

	// Milliseconds a frame.
	struct Cost
	{
		double videoChip = 0;
		std::vector<double> threads;

		void Add(const Cost& other)
		{
			videoChip += other.videoChip;
			threads.resize(std::max(threads.size(), other.threads.size()));
			for (size_t i = 0; i < other.threads.size(); ++i)
			{
				threads[i] += other.threads[i];
			}
		}
	};

	struct Level
	{
		std::string name;
		std::vector<std::pair<std::string, std::string>> settings;
		Cost sum;
		int times = 0; // that it was measured

		double VideoChip() const { return sum.videoChip / times; }
	};

	std::vector<std::string> Split(const std::string& text, char separator)
	{
		std::vector<std::string> parts;
		std::istringstream stream(text);
		for (std::string part; std::getline(stream, part, separator);)
		{
			parts.push_back(part);
		}
		return parts;
	}

	std::string Given(const char* name, const char* otherwise = "")
	{
		const char* const value = getenv(name);
		return value ? value : otherwise;
	}

	std::vector<Level> ReadLevels()
	{
		std::vector<Level> levels;
		for (const std::string& text : Split(Given("SASRT_TESTLEVELS"), ';'))
		{
			Level level;
			const size_t colon = text.find(':');
			level.name = text.substr(0, colon);
			for (const std::string& setting : Split(text.substr(colon + 1), ','))
			{
				const size_t equals = setting.find('=');
				level.settings.emplace_back(setting.substr(0, equals), setting.substr(equals + 1));
			}
			levels.push_back(level);
		}
		return levels;
	}

	std::vector<int> ReadSpots()
	{
		std::vector<int> spots;
		for (const std::string& text : Split(Given("SASRT_TESTSPOTS", kUsualSpots), ','))
		{
			spots.push_back(atoi(text.c_str()));
		}
		return spots;
	}

	// Measures over a number of frames. On the drawing thread.
	class Meter
	{
	public:
		void Start(double now)
		{
			if (m_threads.empty())
			{
				m_threads = WorkThreads();
			}
			m_start = now;
			m_frames = 0;
			m_idle = Idle();
			m_threadTimes = Times();
		}

		void CountFrame() { ++m_frames; }

		int Frames() const { return m_frames; }

		double Seconds(double now) const { return now - m_start; }

		Cost Read(double now) const
		{
			Cost cost;
			const double frame = (now - m_start) * 1000 / m_frames;
			cost.videoChip = g_gpuIdleTime ? frame - double(Idle() - m_idle) / 1e3 / m_frames : frame;
			const std::vector<int64_t> times = Times();
			for (size_t i = 0; i < times.size(); ++i)
			{
				cost.threads.push_back(double(times[i] - m_threadTimes[i]) / 1e6 / m_frames);
			}
			return cost;
		}

	private:
		static int64_t Idle() { return g_gpuIdleTime ? g_gpuIdleTime() : 0; }

		std::vector<int64_t> Times() const
		{
			std::vector<int64_t> times;
			for (int32_t thread : m_threads)
			{
				times.push_back(ThreadTime(thread));
			}
			return times;
		}

		double m_start = 0;
		int m_frames = 0;
		int64_t m_idle = 0;
		std::vector<int32_t> m_threads;
		std::vector<int64_t> m_threadTimes;
	};

	// The game's thread drives and changes the settings, the drawing thread measures, the app's shows how far it is.
	class DeviceTest
	{
	public:
		bool IsOn() const { return !m_resultPath.empty() && !m_levels.empty(); }

		// ---- on the game's thread

		// After each update of the race. True: the world is to be held.
		bool AfterUpdate()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (m_updates++ == 0)
			{
				Begin(Step::Driving, 0);
			}
			if (m_step != Step::Driving || m_updates < m_spots[m_spot])
			{
				return false;
			}
			Begin(Step::Held, 0);
			return true;
		}

		bool IsHeld()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			return m_step != Step::Driving && m_step != Step::Trial;
		}

		// True, once: the environment has the settings of another level.
		bool TakeNewLevel()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (!m_isNew)
			{
				return false;
			}
			m_isNew = false;
			for (const auto& [name, value] : m_levels[m_level].settings)
			{
				setenv(name.c_str(), value.c_str(), 1);
				if (name == "SASRT_SCENE")
				{
					SetSceneScale(atoi(value.c_str()));
				}
			}
			setenv("SART_FRAMECAP", m_step == Step::Held ? "0" : "60", 1);
			return true;
		}

		// ---- on the drawing thread

		void FrameShown()
		{
			std::unique_lock<std::mutex> hold(m_lock);
			if (m_isPaused)
			{
				return; // (one that was still on its way)
			}
			const double now = ::Seconds();
			switch (m_step)
			{
			case Step::Loading:
				break;
			case Step::Driving:
				MeasureDriving(now);
				break;
			case Step::Held:
				MeasureLevel(now);
				break;
			case Step::Trial:
				MeasureTrial(now);
				break;
			case Step::Passes:
				if (!g_measurePasses(0) || now - m_stepStart > kMostPassesMeasured)
				{
					End();
				}
				break;
			case Step::Done:
				hold.unlock();
				usleep(useconds_t(kLastPicture * 1e6)); // (the last lines are on their way to the log, too)
				_exit(0);
			}
		}

		// ---- on the app's thread

		int LevelShown()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			return m_step == Step::Loading ? -1 : m_level;
		}

		// From 0 to 1.
		double Progress()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			const double since = (m_isPaused ? m_pausedAt : ::Seconds()) - m_stepStart;
			switch (m_step)
			{
			case Step::Loading:
				return kLoadingPart * (1 - exp(-since / kUsualLoading));
			case Step::Driving:
			{
				const int from = m_spot ? m_spots[m_spot - 1] : 0;
				return AtSpot(kDrivingPart * (m_updates - from) / (m_spots[m_spot] - from));
			}
			case Step::Held:
			{
				const double part = std::min(1.0, since / (Settle() + kMeasured));
				return AtSpot(kDrivingPart + (1 - kDrivingPart) * (m_level + part) / double(m_levels.size()));
			}
			case Step::Trial:
			{
				const double sinceFirst = (m_isPaused ? m_pausedAt : ::Seconds()) - m_firstTrial;
				return 1 - kPassesPart -
					   kTrialPart * exp(-sinceFirst / (kSettleTrial + kTrial)); // (there may be more of them)
			}
			case Step::Passes:
				return 1 - kPassesPart * (1 - std::min(1.0, since / kPassesMeasured));
			case Step::Done:
				return 1;
			}
		}

		// The game's thread waits meanwhile (HostFrameWait). What was being measured begins anew afterwards.
		void Pause(bool isPaused)
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (isPaused == m_isPaused)
			{
				return;
			}
			m_isPaused = isPaused;
			if (isPaused)
			{
				m_pausedAt = ::Seconds();
				return;
			}
			Restart();
		}

	private:
		enum class Step
		{
			Loading,
			Driving,
			Held,
			Trial,
			Passes,
			Done
		};

		void Begin(Step step, size_t level)
		{
			m_step = step;
			m_level = int(level);
			m_isNew = true;
			m_first.reset();
			ShowEvery(step == Step::Held ? kShowEvery : 0);
			Restart();
		}

		static void ShowEvery(u32 milliseconds)
		{
			if (g_showEvery)
			{
				g_showEvery(milliseconds);
			}
		}

		// The chips have to get up to speed again, too.
		void Restart()
		{
			m_stepStart = ::Seconds();
			m_settledFrames = 0;
			m_isMeasuring = false;
		}

		double Settle() const
		{
			switch (m_step)
			{
			case Step::Driving:
				return kSettleDriving;
			case Step::Trial:
				return kSettleTrial;
			default:
				return m_levels[m_level].times ? kSettle : kSettleFirst;
			}
		}

		double AtSpot(double part) const
		{
			return kLoadingPart + (1 - kLoadingPart - kTrialPart - kPassesPart) * (m_spot + std::min(part, 1.0)) /
									  double(m_spots.size());
		}

		// Starts measuring once the times are right again; true: it was going on already.
		bool IsMeasuring(double now)
		{
			if (m_isMeasuring)
			{
				m_meter.CountFrame();
				return true;
			}
			if (++m_settledFrames >= kSettleFrames && now - m_stepStart >= Settle())
			{
				m_isMeasuring = true;
				m_meter.Start(now);
				m_updatesBefore = m_updates;
			}
			return false;
		}

		// (kept each frame: the world is held from one to the next)
		void MeasureDriving(double now)
		{
			if (IsMeasuring(now) && m_meter.Frames() >= kFewestFrames)
			{
				m_drivingLast = m_meter.Read(now);
				m_updatesLast = double(m_updates - m_updatesBefore) / m_meter.Frames();
			}
		}

		void TakeDriving()
		{
			if (m_updatesLast > 0)
			{
				m_driving.Add(m_drivingLast);
				m_updatesDriving += m_updatesLast;
				++m_drives;
				m_updatesLast = 0;
			}
		}

		void MeasureLevel(double now)
		{
			TakeDriving();
			Level& level = m_levels[m_level];
			if (m_trying != level.name)
			{
				m_trying = level.name;
				WriteResult();
			}
			if (!IsMeasuring(now) || !(m_meter.Seconds(now) >= kMostMeasured ||
										 (m_meter.Seconds(now) >= kMeasured && m_meter.Frames() >= kFewestFrames)))
			{
				return;
			}
			Cost cost = m_meter.Read(now);
			if (m_first && m_first->videoChip < cost.videoChip)
			{
				cost = *m_first;
			}
			level.sum.Add(cost);
			++level.times;
			const bool isTooSlow =
				m_spot == 0 && cost.videoChip > std::max(m_slowest, Processor(m_levels[0]) * kAsSlowAsProcessor);
			if (isTooSlow && !m_first)
			{
				m_first = cost; // (once more: something else may have held it up, and no higher level would be tried)
				level.sum = Cost();
				level.times = 0;
				Restart();
				return;
			}
			m_trying.clear();
			Log("the test: %s at spot %d: the video chip %.2f ms, a frame %.2f", level.name.c_str(), m_spot + 1,
				cost.videoChip, m_meter.Seconds(now) * 1000 / m_meter.Frames());
			if (isTooSlow)
			{
				m_levels.resize(m_level + 1);
			}
			WriteResult();
			if (m_level + 1 < int(m_levels.size()))
			{
				Begin(Step::Held, m_level + 1);
			}
			else if (m_spot + 1 < int(m_spots.size()))
			{
				++m_spot;
				Begin(Step::Driving, 0);
			}
			else
			{
				m_heldFrame = m_meter.Seconds(now) / m_meter.Frames();
				m_firstTrial = ::Seconds();
				Try(HighestThatKeepsUp());
			}
		}

		// The highest level that by what was measured keeps to 60 frames a second on a hot device, too; -1: none.
		int HighestThatKeepsUp() const
		{
			int highest = int(m_levels.size()) - 1;
			if (getenv("SASRT_TESTTRIAL"))
			{
				return highest;
			}
			while (highest >= 0 && std::max(m_levels[highest].VideoChip() * kHotVideoChip,
									   Processor(m_levels[highest]) * kHotProcessor) > kTrialFrame * kMissed)
			{
				--highest;
			}
			return highest;
		}

		// Drives on at a level with each frame on the screen, as in the game.
		void Try(int level)
		{
			if (level < 0)
			{
				MeasurePasses();
				return;
			}
			m_trying = m_levels[level].name;
			WriteResult();
			Begin(Step::Trial, level);
		}

		// When it is slower than the parts that were measured, the time that it really took counts, for the levels
		// above it in the same measure, and the one below it is tried.
		void MeasureTrial(double now)
		{
			if (!IsMeasuring(now) || m_meter.Seconds(now) < kTrial)
			{
				return;
			}
			const double frame = m_meter.Seconds(now) * 1000 / m_meter.Frames();
			Log("the test: driving at %s: a frame %.2f ms", m_levels[m_level].name.c_str(), frame);
			m_trying.clear();
			const bool hasMissed = frame > kTrialFrame * kMissed;
			if (hasMissed)
			{
				const double longer = std::max(1.0, frame / m_levels[m_level].VideoChip());
				for (size_t i = m_level; i < m_levels.size(); ++i)
				{
					m_levels[i].sum.videoChip *= longer;
				}
			}
			WriteResult();
			if (hasMissed && m_level > 0)
			{
				Try(m_level - 1);
			}
			else
			{
				MeasurePasses();
			}
		}

		// How long the busiest thread takes for a frame at a level. While the world is held it has only the drawing to
		// do (a). Driving adds to that what an update costs (b), 60 times a second, whatever the number of frames: so
		// at a frame time t it is a + 60 b t.
		double Processor(const Level& level) const
		{
			double longest = 0;
			for (size_t i = 0; i < level.sum.threads.size(); ++i)
			{
				const double drawing = level.sum.threads[i] / level.times;
				double update = 0;
				if (m_drives)
				{
					const double drawingLowest = m_levels[0].sum.threads[i] / m_levels[0].times;
					update =
						std::max(0.0, m_driving.threads[i] / m_drives - drawingLowest) / (m_updatesDriving / m_drives);
				}
				const double left = 1 - update * kUpdatesASecond / 1000;
				longest = std::max(longest, drawing / std::max(left, .1));
			}
			return longest;
		}

		// (first under another name: the game can end at any moment)
		void WriteResult() const
		{
			const std::string unfinished = m_resultPath + ".new";
			FILE* const file = fopen(unfinished.c_str(), "w");
			if (!file)
			{
				return;
			}
			for (const Level& level : m_levels)
			{
				if (level.times)
				{
					fprintf(file, "%s=%.2f,%.2f\n", level.name.c_str(), level.VideoChip(), Processor(level));
				}
			}
			if (!m_trying.empty())
			{
				fprintf(file, "trying=%s\n", m_trying.c_str());
			}
			if (fclose(file) == 0) // (not on a full disk)
			{
				rename(unfinished.c_str(), m_resultPath.c_str());
			}
		}

		void MeasurePasses()
		{
			for (const Level& level : m_levels)
			{
				Log("the test: %s: the video chip %.2f ms, the busiest thread %.2f", level.name.c_str(),
					level.VideoChip(), Processor(level));
			}
			ShowEvery(0);
			m_step = Step::Passes;
			m_stepStart = ::Seconds();
			if (g_measurePasses)
			{
				g_measurePasses(u32(std::clamp(kPassesMeasured / m_heldFrame, 4.0, 200.0)));
			}
			else
			{
				End();
			}
		}

		void End() { m_step = Step::Done; }

		std::mutex m_lock;
		const std::string m_resultPath = Given("SASRT_TEST");
		const std::vector<int> m_spots = ReadSpots();
		const double m_slowest = atof(Given("SASRT_TESTSTOP", "1e9").c_str());
		std::vector<Level> m_levels = ReadLevels();

		Step m_step = Step::Loading;
		double m_stepStart = 0;
		int m_updates = 0; // of the race
		int m_spot = 0;    // the one that is next, or where the world is held
		int m_level = 0;
		bool m_isNew = false; // the game has not taken over the level's settings yet
		bool m_isPaused = false;
		double m_pausedAt = 0;
		std::string m_trying;        // the level that is drawn
		std::optional<Cost> m_first; // of a level that is measured twice
		double m_heldFrame = 0;      // seconds, of the last level that was measured while the world was held
		double m_firstTrial = 0;

		Meter m_meter;
		int m_settledFrames = 0;
		bool m_isMeasuring = false;
		int m_updatesBefore = 0;

		Cost m_drivingLast, m_driving;
		double m_updatesLast = 0, m_updatesDriving = 0; // a frame
		int m_drives = 0;
	};

	// The game makes it, when it has its options; the app can ask how far it is before that.
	std::atomic<DeviceTest*> g_test;

	DeviceTest& TheTest()
	{
		static DeviceTest test;
		g_test = &test;
		return test;
	}

	int h_TestAfterUpdate()
	{
		return TheTest().IsOn() && TheTest().AfterUpdate();
	}

	int h_TestHolds()
	{
		return TheTest().IsOn() && TheTest().IsHeld();
	}

	int h_TestNewLevel()
	{
		return TheTest().IsOn() && TheTest().TakeNewLevel();
	}

	const Export deviceTest[] = {
		{"_h_TestAfterUpdate", (void*)&h_TestAfterUpdate},
		{"_h_TestHolds", (void*)&h_TestHolds},
		{"_h_TestNewLevel", (void*)&h_TestNewLevel},
	};
	EXPORTS(deviceTest);
} // namespace

void TestFrame()
{
	if (TheTest().IsOn())
	{
		TheTest().FrameShown();
	}
}

int TestLevel()
{
	DeviceTest* const test = g_test;
	return test ? test->LevelShown() : -1;
}

double TestProgress()
{
	DeviceTest* const test = g_test;
	return test ? test->Progress() : 0;
}

void PauseTest(bool isPaused)
{
	if (DeviceTest* const test = g_test)
	{
		test->Pause(isPaused);
	}
}
