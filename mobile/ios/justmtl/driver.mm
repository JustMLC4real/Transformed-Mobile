#include "driver.h"
#include "version.h"
#include <cstdarg>
#include <cstdio>

namespace justmtl
{
	Chip g_chip;
	const char* const kRendererName = "JustMTL";

	ChipFacts FactsOfChip()
	{
		static const std::string s_name = g_chip.device.name.UTF8String;
		const u32 kApple = 0x106B;
		return {s_name.c_str(), kApple, 0, 16384, 2048, 511};
	}

	bool OpenDriver(void*)
	{
		if (g_chip.device)
		{
			return true;
		}
		g_chip.device = MTLCreateSystemDefaultDevice();
		if (!g_chip.device)
		{
			Log("Missing: a graphics chip with Metal");
			return false;
		}
		// (the app reads this line: RunLogs.java)
		Log("Found device: %s", g_chip.device.name.UTF8String);
		Log("%s", kVersion);
		if (@available(iOS 16.4, macOS 11, *))
		{
			g_chip.hasPackedPc = g_chip.device.supportsBCTextureCompression;
		}
#if TARGET_OS_OSX
		g_chip.hasBorders = true;
#else
		g_chip.hasBorders = [g_chip.device supportsFamily:MTLGPUFamilyApple7];
#endif
		return true;
	}

	bool OpenDevice()
	{
		if (!g_chip.queue)
		{
			g_chip.queue = [g_chip.device newCommandQueue];
		}
		return g_chip.queue;
	}

	void Log(const char* format, ...)
	{
		char text[2048];
		va_list arguments;
		va_start(arguments, format);
		vsnprintf(text, sizeof(text), format, arguments);
		va_end(arguments);
		fprintf(stderr, "JustMTL: %s\n", text);
	}
} // namespace justmtl
