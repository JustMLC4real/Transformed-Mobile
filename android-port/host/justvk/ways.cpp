#include "ways.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace justvk
{
	Ways g_ways;

	namespace
	{
		std::atomic<BlendsTwo> s_blendsTwo{BlendsTwo::kNo};

		std::string DriverName()
		{
			const VkPhysicalDeviceProperties& chip = g_chip.properties;
			return std::to_string(chip.vendorID) + " " + std::to_string(chip.deviceID) + " " +
				   std::to_string(chip.driverVersion);
		}

		// Whether an earlier start left this file about this very driver. more: its second line.
		bool WasNoted(const char* name, std::string* more = nullptr)
		{
			std::ifstream file(CacheFolder() + name);
			std::string driver, second;
			std::getline(file, driver);
			std::getline(file, more ? *more : second);
			return driver == DriverName();
		}

		void Note(const char* name, const char* more = "")
		{
			mkdir(CacheFolder().c_str(), 0700);
			std::ofstream(CacheFolder() + name) << DriverName() << std::endl << more << std::endl;
		}

		const char* const kRefused = "/justvk_refused.txt";
		const char* const kHung = "/justvk_hung.txt";
		const char* const kAgain = "again"; // in it: even without marks in the stencil, or it got stuck

		bool Choose(const char* variable, bool isNeeded)
		{
			const char* const asked = getenv(variable);
			return asked ? *asked != '0' : isNeeded;
		}

		bool HasName(const char* part)
		{
			return strstr(g_chip.properties.deviceName, part);
		}

		// The Malis that don't pack a picture that can be read in another format.
		bool IsBeforeValhall()
		{
			for (const char* const name : {"Mali-G31", "Mali-G51", "Mali-G52", "Mali-G71", "Mali-G72", "Mali-G76"})
			{
				const char* const found = strstr(g_chip.properties.deviceName, name);
				const char next = found ? found[strlen(name)] : '0';
				if (next < '0' || next > '9') // (a G720 is no G72)
				{
					return true;
				}
			}
			return false;
		}
	} // namespace

	std::string CacheFolder()
	{
		const char* const folder = getenv("XDG_CACHE_HOME");
		return folder ? folder : "/data/local/tmp";
	}

	void ChooseWays()
	{
		const bool isQualcomm = g_chip.driver == VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
		const bool isArm = g_chip.driver == VK_DRIVER_ID_ARM_PROPRIETARY;
		const bool isPowerVr = g_chip.driver == VK_DRIVER_ID_IMAGINATION_PROPRIETARY;
		const u32 version = g_chip.properties.driverVersion;
		const bool is740 = isQualcomm && HasName("Adreno (TM) 740"), is8xx = isQualcomm && HasName("Adreno (TM) 8");
		const bool isOldest740 = is740 && version < VK_MAKE_VERSION(512, 676, 69); // (two phones hung, one didn't)
		std::string times;
		const bool hung = WasNoted(kHung, &times);
		const char* const direct = getenv("SASRT_DIRECT");

		g_ways.careful = Choose("SASRT_CAREFUL", isOldest740 || (hung && times == kAgain));
		g_ways.needsColour = Choose("SASRT_NEEDSCOLOUR", g_ways.careful);
		g_ways.vertexWait = Choose("SASRT_VERTEXWAIT", g_ways.careful || is8xx);
		g_ways.roughDepth = Choose("SASRT_ROUGHDEPTH", is8xx);
		g_ways.forgetsStates =
			Choose("SASRT_FORGETSTATES", g_ways.careful || (isQualcomm && version < VK_MAKE_VERSION(512, 800, 0)) ||
											 (isArm && version < VK_MAKE_VERSION(44, 1, 0)));
		g_ways.stencilMask = Choose("SASRT_STENCILMASK", isArm && version < VK_MAKE_VERSION(43, 0, 0));
		g_ways.stencilMarks = Choose("SASRT_NOMARKS", (isQualcomm && HasName("Adreno (TM) 61")) || hung);
		g_ways.lateFormats = Choose("SASRT_LATEFORMATS", is740 || (isArm && IsBeforeValhall()));
		g_ways.endsAtHoles = Choose("SASRT_ENDATHOLES", false);
		g_ways.depthOfHoles = Choose("SASRT_DEPTHOFHOLES", false);
		g_ways.notDirect = direct ? *direct == '0' : g_ways.careful;
		g_ways.ownWindow = Choose("SASRT_OWNWINDOW", false);
		g_ways.eachConstants = Choose("SASRT_EACHCONSTANTS", isPowerVr);
		g_ways.oneMaker = Choose("SASRT_ONEMAKER", isPowerVr || g_ways.careful);
		g_ways.oneThread = Choose("SASRT_ONETHREAD", g_ways.careful);
		g_ways.drawsAtOnce = Choose("SASRT_DRAWSATONCE", false) || g_ways.oneThread;
		g_ways.ownFrames = Choose("SASRT_OWNFRAMES", isPowerVr);

		const std::pair<const char*, bool> taken[] = {{"careful", g_ways.careful}, {"needs colour", g_ways.needsColour},
			{"vertices wait", g_ways.vertexWait}, {"rough depth", g_ways.roughDepth},
			{"forgets states", g_ways.forgetsStates}, {"stencil mask", g_ways.stencilMask},
			{"no marks", g_ways.stencilMarks}, {"late formats", g_ways.lateFormats},
			{"ends at holes", g_ways.endsAtHoles}, {"depth of holes", g_ways.depthOfHoles},
			{"not direct", g_ways.notDirect}, {"own window", g_ways.ownWindow},
			{"constants in sets", g_ways.eachConstants}, {"one maker", g_ways.oneMaker},
			{"own frames", g_ways.ownFrames}, {"one thread", g_ways.oneThread}, {"draws at once", g_ways.drawsAtOnce}};
		std::string names;
		for (const auto& [name, isTaken] : taken)
		{
			names += isTaken ? std::string(names.empty() ? "" : ", ") + name : "";
		}
		Log("ways around this driver: %s", names.empty() ? "none" : names.c_str());
	}

	void StartBlendsTwo()
	{
		s_blendsTwo = MayBlendTwo() && !WasNoted(kRefused) ? BlendsTwo::kUnknown
					  : WasNoted(kHung)                    ? BlendsTwo::kNoAndHung
														   : BlendsTwo::kNo;
	}

	bool MayBlendTwo()
	{
		static const char* const s_refuse = getenv("SASRT_REFUSE"); // for testing: 1 refuses them, as such a chip does
		return g_chip.features.dualSrcBlend && !(s_refuse && *s_refuse == '1');
	}

	BlendsTwo GetBlendsTwo()
	{
		return s_blendsTwo;
	}

	void TriedBlendsTwo(VkResult result)
	{
		if (result == VK_SUCCESS)
		{
			BlendsTwo before = BlendsTwo::kUnknown; // (one that was refused counts for all)
			s_blendsTwo.compare_exchange_strong(before, BlendsTwo::kYes);
			return;
		}
		const bool isPassing = result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY ||
							   result == VK_ERROR_DEVICE_LOST;
		if (s_blendsTwo.exchange(BlendsTwo::kNo) != BlendsTwo::kNo && !isPassing)
		{
			Note(kRefused);
		}
	}

	void KeepStuck()
	{
		Log("the driver is stuck");
		if (!getenv("SASRT_CHIPTEST"))
		{
			Note(kHung, kAgain);
		}
	}

	void KeepHang()
	{
		static std::atomic<bool> isKept;
		const bool isChipTest = getenv("SASRT_CHIPTEST"); // (the app finds the way around it: ChipTest.java)
		if (!isKept.exchange(true) && !isChipTest)
		{
			Log("the graphics chip hung");
			Note(kHung, WasNoted(kHung) ? kAgain : "");
		}
		if (isChipTest || getenv("SASRT_TEST"))
		{
			usleep(300000); // (for the log)
			_exit(0);       // (the frames that follow draw nothing: the test would take them for very fast ones)
		}
	}
} // namespace justvk
