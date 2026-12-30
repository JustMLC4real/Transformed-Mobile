#include "phone.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>

namespace justvk
{
	namespace
	{
		// Of the limits, those that anything here goes by.
		const std::map<std::string, u32 VkPhysicalDeviceLimits::*> kLimits = {
			{"maxImageDimension2D", &VkPhysicalDeviceLimits::maxImageDimension2D},
			{"maxImageDimension3D", &VkPhysicalDeviceLimits::maxImageDimension3D}};

		const std::map<std::string, VkBool32 VkPhysicalDeviceFeatures::*> kFeatures = {
			{"dualSrcBlend", &VkPhysicalDeviceFeatures::dualSrcBlend},
			{"independentBlend", &VkPhysicalDeviceFeatures::independentBlend},
			{"occlusionQueryPrecise", &VkPhysicalDeviceFeatures::occlusionQueryPrecise},
			{"samplerAnisotropy", &VkPhysicalDeviceFeatures::samplerAnisotropy},
			{"textureCompressionBC", &VkPhysicalDeviceFeatures::textureCompressionBC},
			{"textureCompressionASTC_LDR", &VkPhysicalDeviceFeatures::textureCompressionASTC_LDR},
			{"fillModeNonSolid", &VkPhysicalDeviceFeatures::fillModeNonSolid}};

		struct Phone
		{
			std::map<std::string, std::string> values;
			std::map<std::string, u32> limits;
			std::set<std::string> extensions, lacking;
			std::map<u32, VkFormatFeatureFlags> formats;

			explicit Phone(const char* path)
			{
				std::ifstream file(path ? path : "");
				for (std::string line; std::getline(file, line);)
				{
					const size_t space = line.find(' ');
					const std::string what = line.substr(0, space);
					const std::string value = space == std::string::npos ? "" : line.substr(space + 1);
					u32 format, linear, optimal;
					char name[64];
					u32 number;
					if (what == "has")
					{
						extensions.insert(value);
					}
					else if (what == "lacks")
					{
						lacking.insert(value);
					}
					else if (what == "format" && sscanf(value.c_str(), "%u %x %x", &format, &linear, &optimal) == 3)
					{
						formats[format] = optimal;
					}
					else if (what == "limit" && sscanf(value.c_str(), "%63s %u", name, &number) == 2)
					{
						limits[name] = number;
					}
					else
					{
						values[what] = value;
					}
				}
			}

			u32 Number(const char* name) const { return u32(strtoul(values.at(name).c_str(), nullptr, 0)); }
		};

		const Phone& ThePhone()
		{
			static const Phone s_phone(getenv("SASRT_PHONE"));
			return s_phone;
		}
	} // namespace

	bool IsPhoneImitated()
	{
		return ThePhone().values.count("name");
	}

	void ImitatePhone()
	{
		if (!IsPhoneImitated())
		{
			if (const char* const path = getenv("SASRT_PHONE"))
			{
				Log("NOT AVAILABLE: no phone in %s", path);
			}
			return;
		}
		const Phone& phone = ThePhone();
		VkPhysicalDeviceProperties& chip = g_chip.properties;
		snprintf(chip.deviceName, sizeof(chip.deviceName), "%s", phone.values.at("name").c_str());
		chip.vendorID = phone.Number("vendor");
		chip.driverVersion = phone.Number("version");
		g_chip.driver = VkDriverId(phone.Number("driver"));
		if (phone.values.count("api"))
		{
			chip.apiVersion = phone.Number("api");
		}
		for (const auto& [name, limit] : kLimits)
		{
			if (phone.limits.count(name))
			{
				chip.limits.*limit = std::min(chip.limits.*limit, phone.limits.at(name));
			}
		}
		Log("Imitating a phone: %s", chip.deviceName);
	}

	void KeepPhones(std::set<std::string>& extensions)
	{
		for (auto it = extensions.begin(); IsPhoneImitated() && it != extensions.end();)
		{
			it = ThePhone().extensions.count(*it) ? std::next(it) : extensions.erase(it);
		}
	}

	void KeepPhones(VkPhysicalDeviceFeatures& features)
	{
		for (const auto& [name, feature] : kFeatures)
		{
			features.*feature = features.*feature && HasPhone(name.c_str());
		}
	}

	bool HasPhone(const char* feature)
	{
		return !ThePhone().lacking.count(feature);
	}

	VkFormatFeatureFlags PhonesFormat(VkFormat format, VkFormatFeatureFlags given)
	{
		const auto& formats = ThePhone().formats;
		if (formats.empty())
		{
			return given;
		}
		const auto found = formats.find(u32(format));
		return found == formats.end() ? 0 : given & found->second;
	}
} // namespace justvk
