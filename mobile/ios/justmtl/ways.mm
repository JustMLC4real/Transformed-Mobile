#include "ways.h"
#include <cstdlib>

namespace justmtl
{
	Ways g_ways;

	static bool IsSet(const char* name, char value)
	{
		const char* const given = getenv(name);
		return given && *given == value;
	}

	void ChooseWays()
	{
		g_ways.notDirect = IsSet("SASRT_DIRECT", '0');
		g_ways.fastMath = !IsSet("SASRT_FASTMATH", '0');
		g_ways.usesHalves = IsSet("SASRT_HALVES", '1');
		g_ways.keepsDepth = IsSet("SASRT_KEEPDEPTH", '1');
		g_ways.keepsHoles = IsSet("SASRT_WHOLE", '0');
		g_ways.cutsAtDepth = IsSet("SASRT_LONGSTEPS", '0');
		g_ways.drawsAtOnce = IsSet("SASRT_DRAWSATONCE", '1');
		g_ways.stencilMarks = IsSet("SASRT_NOMARKS", '1');
	}

	std::string CacheFolder()
	{
		const char* const folder = getenv("XDG_CACHE_HOME"); // (host/d3d9/d3d9.cpp sets it)
		return folder ? folder : ".";
	}
} // namespace justmtl
