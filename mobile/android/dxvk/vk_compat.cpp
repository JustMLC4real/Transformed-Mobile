// Stand-ins for VK_KHR_maintenance5, VK_KHR_maintenance6 and VK_KHR_load_store_op_none on drivers without them;
// vk_empty_slots.cpp has those for nullDescriptor, vk_sampler_table.cpp that for descriptorIndexing.
//
// The driver's functions are kept for one device at a time, which is how the game uses Direct3D.
#include "vk_compat.h"
#include "driver/faults.h"
#include "driver/own_window.h"
#include "vk_empty_slots.h"
#include "vk_holes.h"
#include "vk_pipeline_cache.h"
#include "vk_sampler_table.h"
#include "util/log/log.h"
#include "util/util_string.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace dxvk::vkcompat
{
	Missing g_missing;

	namespace
	{
		std::atomic<BlendsTwo> s_blendsTwo;
		std::string s_driver; // which one it is; in the file: the one that refused

		char AskedToRefuse()
		{
			static const char* const s_asked = std::getenv("SASRT_REFUSE");
			return s_asked ? *s_asked : 0;
		}

		std::string RefusedPath()
		{
			// (up to version 1.15 it was blends_two_refused.txt: those programs were written in a way that Qualcomm's
			// drivers of 2023 refuse)
			return CacheFolder() + "/whole_blends_two_refused.txt";
		}
	} // namespace

	bool refusesTwo()
	{
		return AskedToRefuse() == '1';
	}

	constexpr const char* kHungBefore = "the graphics chip hung"; // (what version 1.6 wrote, without the driver)

	static std::string HangPath()
	{
		return CacheFolder() + "/hung.txt";
	}

	static std::string PlainPath()
	{
		return CacheFolder() + "/draws_plainly.txt";
	}

	namespace
	{
		constexpr const char* kCareful = "careful"; // the file's second line, when plain drawing didn't prevent it
		constexpr const char* kLightAtOnce = "light at once"; // its third, when that was drawn so without BlendsTwo

		struct Hang
		{
			bool isKnown = false; // of this driver
			bool wasPlain = false;
			bool hadLightAtOnce = false;
		};

		Hang EarlierHang()
		{
			std::ifstream file(PlainPath());
			std::string driver, way, light;
			std::getline(file, driver);
			std::getline(file, way);
			std::getline(file, light);
			return {!driver.empty() && (driver == s_driver || driver == kHungBefore), way == kCareful,
				light == kLightAtOnce};
		}
	} // namespace

	void startBlendsTwo(bool isSupported)
	{
		std::ifstream file(RefusedPath());
		std::string refused;
		std::getline(file, refused);
		const bool isRefused = refused == s_driver;
		const Hang hang = EarlierHang();
		s_blendsTwo = isSupported && !isRefused             ? BlendsTwo::unknown
					  : hang.isKnown && hang.hadLightAtOnce ? BlendsTwo::noAndHung
															: BlendsTwo::no;
		if (isRefused)
		{
			Logger::info("Blending by a second colour: refused at an earlier start");
		}
	}

	void triedBlendsTwo(VkResult result)
	{
		if (AskedToRefuse() == '2')
		{
			return;
		}
		if (result == VK_SUCCESS)
		{
			BlendsTwo before = BlendsTwo::unknown; // (one that was refused counts for all)
			s_blendsTwo.compare_exchange_strong(before, BlendsTwo::yes);
			return;
		}
		const bool isPassing = result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY ||
							   result == VK_ERROR_DEVICE_LOST;
		if (s_blendsTwo.exchange(BlendsTwo::no) != BlendsTwo::no && !isPassing && !CacheFolder().empty())
		{
			mkdir(CacheFolder().c_str(), 0700);
			std::ofstream(RefusedPath()) << s_driver << std::endl;
		}
	}

	// A way of drawing: as the variable for testing says, else as the driver needs.
	static bool Choose(const char* variable, bool isNeeded)
	{
		const char* const asked = std::getenv(variable);
		return asked ? *asked != '0' : isNeeded;
	}

	// The Malis that don't pack a picture that can be read in another format
	static bool IsBeforeValhall(const char* name)
	{
		for (const char* const chip : {"Mali-G31", "Mali-G51", "Mali-G52", "Mali-G71", "Mali-G72", "Mali-G76"})
		{
			const char* const found = std::strstr(name, chip);
			const char next = found ? found[std::strlen(chip)] : '0';
			if (next < '0' || next > '9') // (a G720 is no G72)
			{
				return true;
			}
		}
		return false;
	}

	void chooseWays(const VkPhysicalDeviceProperties& chip, VkDriverId driver)
	{
		const bool isQualcomm = driver == VK_DRIVER_ID_QUALCOMM_PROPRIETARY;
		const bool isArm = driver == VK_DRIVER_ID_ARM_PROPRIETARY;
		s_driver = str::format(chip.vendorID, " ", chip.deviceID, " ", chip.driverVersion, refusesTwo() ? " test" : "");

		// Two phones with an Adreno 740 and driver 512.676.1 hung in the first shadow map, however they were drawn on;
		// one with 512.676.69 didn't
		const bool is740 = isQualcomm && std::strstr(chip.deviceName, "Adreno (TM) 740");
		const bool isOldest = is740 && chip.driverVersion < VK_MAKE_VERSION(512, 676, 69);
		const Hang hang = EarlierHang();
		g_missing.careful = Choose("SASRT_CAREFUL", isOldest || (hang.isKnown && hang.wasPlain));
		g_missing.needsColour = Choose("SASRT_NEEDSCOLOUR", g_missing.careful);
		g_missing.forgetsStates = Choose("SASRT_FORGETSTATES",
			g_missing.careful || (isQualcomm && chip.driverVersion < VK_MAKE_VERSION(512, 800, 0)) ||
				(isArm && chip.driverVersion < VK_MAKE_VERSION(44, 1, 0)));
		g_missing.oneQueue = Choose("SASRT_ONEQUEUE", true);
		const bool isNewest = isQualcomm && std::strstr(chip.deviceName, "Adreno (TM) 840") &&
							  chip.driverVersion >= VK_MAKE_VERSION(512, 842, 0);
		const bool isMalisx2 = isArm && std::getenv("SASRT_DRIVER"); // (it calls itself Arm's)
		g_missing.phoneWay = Choose("SASRT_PLAIN", isNewest || isMalisx2);
		g_missing.presentTimes = Choose("SASRT_PRESENTTIMES", isQualcomm);
		g_missing.roughDepth = Choose("SASRT_ROUGHDEPTH", isQualcomm && std::strstr(chip.deviceName, "Adreno (TM) 8"));
		g_missing.stencilMask = Choose("SASRT_STENCILMASK", isArm && chip.driverVersion < VK_MAKE_VERSION(43, 0, 0));
		g_missing.stencilMarks = Choose("SASRT_NOMARKS",
			(isQualcomm && std::strstr(chip.deviceName, "Adreno (TM) 61")) || (hang.isKnown && hang.wasPlain));
		g_missing.endsAtHoles = Choose("SASRT_ENDATHOLES", false);
		g_missing.depthOfHoles = Choose("SASRT_DEPTHOFHOLES", false);
		g_missing.samplerSlots = Choose("SASRT_SAMPLERSLOTS", std::strstr(chip.deviceName, "BXM-4-64"));
		g_missing.ownWindow = Choose("SASRT_OWNWINDOW", false);
		g_missing.lateFormats = Choose("SASRT_LATEFORMATS", is740 || (isArm && IsBeforeValhall(chip.deviceName)));
	}

	void keepHang()
	{
		const bool isChipTest = std::getenv("SASRT_CHIPTEST"); // (the app finds the way around it: ChipTest.java)
		if (!isChipTest && !CacheFolder().empty())
		{
			const bool isPlain = g_missing.careful || g_missing.phoneWay || EarlierHang().isKnown;
			mkdir(CacheFolder().c_str(), 0700);
			const BlendsTwo blendsTwo = s_blendsTwo;
			const bool hasLightAtOnce = blendsTwo == BlendsTwo::no || blendsTwo == BlendsTwo::noAndHung;
			std::ofstream(HangPath()) << s_driver << std::endl
									  << (isPlain ? kCareful : "") << std::endl
									  << (hasLightAtOnce ? kLightAtOnce : "") << std::endl;
		}
		if (isChipTest || std::getenv("SASRT_TEST"))
		{
			usleep(300000); // (for the log)
			_exit(0);       // (the frames that follow draw nothing: the test would take them for very fast ones)
		}
	}

	bool startLookingForHang()
	{
		const bool hasHung = !CacheFolder().empty() && std::rename(HangPath().c_str(), PlainPath().c_str()) == 0;
		if (!hasHung && !std::getenv("SASRT_HANG"))
		{
			return false;
		}
		Logger::info("The graphics chip hung at an earlier start: looking for where");
		return true;
	}

	bool drawsPlainly()
	{
		if (g_missing.careful)
		{
			return true; // (told where the device is made)
		}
		if (g_missing.phoneWay)
		{
			Logger::info("Drawing the plain way on this graphics chip");
			return true;
		}
		if (std::getenv("SASRT_PLAIN") || !EarlierHang().isKnown)
		{
			return false;
		}
		Logger::info("The graphics chip hung at an earlier start: drawing the plain way");
		return true;
	}

	bool isHangAsked()
	{
		static const char* const s_seconds = std::getenv("SASRT_HANG");
		static const auto s_start = std::chrono::steady_clock::now();
		return s_seconds && std::chrono::steady_clock::now() - s_start > std::chrono::seconds(std::atoi(s_seconds));
	}

	namespace
	{
		// ---- VK_KHR_maintenance5

		PFN_vkCmdBindIndexBuffer s_cmdBindIndexBuffer;
		PFN_vkCreateGraphicsPipelines s_createGraphicsPipelines;
		PFN_vkCreateComputePipelines s_createComputePipelines;
		PFN_vkCreateShaderModule s_createShaderModule;
		PFN_vkDestroyShaderModule s_destroyShaderModule;
		PFN_vkCreateImage s_createImage;
		PFN_vkDestroyImage s_destroyImage;
		PFN_vkGetImageSubresourceLayout s_getImageSubresourceLayout;

		// Without the size, which older functions don't take. An empty buffer becomes the zeroes.
		void VKAPI_CALL CmdBindIndexBuffer2(
			VkCommandBuffer commands, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize, VkIndexType type)
		{
			if (buffer)
			{
				s_cmdBindIndexBuffer(commands, buffer, offset, type);
			}
			else if (ZeroBuffer())
			{
				s_cmdBindIndexBuffer(commands, ZeroBuffer(), 0, type);
			}
		}

		// The layout of a picture in rows, from a picture made only to ask it of.
		void VKAPI_CALL GetDeviceImageSubresourceLayout(
			VkDevice device, const VkDeviceImageSubresourceInfo* info, VkSubresourceLayout2* layout)
		{
			VkImage image = VK_NULL_HANDLE;
			layout->subresourceLayout = {};
			if (s_createImage(device, info->pCreateInfo, nullptr, &image) != VK_SUCCESS)
			{
				return;
			}
			s_getImageSubresourceLayout(
				device, image, &info->pSubresource->imageSubresource, &layout->subresourceLayout);
			s_destroyImage(device, image, nullptr);
		}

		// Tells in the log when a shader does need whole numbers of 64 bits on a chip without them.
		void CheckNumbers(const VkShaderModuleCreateInfo& info)
		{
			constexpr uint32_t kHeaderWords = 5, kOpCapability = 17, kInt64 = 11;
			const uint32_t* const code = info.pCode;
			const size_t words = info.codeSize / sizeof(uint32_t);
			// (the capabilities come first)
			for (size_t at = kHeaderWords; at + 1 < words && (code[at] & 0xFFFF) == kOpCapability; at += code[at] >> 16)
			{
				if (code[at + 1] == kInt64)
				{
					Logger::warn("NOT AVAILABLE: a shader wants 64-bit whole numbers");
				}
			}
		}

		// For testing: writes each program into the folder SASRT_PROGRAMS as the driver gets it (dev/android/translators.py).
		void KeepProgram(const VkShaderModuleCreateInfo& info, VkShaderStageFlagBits stage)
		{
			static const char* const s_folder = std::getenv("SASRT_PROGRAMS");
			if (!s_folder)
			{
				return;
			}
			const auto* const code = reinterpret_cast<const char*>(info.pCode);
			const char* const kind = stage == VK_SHADER_STAGE_VERTEX_BIT     ? "vert"
									 : stage == VK_SHADER_STAGE_FRAGMENT_BIT ? "frag"
																			 : "comp";
			const size_t number = std::hash<std::string_view>()({code, info.codeSize});
			const std::string path = str::format(s_folder, "/", std::hex, number, ".", kind, ".spv");
			std::ofstream(path, std::ios::binary).write(code, std::streamsize(info.codeSize));
		}

		// With maintenance5 a shader's code may hang on the stage itself. Without it the stage gets a module, which has
		// to live only while the pipeline is made.
		class ShaderModules
		{
		public:
			explicit ShaderModules(VkDevice device) : m_device(device) {}

			~ShaderModules()
			{
				for (const VkShaderModule module : m_modules)
				{
					s_destroyShaderModule(m_device, module, nullptr);
				}
			}

			void Give(VkPipelineShaderStageCreateInfo& stage, VkPipelineLayout layout)
			{
				if (stage.module)
				{
					return;
				}
				auto* before = reinterpret_cast<VkBaseInStructure*>(&stage);
				while (before->pNext && before->pNext->sType != VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
				{
					before = const_cast<VkBaseInStructure*>(before->pNext);
				}
				if (!before->pNext)
				{
					return;
				}
				VkShaderModuleCreateInfo info = *reinterpret_cast<const VkShaderModuleCreateInfo*>(before->pNext);
				const void* const rest = info.pNext;
				info.pNext = nullptr;
				if (g_missing.int64)
				{
					CheckNumbers(info);
				}
				ProgramWithSlots own;
				if (g_missing.samplerTable)
				{
					own = withSamplerSlots(info.pCode, info.codeSize / sizeof(uint32_t));
				}
				if (!own.code.empty())
				{
					noteSamplerSlots(layout, own.slots);
					info.pCode = own.code.data();
					info.codeSize = own.code.size() * sizeof(uint32_t);
				}
				KeepProgram(info, stage.stage);
				if (s_createShaderModule(m_device, &info, nullptr, &stage.module) == VK_SUCCESS)
				{
					m_modules.push_back(stage.module);
					before->pNext = static_cast<const VkBaseInStructure*>(rest);
				}
			}

		private:
			VkDevice m_device;
			std::vector<VkShaderModule> m_modules;
		};

		// Takes the flags of 64 bits out of what hangs on a pipeline, and puts them in its own of 32: they are the same
		// bits.
		template <class CreateInfo>
		void UseOldFlags(CreateInfo& info)
		{
			auto* before = reinterpret_cast<VkBaseOutStructure*>(&info);
			while (before->pNext)
			{
				if (before->pNext->sType == VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO)
				{
					const auto* const flags = reinterpret_cast<VkPipelineCreateFlags2CreateInfo*>(before->pNext);
					info.flags |= VkPipelineCreateFlags(flags->flags);
					before->pNext = before->pNext->pNext;
				}
				else
				{
					before = before->pNext;
				}
			}
		}

		VkResult VKAPI_CALL CreateGraphicsPipelines(VkDevice device, VkPipelineCache cache, uint32_t count,
			const VkGraphicsPipelineCreateInfo* infos, const VkAllocationCallbacks* callbacks, VkPipeline* out)
		{
			std::vector<VkGraphicsPipelineCreateInfo> own(infos, infos + count);
			std::vector<std::vector<VkPipelineShaderStageCreateInfo>> stages(count);
			ShaderModules modules(device);
			for (uint32_t i = 0; i < count; i++)
			{
				UseOldFlags(own[i]);
				if (!own[i].stageCount)
				{
					continue;
				}
				stages[i].assign(own[i].pStages, own[i].pStages + own[i].stageCount);
				for (VkPipelineShaderStageCreateInfo& stage : stages[i])
				{
					modules.Give(stage, own[i].layout);
				}
				own[i].pStages = stages[i].data();
			}
			return s_createGraphicsPipelines(device, cache, count, own.data(), callbacks, out);
		}

		VkResult VKAPI_CALL CreateComputePipelines(VkDevice device, VkPipelineCache cache, uint32_t count,
			const VkComputePipelineCreateInfo* infos, const VkAllocationCallbacks* callbacks, VkPipeline* out)
		{
			std::vector<VkComputePipelineCreateInfo> own(infos, infos + count);
			ShaderModules modules(device);
			for (VkComputePipelineCreateInfo& info : own)
			{
				UseOldFlags(info);
				modules.Give(info.stage, info.layout);
			}
			return s_createComputePipelines(device, cache, count, own.data(), callbacks, out);
		}

		PFN_vkVoidFunction Maintenance5Proc(const Driver& driver, const char* name)
		{
			const auto is = [name](const char* other)
			{
				return !std::strcmp(name, other);
			};
			const auto loadModuleFunctions = [&driver]
			{
				driver.Load(s_createShaderModule, "vkCreateShaderModule");
				driver.Load(s_destroyShaderModule, "vkDestroyShaderModule");
			};
			if (is("vkCmdBindIndexBuffer2KHR"))
			{
				driver.Load(s_cmdBindIndexBuffer, "vkCmdBindIndexBuffer");
				return AsProc(&CmdBindIndexBuffer2);
			}
			if (is("vkCreateGraphicsPipelines"))
			{
				driver.Load(s_createGraphicsPipelines, name);
				loadModuleFunctions();
				return AsProc(&CreateGraphicsPipelines);
			}
			if (is("vkCreateComputePipelines"))
			{
				driver.Load(s_createComputePipelines, name);
				loadModuleFunctions();
				return AsProc(&CreateComputePipelines);
			}
			if (is("vkGetDeviceImageSubresourceLayoutKHR"))
			{
				driver.Load(s_createImage, "vkCreateImage");
				driver.Load(s_destroyImage, "vkDestroyImage");
				driver.Load(s_getImageSubresourceLayout, "vkGetImageSubresourceLayout");
				return AsProc(&GetDeviceImageSubresourceLayout);
			}
			return nullptr;
		}

		// ---- VK_KHR_maintenance6

		PFN_vkCmdBindDescriptorSets s_cmdBindDescriptorSets;
		PFN_vkCmdPushConstants s_cmdPushConstants;

		void VKAPI_CALL CmdBindDescriptorSets2(VkCommandBuffer commands, const VkBindDescriptorSetsInfo* info)
		{
			const auto bind = [&](VkPipelineBindPoint bindPoint)
			{
				s_cmdBindDescriptorSets(commands, bindPoint, info->layout, info->firstSet, info->descriptorSetCount,
					info->pDescriptorSets, info->dynamicOffsetCount, info->pDynamicOffsets);
			};
			if (info->stageFlags & VK_SHADER_STAGE_ALL_GRAPHICS)
			{
				bind(VK_PIPELINE_BIND_POINT_GRAPHICS);
			}
			if (info->stageFlags & VK_SHADER_STAGE_COMPUTE_BIT)
			{
				bind(VK_PIPELINE_BIND_POINT_COMPUTE);
			}
		}

		void VKAPI_CALL CmdPushConstants2(VkCommandBuffer commands, const VkPushConstantsInfo* info)
		{
			s_cmdPushConstants(commands, info->layout, info->stageFlags, info->offset, info->size, info->pValues);
		}

		PFN_vkVoidFunction Maintenance6Proc(const Driver& driver, const char* name)
		{
			if (!std::strcmp(name, "vkCmdBindDescriptorSets2KHR"))
			{
				driver.Load(s_cmdBindDescriptorSets, "vkCmdBindDescriptorSets");
				return AsProc(&CmdBindDescriptorSets2);
			}
			if (!std::strcmp(name, "vkCmdPushConstants2KHR"))
			{
				driver.Load(s_cmdPushConstants, "vkCmdPushConstants");
				return AsProc(&CmdPushConstants2);
			}
			return nullptr;
		}

		// ---- VK_KHR_load_store_op_none

		PFN_vkCmdBeginRendering s_cmdBeginRendering;

		// An attachment that is not touched is loaded instead: the same result, a little more work.
		void LoadInsteadOfNone(VkRenderingAttachmentInfo& attachment)
		{
			if (attachment.loadOp == VK_ATTACHMENT_LOAD_OP_NONE)
			{
				attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
			}
		}

		void VKAPI_CALL CmdBeginRendering(VkCommandBuffer commands, const VkRenderingInfo* info)
		{
			constexpr uint32_t kMostColours = 8;
			VkRenderingInfo own = *info;
			VkRenderingAttachmentInfo colours[kMostColours], depth, stencil;
			if (own.colorAttachmentCount && own.colorAttachmentCount <= kMostColours)
			{
				for (uint32_t i = 0; i < own.colorAttachmentCount; i++)
				{
					colours[i] = info->pColorAttachments[i];
					LoadInsteadOfNone(colours[i]);
				}
				own.pColorAttachments = colours;
			}
			if (own.pDepthAttachment)
			{
				depth = *own.pDepthAttachment;
				LoadInsteadOfNone(depth);
				own.pDepthAttachment = &depth;
			}
			if (own.pStencilAttachment)
			{
				stencil = *own.pStencilAttachment;
				LoadInsteadOfNone(stencil);
				own.pStencilAttachment = &stencil;
			}
			s_cmdBeginRendering(commands, &own);
		}

		PFN_vkVoidFunction LoadOpNoneProc(const Driver& driver, const char* name)
		{
			if (std::strcmp(name, "vkCmdBeginRendering"))
			{
				return nullptr;
			}
			driver.Load(s_cmdBeginRendering, name);
			return AsProc(&CmdBeginRendering);
		}
	} // namespace

	PFN_vkVoidFunction deviceProc(VkDevice device, PFN_vkGetDeviceProcAddr get, const char* name)
	{
		const Driver driver = {device, get};
		const PFN_vkVoidFunction real = get(device, name);
		PFN_vkVoidFunction own = nullptr;
		if (g_missing.maintenance5 || g_missing.samplerTable) // (the latter for the programs, which it changes)
		{
			own = Maintenance5Proc(driver, name);
		}
		if (!own && g_missing.maintenance6)
		{
			own = Maintenance6Proc(driver, name);
		}
		if (!own && g_missing.loadOpNone)
		{
			own = LoadOpNoneProc(driver, name);
		}
		if (!own && g_missing.nullDescriptor)
		{
			own = EmptySlotsProc(driver, name);
		}
		const PFN_vkVoidFunction chosen = own ? own : real;
		const PFN_vkVoidFunction kept = PipelineCacheProc(driver, name, chosen);
		const PFN_vkVoidFunction last =
			driver::FaultyProc(driver, name, kept ? kept : chosen, g_missing.samplerTable); // (the rest is ours)
		const PFN_vkVoidFunction withHoles = HolesProc(name, last);
		if (!g_missing.ownWindow)
		{
			return withHoles;
		}
		const driver::OwnWindowNeeds needs = {
			g_missing.graphicsFamily, g_missing.hostMemoryTypes, g_missing.cachedMemoryTypes};
		return driver::OwnWindowProc(driver, needs, name, withHoles);
	}
} // namespace dxvk::vkcompat

void driver::Tell(const char* line)
{
	dxvk::Logger::info(line);
}

// Whether the game has to do without marks in the stencil (Missing::stencilMarks).
extern "C" __attribute__((visibility("default"))) uint32_t SasrtHangsOnMarks()
{
	return dxvk::vkcompat::g_missing.stencilMarks;
}

extern "C" __attribute__((visibility("default"))) uint32_t SasrtBlendsTwo()
{
	return uint32_t(dxvk::vkcompat::s_blendsTwo.load());
}
