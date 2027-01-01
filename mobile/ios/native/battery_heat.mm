#include "battery_heat.h"
#include "foundation.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <dlfcn.h>
#include <type_traits>
#include <vector>

namespace
{
	constexpr int kSensorPage = 0xFF00, kTemperatureSensor = 5; // Apple's own kind of input device
	constexpr int64_t kTemperatureEvent = 15;
	constexpr float kColdest = -30, kHottest = 90; // what lies outside this is no temperature of a battery that works
	constexpr useconds_t kPause = 3000000;
	const float kUnknown = NAN;

	std::atomic<float> g_degrees{kUnknown};

	// The functions of IOKit that this needs; all of them are there, or none is used.
	struct InputDevices
	{
		CFTypeRef (*Create)(CFAllocatorRef);
		void (*SetMatching)(CFTypeRef client, CFDictionaryRef);
		CFArrayRef (*CopyServices)(CFTypeRef client);
		CFTypeRef (*CopyProperty)(CFTypeRef service, CFStringRef);
		CFTypeRef (*CopyEvent)(CFTypeRef service, int64_t kind, int32_t options, int64_t time);
		double (*NumberIn)(CFTypeRef event, int32_t field);

		bool Find()
		{
			void* const library = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_NOW);
			const auto find = [&](auto& function, const char* name)
			{
				function = library ? reinterpret_cast<std::decay_t<decltype(function)>>(dlsym(library, name)) : nullptr;
				return function != nullptr;
			};
			return find(Create, "IOHIDEventSystemClientCreate") && find(SetMatching, "IOHIDEventSystemClientSetMatching") &&
				   find(CopyServices, "IOHIDEventSystemClientCopyServices") && find(CopyProperty, "IOHIDServiceClientCopyProperty") &&
				   find(CopyEvent, "IOHIDServiceClientCopyEvent") && find(NumberIn, "IOHIDEventGetFloatValue");
		}
	};

	// Those of the battery: a device can have more than one.
	NSArray* FindSensors(const InputDevices& devices, id client)
	{
		NSDictionary* const kind = @{@"PrimaryUsagePage" : @(kSensorPage), @"PrimaryUsage" : @(kTemperatureSensor)};
		devices.SetMatching((__bridge CFTypeRef)client, (__bridge CFDictionaryRef)kind);
		NSArray* const all = CFBridgingRelease(devices.CopyServices((__bridge CFTypeRef)client));
		NSMutableArray* const found = [NSMutableArray new];
		for (id const sensor in all)
		{
			id const name = CFBridgingRelease(devices.CopyProperty((__bridge CFTypeRef)sensor, CFSTR("Product")));
			if ([name isKindOfClass:NSString.class] && [name rangeOfString:@"battery" options:NSCaseInsensitiveSearch].length)
			{
				[found addObject:sensor];
			}
		}
		return found;
	}

	// The middle one of what they say.
	float Read(const InputDevices& devices, NSArray* sensors)
	{
		std::vector<float> read;
		for (id const sensor in sensors)
		{
			id const event = CFBridgingRelease(devices.CopyEvent((__bridge CFTypeRef)sensor, kTemperatureEvent, 0, 0));
			const float degrees = event ? float(devices.NumberIn((__bridge CFTypeRef)event, kTemperatureEvent << 16)) : kUnknown;
			if (degrees > kColdest && degrees < kHottest)
			{
				read.push_back(degrees);
			}
		}
		std::sort(read.begin(), read.end());
		return read.empty() ? kUnknown : read[read.size() / 2];
	}

	void KeepReading()
	{
		InputDevices devices;
		id const client = devices.Find() ? CFBridgingRelease(devices.Create(nullptr)) : nil;
		NSArray* const sensors = client ? FindSensors(devices, client) : @[];
		Log("the battery has %d sensors for its temperature", int(sensors.count));
		while (sensors.count)
		{
			@autoreleasepool
			{
				g_degrees = Read(devices, sensors);
			}
			usleep(kPause);
		}
	}
} // namespace

std::optional<float> BatteryDegrees()
{
	static dispatch_once_t s_once;
	dispatch_once(&s_once, ^{ dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{ KeepReading(); }); });
	const float degrees = g_degrees;
	return std::isnan(degrees) ? std::nullopt : std::optional(degrees);
}
