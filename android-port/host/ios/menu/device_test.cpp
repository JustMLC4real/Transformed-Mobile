#include "device_test.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace menu
{
	namespace
	{
		// How much longer a device that has become hot takes for a frame than one that runs the test cool.
		constexpr double kHotVideoChip = 1.4, kHotProcessor = 1.2;
		// How much longer a frame takes in the heaviest part of a track than in what the test drives. At 60 a second
		// that is a short dip; faster than that it is what one sees all the time, so there it counts.
		constexpr double kHeaviestPart = 1.6;
		constexpr int kUsualRate = 60;
		// What the busiest thread needs with each value of the cars' setting, against None.
		constexpr double kModels[] = {1, 1.2, 1.4, 1.4};
		// The part of the video chip's work that does not go with the number of pixels, also on a slow chip.
		constexpr double kFixed = .28, kFixedWhenSlow = .03, kSlow = 100, kSlowAtVeryLow = 30;
		// What a frame may take when 60 a second are wanted: a little more than a 60th of a second, for the rounding.
		constexpr double kFullRate = 1000 / 59.;
		constexpr double kTooSlow =
			1.25; // how far over that a level has to be before the test leaves out those above it
		constexpr double kNoticed = 1.1; // a difference that a player notices
		constexpr int kVeryLow = 0, kHigh = 3;
		constexpr int kLeastResolution = 50; // that a level above the lowest gets by itself

		int PlaceOf(const Setting& setting, int value)
		{
			const auto found = std::find(setting.values.begin(), setting.values.end(), value);
			return found == setting.values.end() ? 0 : int(found - setting.values.begin());
		}

		// Of what the video chip needs at the High level.
		double ShareOf(const std::vector<Setting>& settings, double fixed, const std::vector<int>& values)
		{
			const double scale = values[kResolution] / 100.;
			double whole = 1;
			for (size_t i = 0; i < settings.size(); ++i)
			{
				if (!settings[i].costs.empty())
				{
					whole += settings[i].costs[size_t(PlaceOf(settings[i], values[i]))];
				}
			}
			return fixed + (whole - fixed) * scale * scale;
		}
	} // namespace

	std::optional<DeviceTest> DeviceTest::Read(const std::string& path)
	{
		DeviceTest test;
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);)
		{
			const size_t equals = line.find('=');
			const std::string name = line.substr(0, equals),
							  value = equals == std::string::npos ? "" : line.substr(equals + 1);
			const int level = Options::LevelOfKey(name);
			if (level >= 0)
			{
				sscanf(value.c_str(), "%lf,%lf", &test.m_videoChip[level], &test.m_processor[level]);
			}
			else if (name == "trying" && Options::LevelOfKey(value) >= 0)
			{
				test.m_failed = Options::LevelOfKey(value);
			}
			else if (name == "steady" && value.find(',') != std::string::npos)
			{
				test.m_steady[atoi(value.c_str())] = Options::LevelOfKey(value.substr(value.find(',') + 1));
			}
		}
		return test.Nearest(0) < 0 ? std::nullopt : std::optional(test);
	}

	int DeviceTest::SteadyRate(int level) const
	{
		int most = 0;
		for (const auto& [rate, highest] : m_steady)
		{
			most = highest >= level ? rate : most; // (they go up)
		}
		return most;
	}

	double DeviceTest::SlowestInTest()
	{
		return kFullRate / kHotVideoChip * kTooSlow;
	}

	// The measured level that tells most about this one: itself, or else the nearest; -1: none was.
	int DeviceTest::Nearest(int level) const
	{
		int nearest = -1;
		for (int i = 0; i < kLevels; ++i)
		{
			if (IsMeasured(i) && (nearest < 0 || std::abs(i - level) < std::abs(nearest - level)))
			{
				nearest = i;
			}
		}
		return nearest;
	}

	// What was not measured is worked out from the nearest level that was, by what the settings that are different
	// cost.
	double DeviceTest::VideoChip(const std::vector<Setting>& settings, int level, const std::vector<int>& values) const
	{
		const int measured = Nearest(level);
		const double its = m_videoChip[measured];
		const double fixed = its > (measured == kVeryLow ? kSlowAtVeryLow : kSlow) ? kFixedWhenSlow : kFixed;
		return its * ShareOf(settings, fixed, values) / ShareOf(settings, fixed, Options::ValuesInTest(measured));
	}

	// How long the busiest thread needs for a frame: more with the cars of the level itself.
	double DeviceTest::Processor(const std::vector<Setting>& settings, int level, const std::vector<int>& values) const
	{
		const int measured = Nearest(level);
		const auto models = [&](const std::vector<int>& its)
		{
			return kModels[PlaceOf(settings[kCars], its[kCars])];
		};
		return m_processor[measured] * models(values) / models(Options::ValuesInTest(measured));
	}

	int DeviceTest::Rate(
		const std::vector<Setting>& settings, int level, bool isHot, const std::vector<int>& values) const
	{
		const double videoChip = VideoChip(settings, level, values) * (isHot ? kHotVideoChip : 1);
		const double processor = Processor(settings, level, values) * (isHot ? kHotProcessor : 1);
		double rate = 1000 / std::max(videoChip, processor);
		if (rate > kUsualRate)
		{
			rate = std::max(double(kUsualRate), rate / kHeaviestPart);
		}
		return int(std::lround(std::min(double(values[kFrameRate]), rate)));
	}

	int DeviceTest::RateOf(const Options& options, int level, bool isHot) const
	{
		return Rate(options.Settings(), level, isHot, options.ValuesOf(level));
	}

	// The best level that keeps to its frames a second on a hot device too; when none does, the best one, up to High,
	// that is about as fast as the lowest.
	int DeviceTest::BestLevel(const Options& options) const
	{
		std::vector<int> values = options.ValuesOf(kVeryLow);
		values[kFrameRate] = std::max(values[kFrameRate], kUsualRate); // (what it can do, not a limit of 30)
		const int lowest = Rate(options.Settings(), kVeryLow, true, values);
		for (int level = kLevels - 1; level > kVeryLow; --level)
		{
			const int rate = CanHave(level) ? RateOf(options, level, true) : 0;
			const bool isFull = rate >= std::min(options.ValuesOf(level)[kFrameRate], 59);
			if (isFull || (level <= kHigh && rate && rate >= std::min(double(lowest - 1), lowest / kNoticed)))
			{
				return level;
			}
		}
		return kVeryLow;
	}

	int DeviceTest::BestResolution(const Options& options, int level) const
	{
		const std::vector<Setting> settings = options.Settings();
		const std::vector<int>& resolutions = settings[kResolution].values;
		const std::vector<int> usual = Options::UsualValues(level);
		const auto rate = [&](int resolution)
		{
			std::vector<int> values = usual;
			values[kResolution] = resolution;
			return Rate(settings, level, true, values);
		};
		const int least = level == kVeryLow ? resolutions.front() : kLeastResolution;
		const int wanted = std::min(usual[kFrameRate], rate(least)) - 1;
		int best = least;
		for (const int resolution : resolutions)
		{
			if (resolution > least && resolution <= usual[kResolution] && rate(resolution) >= wanted)
			{
				best = resolution;
			}
		}
		return best;
	}

	bool DeviceTest::IsProcessorBound(const Options& options) const
	{
		const std::vector<int> values = options.ValuesOf(kHigh);
		const double videoChip = VideoChip(options.Settings(), kHigh, values) * kHotVideoChip;
		const double processor = Processor(options.Settings(), kHigh, values) * kHotProcessor;
		const bool isLowerFaster = RateOf(options, kVeryLow, true) > RateOf(options, kHigh, true) * kNoticed;
		return processor > kFullRate && processor >= videoChip && !isLowerFaster;
	}
} // namespace menu
