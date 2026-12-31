// What the device's test measured (app/device_test.cpp): how long a frame takes at each level that it came to; and
// worked out of that how many frames a second each level gives, and which one suits the device. The Android app has the
// same in DeviceTest.java and FrameRates.java.
#pragma once
#include "options.h"
#include <map>
#include <optional>

namespace menu
{
	class DeviceTest
	{
	public:
		// Reads what the game wrote; nothing when there is no result (yet).
		static std::optional<DeviceTest> Read(const std::string& path);

		// Frames a second in the heaviest races, at a level as it is set.
		int RateOf(const Options& options, int level, bool isHot) const;
		int BestLevel(const Options& options) const;
		// The sharpest resolution for a level as it comes, up to its own, that keeps to its frames a second on a hot
		// device; where none does, the sharpest that is about as fast as the lowest.
		int BestResolution(const Options& options, int level) const;
		// Whether the processor holds the device back at every level, so that a lower one would not be faster.
		bool IsProcessorBound(const Options& options) const;

		// The most frames a second that this level or a higher one kept to while driving; 0: none, or that was not tried.
		int SteadyRate(int level) const;

		// The level at which the game ended, or -1.
		int Failed() const { return m_failed < kLevels ? m_failed : -1; }

		// Not when the game ended at it, or at a lower one.
		bool CanHave(int level) const { return level < m_failed; }

		// The test tries no level above one with which the video chip takes so many milliseconds.
		static double SlowestInTest();

	private:
		bool IsMeasured(int level) const { return m_videoChip[level] > 0 && m_processor[level] > 0; }

		int Nearest(int level) const;
		double VideoChip(const std::vector<Setting>& settings, int level, const std::vector<int>& values) const;
		double Processor(const std::vector<Setting>& settings, int level, const std::vector<int>& values) const;
		int Rate(const std::vector<Setting>& settings, int level, bool isHot, const std::vector<int>& values) const;

		// Milliseconds; 0: this level was not measured.
		double m_videoChip[kLevels] = {}, m_processor[kLevels] = {};
		std::map<int, int> m_steady; // for each number of frames a second the highest level that kept to it
		int m_failed = kLevels; // the game ended while this level was drawn, so it is too much for the device
	};
} // namespace menu
