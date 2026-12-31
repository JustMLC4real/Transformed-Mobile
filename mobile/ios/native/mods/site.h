// Reading from GameBanana, on a thread that can wait for it. Nothing about the player or the device is sent. What goes wrong comes as
// a std::runtime_error.
#pragma once
#include "foundation.h"
#include <functional>
#include <string>

namespace mods
{
	NSData* ReadSite(const std::string& address, size_t most); // fails when there is more

	// Puts it in a file and gives its MD5, in hexadecimal; nothing when it was stopped. goOn: is told how many bytes there are, and
	// says whether to go on.
	std::string FetchFile(const std::string& address, const std::string& to, const std::function<bool(int64_t bytes)>& goOn);
} // namespace mods
