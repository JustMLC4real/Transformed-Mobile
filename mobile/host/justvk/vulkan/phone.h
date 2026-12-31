// For testing: makes the chip pass for that of another phone, so that the same ways are taken as there. The picture is
// real, but comes from this chip's own driver. dev/android/phones.py makes such a phone of a player's log or of a report, and
// says what is in the file.
//
//   SASRT_PHONE=<file>
#pragma once
#include "driver.h"
#include <set>

namespace justvk
{
	bool IsPhoneImitated();

	// Puts its name, driver and limits in g_chip.
	void ImitatePhone();

	// Takes out what it doesn't have.
	void KeepPhones(std::set<std::string>& extensions);
	void KeepPhones(VkPhysicalDeviceFeatures& features);
	bool HasPhone(const char* feature);

	// What it can do with pictures of a format; the given when the file doesn't tell.
	VkFormatFeatureFlags PhonesFormat(VkFormat format, VkFormatFeatureFlags given);
} // namespace justvk
