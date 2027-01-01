// How warm the battery is, in degrees Celsius, as the Android app shows it. iOS itself only tells apps how hot the device is in four
// steps, but the sensor beside the battery can be read through IOKit, which is not meant for apps: that is why everything here may be
// missing, on another device or in another version of iOS. (The App Store turns down apps that do this.)
#pragma once
#include <optional>

// As it was last read, some seconds ago at most; it is read on a thread of its own, from the first time on that it is asked. Nothing:
// not read yet, or this device doesn't tell.
std::optional<float> BatteryDegrees();
