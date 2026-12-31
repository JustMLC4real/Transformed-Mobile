// The start screen's test (LauncherActivity): how long each picture level takes this device for a frame of a race.
//
// Every level draws the very same frames. The race drives by itself at the lowest level, which needs the least memory;
// at some heavy places the world is held still (guest/src/test/DeviceTest.cpp) and is drawn at each level in turn, from
// the lowest up, until one is too slow. The places are the same on every device, and so is most of the race. What the
// game's own work costs, which stands still then, is measured while driving. Then the race goes on at the highest level
// that should keep to 60 frames a second, first without a limit: a race takes longer than a world that stands still,
// and what it leaves over tells how it will be on a hot device. A trial follows with that limit, each frame on the
// screen; if it doesn't keep to it, one level lower, and so on. On a screen that can do more, such a trial follows for
// each faster rate that a level may keep to.
//
//   SASRT_TEST=<file>        where the result goes: a line for each level, <name>=<video chip>,<processor>, both in
//                            milliseconds a frame. trying=<name>: the game ended while that level was drawn.
//                            wrong=<name>: the picture of that level isn't right. right=1, when only looking: all were.
//                            steady=<rate>,<name>: the highest level that kept to so many frames a second.
//   SASRT_TESTRATES=<n>,...  the rates above 60 to try, the lowest first
//   SASRT_TESTLEVELS=<name>:<VAR>=<value>,<VAR>=<value>;<name>:...    the levels, the lowest first
//   SASRT_TESTSTOP=<ms>      no level is tried above one that takes the video chip longer
//   SASRT_TESTSPOTS=<n>,...  other places: updates (60 a second) since the race began
//   SASRT_TESTPICTURES=only  measures nothing: only looks at the pictures. Or "no": doesn't look at them
//   SASRT_TESTTRIAL=1        for testing: the trials begin at the highest level, whatever was measured
//
// Each picture that is held is looked at, too (picture_check.h): drawn a few times it has to be the same each time. The
// race is the same on every device for its first seconds only; at two places in those the picture also has to be
// roughly as it is on a device that draws it well (test_pictures.inl). The test ends at the first one that isn't right.
//
// At the end the time of each step of drawing goes to the log, for the highest level tried; then the game ends.
#include "device_test.h"
#include "d3d9/scene_scale.h"
#include "frame_cost.h"
#include "picture_check.h"
#include "play_watch.h"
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

	// Where the race is held.
	struct Spot
	{
		int update;
		const char* picture; // how it looks there, roughly; or nullptr: there the levels are measured
	};

	const Spot kPictures[] = {
#include "test_pictures.inl"
	};
	const size_t kFramesLookedAt = 10;
	const double kMostLooking = 15;                                                // seconds
	const double kMostFlicker = .003, kMostDifferent = .3, kMostOfOneColour = .85; // parts of the picture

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
	const double kSettleTrial = 2, kTrial = 6, kFreely = 4;
	const int kUsualRate = 60;  // the limit during the first one
	const double kMissed = 1.1; // so much longer than the limit in its slowest second, a level doesn't keep to it
	const double kHotVideoChip = 1.4, kHotProcessor = 1.2; // as FrameRates.java, and the next one
	const double kHeaviestPart = 1.6;                      // of all tracks, against what is driven here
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

	std::vector<int> ReadRates()
	{
		std::vector<int> rates;
		for (const std::string& text : Split(Given("SASRT_TESTRATES"), ','))
		{
			rates.push_back(atoi(text.c_str()));
		}
		return rates;
	}

	std::vector<Spot> ReadSpots()
	{
		std::vector<Spot> spots;
		if (!getenv("SASRT_TESTSPOTS") && Given("SASRT_TESTPICTURES") != "no")
		{
			spots.assign(std::begin(kPictures), std::end(kPictures));
		}
		for (const std::string& text : Split(Given("SASRT_TESTSPOTS", kUsualSpots), ','))
		{
			spots.push_back({atoi(text.c_str()), nullptr});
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
			if (m_updates++ == 0 && m_step != Step::Over)
			{
				Begin(Step::Driving, 0);
			}
			if (m_step != Step::Driving || m_updates < m_spots[m_spot].update)
			{
				return false;
			}
			Begin(Step::Held, 0);
			return true;
		}

		bool IsHeld()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			return m_step != Step::Driving && m_step != Step::Freely && m_step != Step::Trial && m_step != Step::Over;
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
			setenv("SART_FRAMECAP",
				m_step == Step::Trial || m_step == Step::Driving ? std::to_string(m_rate).c_str() : "0", 1);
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
			case Step::Looking: // (goes on when the pictures come)
				if (now - m_stepStart > kMostLooking)
				{
					Log("the test: no pictures came");
					GoOn();
				}
				break;
			case Step::Freely:
				MeasureFreely(now);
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
				m_step = Step::Over;
				hold.unlock();
				usleep(useconds_t(kLastPicture * 1e6)); // (the last lines are on their way to the log, too)
				TestEnds();
				break;
			case Step::Over:
				break;
			}
		}

		bool WantsPicture()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			return m_step == Step::Looking && !m_isPaused;
		}

		void TakePicture(const SmallPicture& picture, float shape)
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (m_step != Step::Looking)
			{
				return; // (one that was still on its way)
			}
			m_seen.push_back(picture);
			if (m_seen.size() == kFramesLookedAt)
			{
				Judge(shape);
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
				const int from = m_spot ? m_spots[m_spot - 1].update : 0;
				return AtSpot(kDrivingPart * (m_updates - from) / (m_spots[m_spot].update - from));
			}
			case Step::Held:
			{
				const double part = std::min(1.0, since / (Settle() + kMeasured));
				return AtSpot(kDrivingPart + (1 - kDrivingPart) * (m_level + part) / double(m_levels.size()));
			}
			case Step::Looking:
				return AtSpot(kDrivingPart + (1 - kDrivingPart) * (m_level + 1) / double(m_levels.size()));
			case Step::Freely:
			case Step::Trial:
			{
				const double sinceFirst = (m_isPaused ? m_pausedAt : ::Seconds()) - m_firstTrial;
				return 1 - kPassesPart -
					   kTrialPart * exp(-sinceFirst / (kSettleTrial + kTrial)); // (there may be more of them)
			}
			case Step::Passes:
				return 1 - kPassesPart * (1 - std::min(1.0, since / kPassesMeasured));
			case Step::Done:
			case Step::Over:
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

		void Abandon()
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_step = Step::Over;
			ShowEvery(0);
		}

	private:
		enum class Step
		{
			Loading,
			Driving,
			Held,
			Looking, // still held
			Freely,
			Trial,
			Passes,
			Done,
			Over // the game is ending
		};

		void Begin(Step step, size_t level)
		{
			m_step = step;
			m_level = int(level);
			m_isNew = true;
			m_first.reset();
			ShowEvery(step == Step::Held || step == Step::Freely ? kShowEvery : 0);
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
			case Step::Freely:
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
			if (IsOnlyLooking())
			{
				if (IsMeasuring(now)) // (the times are right again, so everything is there)
				{
					Look();
				}
				return;
			}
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
				m_isFirstMeasured && cost.videoChip > std::max(m_slowest, Processor(m_levels[0]) * kAsSlowAsProcessor);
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
			m_heldFrame = m_meter.Seconds(now) / m_meter.Frames();
			if (m_looks == "no")
			{
				GoOn();
			}
			else
			{
				Look();
			}
		}

		bool IsOnlyLooking() const { return m_looks == "only" || m_spots[m_spot].picture; }

		int LevelsHere() const
		{
			const int kLookedAt = 2; // (from the second on there are shadows)
			const int levels = int(m_levels.size());
			return IsOnlyLooking() ? std::min(levels, kLookedAt) : levels;
		}

		// Nothing moves in the frames from now on, and they are all of the same level.
		void Look()
		{
			m_seen.clear();
			m_step = Step::Looking;
			m_stepStart = ::Seconds();
		}

		void Judge(float shape)
		{
			const Spot& spot = m_spots[m_spot];
			const RoughPicture rough = Roughly(m_seen.back(), shape);
			const double flicker = ShareThatFlickers(m_seen), oneColour = ShareOfOneColour(m_seen.back());
			const double different = spot.picture ? ShareThatDiffers(rough, spot.picture) : 0;
			Log("the test: the picture of %s at update %d: %.1f%% flickers, %.0f%% of one colour, %.0f%% different",
				m_levels[m_level].name.c_str(), spot.update, flicker * 100, oneColour * 100, different * 100);
			Log("the test: roughly %s", rough.Text().c_str());
			if (flicker > kMostFlicker || oneColour > kMostOfOneColour || different > kMostDifferent)
			{
				EndWith("wrong=" + m_levels[m_level].name);
				return;
			}
			m_hasSeenOne = true;
			GoOn();
		}

		void EndWith(const std::string& picture)
		{
			m_picture = picture;
			WriteResult();
			End();
		}

		// To the next level or place.
		void GoOn()
		{
			if (m_level + 1 < LevelsHere())
			{
				Begin(Step::Held, m_level + 1);
			}
			else if (m_spot + 1 < int(m_spots.size()))
			{
				m_isFirstMeasured = m_isFirstMeasured && IsOnlyLooking();
				++m_spot;
				Begin(Step::Driving, 0);
			}
			else if (m_looks == "only")
			{
				EndWith(m_hasSeenOne ? "right=1" : "");
			}
			else
			{
				m_firstTrial = ::Seconds();
				DriveFreely(HighestThatKeepsUp());
			}
		}

		double FrameLimit() const { return 1000.0 / m_rate; }

		// The highest level that by what was measured keeps to the rate that is tried, on a hot device, too; -1: none.
		int HighestThatKeepsUp() const
		{
			int highest = int(m_levels.size()) - 1;
			if (getenv("SASRT_TESTTRIAL"))
			{
				return highest;
			}
			// Who asks for more than the usual rate, does so for an even one: there the heaviest part counts, too.
			const double most = m_rate > kUsualRate ? FrameLimit() / kHeaviestPart : FrameLimit() * kMissed;
			while (highest >= 0 && std::max(m_levels[highest].VideoChip() * kHotVideoChip,
									   Processor(m_levels[highest]) * kHotProcessor) > most)
			{
				--highest;
			}
			return highest;
		}

		// Drives on at a level without a limit.
		void DriveFreely(int level)
		{
			if (level < 0)
			{
				MeasurePasses();
				return;
			}
			m_trying = m_levels[level].name;
			WriteResult();
			Begin(Step::Freely, level);
		}

		// The slowest second counts, for all levels in the same measure. By that a lower one may be the highest that
		// keeps up: then the same with that one.
		void MeasureFreely(double now)
		{
			if (!HasSlowestSecond(now, kFreely))
			{
				return;
			}
			Log("the test: driving at %s without a limit: a frame %.2f ms in the slowest second",
				m_levels[m_level].name.c_str(), m_slowestSecond);
			CountAs(m_slowestSecond, 0);
			m_trying.clear();
			WriteResult();
			const int highest = HighestThatKeepsUp();
			if (highest >= 0 && highest < m_level)
			{
				DriveFreely(highest);
			}
			else
			{
				Try(std::min(highest, m_level));
			}
		}

		// Of this level and the others from the given one on: a frame of this one took so long.
		void CountAs(double frame, size_t from)
		{
			const double longer = std::max(1.0, frame / m_levels[m_level].VideoChip());
			for (size_t i = from; i < m_levels.size(); ++i)
			{
				m_levels[i].sum.videoChip *= longer;
			}
		}

		// Whether it drove for so many seconds: then m_slowestSecond has the time of a frame in the slowest of them.
		bool HasSlowestSecond(double now, double seconds)
		{
			if (!IsMeasuring(now))
			{
				m_slowestSecond = 0;
				return false;
			}
			if (m_meter.Seconds(now) < 1)
			{
				return false;
			}
			m_slowestSecond = std::max(m_slowestSecond, m_meter.Seconds(now) * 1000 / m_meter.Frames());
			if (now - m_stepStart >= kSettleTrial + seconds)
			{
				return true;
			}
			m_meter.Start(now);
			return false;
		}

		// Drives on at a level with each frame on the screen, as in the game.
		void Try(int level)
		{
			if (level < 0)
			{
				TryFaster();
				return;
			}
			m_trying = m_levels[level].name;
			WriteResult();
			Begin(Step::Trial, level);
		}

		// The same at the next rate that the screen can do, when there is a level for it.
		void TryFaster()
		{
			for (; m_nextRate < m_rates.size(); ++m_nextRate)
			{
				m_rate = m_rates[m_nextRate];
				const int level = HighestThatKeepsUp();
				if (level >= 0)
				{
					++m_nextRate;
					Try(level);
					return;
				}
			}
			MeasurePasses();
		}

		// When the slowest second is slower than the parts that were measured, the time that it really took counts, for
		// the levels above it in the same measure, and the one below it is tried. At a faster rate only whether it
		// keeps to that is of interest: what it takes without one is known.
		void MeasureTrial(double now)
		{
			if (!HasSlowestSecond(now, kTrial))
			{
				return;
			}
			const std::string& name = m_levels[m_level].name;
			Log("the test: driving at %s, %d a second: a frame %.2f ms in the slowest second", name.c_str(), m_rate,
				m_slowestSecond);
			m_trying.clear();
			const bool hasMissed = m_slowestSecond > FrameLimit() * kMissed;
			if (hasMissed && m_rate == kUsualRate)
			{
				CountAs(m_slowestSecond, m_level);
			}
			if (!hasMissed)
			{
				m_steady += "steady=" + std::to_string(m_rate) + "," + name + "\n";
			}
			WriteResult();
			if (hasMissed && m_level > 0)
			{
				Try(m_level - 1);
			}
			else
			{
				TryFaster();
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
			fputs(m_steady.c_str(), file);
			if (!m_trying.empty())
			{
				fprintf(file, "trying=%s\n", m_trying.c_str());
			}
			if (!m_picture.empty())
			{
				fprintf(file, "%s\n", m_picture.c_str());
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
		const std::vector<Spot> m_spots = ReadSpots();
		const double m_slowest = atof(Given("SASRT_TESTSTOP", "1e9").c_str());
		std::vector<Level> m_levels = ReadLevels();

		Step m_step = Step::Loading;
		double m_stepStart = 0;
		int m_updates = 0; // of the race
		int m_spot = 0;    // the one that is next, or where the world is held
		int m_level = 0;
		bool m_isFirstMeasured = true; // no levels were measured at an earlier spot
		bool m_isNew = false;          // the game has not taken over the level's settings yet
		bool m_isPaused = false;
		double m_pausedAt = 0;
		std::string m_trying; // the level that is drawn
		const std::string m_looks = Given("SASRT_TESTPICTURES");
		std::vector<SmallPicture> m_seen; // of what is held now
		bool m_hasSeenOne = false;        // and it was right
		std::string m_picture;            // for the result
		std::optional<Cost> m_first;      // of a level that is measured twice
		double m_heldFrame = 0;           // seconds, of the last level that was measured while the world was held
		double m_firstTrial = 0;
		const std::vector<int> m_rates = ReadRates(); // faster than the usual one
		size_t m_nextRate = 0;
		int m_rate = kUsualRate;    // the limit while it drives
		double m_slowestSecond = 0; // of a trial: milliseconds for a frame of it
		std::string m_steady;       // for the result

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
		static std::mutex s_lock;
		if (!g_test)
		{
			std::lock_guard<std::mutex> hold(s_lock);
			if (!g_test)
			{
				g_test = new DeviceTest;
			}
		}
		return *g_test;
	}

	// (after each update of every race)
	int h_TestAfterUpdate()
	{
		WatchRaceUpdate();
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
		{"h_TestAfterUpdate", (void*)&h_TestAfterUpdate},
		{"h_TestHolds", (void*)&h_TestHolds},
		{"h_TestNewLevel", (void*)&h_TestNewLevel},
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

bool IsDeviceTest()
{
	return TheTest().IsOn();
}

bool TestWantsPicture()
{
	return TheTest().IsOn() && TheTest().WantsPicture();
}

void TestPicture(const SmallPicture& picture, float shape)
{
	TheTest().TakePicture(picture, shape);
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

void AbandonTest()
{
	if (DeviceTest* const test = g_test)
	{
		test->Abandon();
	}
}

void ForgetTest()
{
	delete g_test.exchange(nullptr);
}
