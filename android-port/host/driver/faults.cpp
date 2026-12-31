// Faults of drivers that players reported, or that others found, done on purpose: so that the chip test (host/chip) and
// the picture check (host/app) can be tried on a good chip, with the ways around them. Only with SASRT_FAULT in the
// environment:
//
//   strides     the distance between vertices given while drawing is not taken (Mali r36 to r41)
//   states      what is set while drawing is lost with the next program (Mali before r44, Qualcomm before 512.800)
//   colourless  a step that writes no colour doesn't write its depth either (Adreno 740 with 512.676)
//   second      a second list of commands is passed over (malisx2)
//   holes       every other program with holes in it paints them, too (as on a Mali-G68)
//   marks       what a program throws away does leave its depth and stencil (Mali, Adreno 6xx to 8xx)
//   table       programs that look a sampler up are refused (Mali-G52, PowerVR BXM-4-64)
//   flicker     now and then something isn't drawn
//   empty       after a minute nothing is drawn any more
//   stuck       after a minute the drawing never comes back
//   window      Android's window can't be used (PanVK 27.0.0)
//
// Of the chip test's own there is also "hang" (chip_test.cpp), and of JustVK "justvk" (justvk/vulkan/driver.cpp).
#include "faults.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace driver
{
	namespace
	{
		bool Has(const char* fault)
		{
			static const char* const s_fault = std::getenv("SASRT_FAULT");
			return s_fault && !std::strcmp(s_fault, fault);
		}

		// ---- strides

		PFN_vkCmdBindVertexBuffers2 s_cmdBindVertexBuffers2;

		void VKAPI_CALL CmdBindVertexBuffers2(VkCommandBuffer commands, uint32_t first, uint32_t count,
			const VkBuffer* buffers, const VkDeviceSize* offsets, const VkDeviceSize* sizes,
			const VkDeviceSize* strides)
		{
			static std::vector<VkDeviceSize> s_strides; // what was given at first counts
			if (strides && s_strides.size() < count)
			{
				s_strides.assign(strides, strides + count);
			}
			s_cmdBindVertexBuffers2(
				commands, first, count, buffers, offsets, sizes, strides ? s_strides.data() : nullptr);
		}

		// ---- states

		PFN_vkCmdBindPipeline s_cmdBindPipeline;
		PFN_vkCmdSetCullMode s_cmdSetCullMode;
		PFN_vkCmdSetDepthWriteEnable s_cmdSetDepthWriteEnable;
		PFN_vkCmdSetDepthCompareOp s_cmdSetDepthCompareOp;
		PFN_vkCmdSetStencilWriteMask s_cmdSetStencilWriteMask;
		PFN_vkCmdSetStencilReference s_cmdSetStencilReference;
		PFN_vkCmdSetScissor s_cmdSetScissor;

		void VKAPI_CALL CmdBindPipeline(VkCommandBuffer commands, VkPipelineBindPoint point, VkPipeline pipeline)
		{
			s_cmdBindPipeline(commands, point, pipeline);
			if (point != VK_PIPELINE_BIND_POINT_GRAPHICS)
			{
				return;
			}
			if (s_cmdSetCullMode) // (for DXVK; JustVK has these in its programs)
			{
				s_cmdSetCullMode(commands, VK_CULL_MODE_NONE);
				s_cmdSetDepthWriteEnable(commands, VK_TRUE);
				s_cmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
			}
			const VkRect2D corner = {{0, 0}, {1, 1}};
			s_cmdSetScissor(commands, 0, 1, &corner);
			s_cmdSetStencilWriteMask(commands, VK_STENCIL_FACE_FRONT_AND_BACK, 0);
			s_cmdSetStencilReference(commands, VK_STENCIL_FACE_FRONT_AND_BACK, 0);
		}

		// ---- colourless, holes and marks

		PFN_vkCreateGraphicsPipelines s_createGraphicsPipelines;
		PFN_vkCreateShaderModule s_createShaderModule;
		PFN_vkDestroyShaderModule s_destroyShaderModule;
		bool s_hasSlots;

		using Code = std::vector<uint32_t>;

		// What was in each module: DXVK gives the program with the pipeline, JustVK a module of it.
		std::mutex& s_modulesLock = *new std::mutex; // (never taken down: programs are made until the very end)
		std::map<VkShaderModule, Code> s_modules;

		VkResult VKAPI_CALL CreateShaderModule(VkDevice device, const VkShaderModuleCreateInfo* info,
			const VkAllocationCallbacks* allocator, VkShaderModule* module)
		{
			const VkResult result = s_createShaderModule(device, info, allocator, module);
			if (result == VK_SUCCESS)
			{
				std::lock_guard<std::mutex> hold(s_modulesLock);
				s_modules[*module] = Code(info->pCode, info->pCode + info->codeSize / sizeof(uint32_t));
			}
			return result;
		}

		Code CodeOf(const VkPipelineShaderStageCreateInfo& stage)
		{
			const auto* const program = static_cast<const VkShaderModuleCreateInfo*>(stage.pNext);
			if (program && program->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
			{
				return Code(program->pCode, program->pCode + program->codeSize / sizeof(uint32_t));
			}
			std::lock_guard<std::mutex> hold(s_modulesLock);
			const auto found = s_modules.find(stage.module);
			return found == s_modules.end() ? Code() : found->second;
		}

		bool WritesColour(const VkGraphicsPipelineCreateInfo& info)
		{
			for (uint32_t i = 0; info.pColorBlendState && i < info.pColorBlendState->attachmentCount; ++i)
			{
				if (info.pColorBlendState->pAttachments[i].colorWriteMask)
				{
					return true;
				}
			}
			return false;
		}

		// Takes out what throws pixels away.
		void FillHoles(Code& code)
		{
			const uint32_t kHeaderWords = 5, kOpDemote = 5380, kNothing = 1 << 16; // OpNop, of one word
			for (size_t at = kHeaderWords; at < code.size() && code[at] >> 16; at += code[at] >> 16)
			{
				if ((code[at] & 0xffff) == kOpDemote)
				{
					code[at] = kNothing;
				}
			}
		}

		// Has the chip test and write depth and stencil before the program, unless that writes the depth itself.
		void TestEarly(Code& code)
		{
			const uint32_t kHeaderWords = 5, kOpExecutionMode = 16, kEarlyTests = 9, kDepthReplacing = 12;
			const uint32_t kOriginUpperLeft = 7, kWords = 3;
			size_t mode = 0;
			for (size_t at = kHeaderWords; at < code.size() && code[at] >> 16; at += code[at] >> 16)
			{
				if ((code[at] & 0xffff) == kOpExecutionMode)
				{
					if (code[at + 2] == kDepthReplacing)
					{
						return;
					}
					mode = code[at + 2] == kOriginUpperLeft ? at : mode;
				}
			}
			if (mode)
			{
				const uint32_t early[kWords] = {kWords << 16 | kOpExecutionMode, code[mode + 1], kEarlyTests};
				code.insert(code.begin() + long(mode + kWords), early, early + kWords);
			}
		}

		bool LooksUpSampler(const Code& code)
		{
			const uint32_t kHeaderWords = 5, kOpCapability = 17, kRuntimeArray = 5302;
			for (size_t at = kHeaderWords; at + 1 < code.size() && (code[at] & 0xffff) == kOpCapability;
				at += code[at] >> 16)
			{
				if (code[at + 1] == kRuntimeArray)
				{
					return true;
				}
			}
			return false;
		}

		// The pipeline with its programs changed as the fault says.
		VkResult CreateChanged(VkDevice device, VkPipelineCache cache, VkGraphicsPipelineCreateInfo info,
			const VkAllocationCallbacks* allocator, VkPipeline* pipeline)
		{
			std::vector<VkPipelineShaderStageCreateInfo> stages(info.pStages, info.pStages + info.stageCount);
			std::vector<VkShaderModule> made;
			for (VkPipelineShaderStageCreateInfo& stage : stages)
			{
				Code code = CodeOf(stage);
				if (code.empty())
				{
					continue;
				}
				Has("marks") ? TestEarly(code) : FillHoles(code);
				VkShaderModuleCreateInfo program = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
				program.codeSize = code.size() * sizeof(uint32_t);
				program.pCode = code.data();
				VkShaderModule module = VK_NULL_HANDLE;
				if (s_createShaderModule(device, &program, nullptr, &module) == VK_SUCCESS)
				{
					made.push_back(module);
					stage.module = module;
					stage.pNext = nullptr; // (the program, for DXVK)
				}
			}
			info.pStages = stages.data();
			const VkResult result = s_createGraphicsPipelines(device, cache, 1, &info, allocator, pipeline);
			for (const VkShaderModule module : made)
			{
				s_destroyShaderModule(device, module, nullptr);
			}
			return result;
		}

		VkResult VKAPI_CALL CreateGraphicsPipelines(VkDevice device, VkPipelineCache cache, uint32_t count,
			const VkGraphicsPipelineCreateInfo* infos, const VkAllocationCallbacks* allocator, VkPipeline* pipelines)
		{
			static uint32_t s_made;
			for (uint32_t i = 0; i < count; ++i)
			{
				VkGraphicsPipelineCreateInfo info = infos[i];
				VkPipelineRasterizationStateCreateInfo raster = {};
				if (Has("colourless") && info.pRasterizationState && !WritesColour(info))
				{
					raster = *info.pRasterizationState;
					raster.rasterizerDiscardEnable = VK_TRUE;
					info.pRasterizationState = &raster;
				}
				for (uint32_t stage = 0; Has("table") && !s_hasSlots && stage < info.stageCount; ++stage)
				{
					if (LooksUpSampler(CodeOf(info.pStages[stage])))
					{
						return VK_ERROR_INITIALIZATION_FAILED;
					}
				}
				const bool isChanged = Has("marks") || (Has("holes") && s_made % 2);
				++s_made;
				const VkResult result =
					isChanged ? CreateChanged(device, cache, info, allocator, &pipelines[i])
							  : s_createGraphicsPipelines(device, cache, 1, &info, allocator, &pipelines[i]);
				if (result != VK_SUCCESS)
				{
					return result;
				}
			}
			return VK_SUCCESS;
		}

		// ---- flicker, empty and stuck

		PFN_vkCmdDrawIndexed s_cmdDrawIndexed;
		PFN_vkCmdDrawMultiIndexedEXT s_cmdDrawMultiIndexed;

		bool IsLeftOut()
		{
			const int kOneOf = 200;
			const std::chrono::minutes kLater(1);
			static const auto s_start = std::chrono::steady_clock::now();
			if (Has("flicker"))
			{
				return std::rand() % kOneOf == 0;
			}
			const bool isLater = std::chrono::steady_clock::now() - s_start > kLater;
			while (isLater && Has("stuck"))
			{
				std::this_thread::sleep_for(kLater);
			}
			return isLater;
		}

		void VKAPI_CALL CmdDrawIndexed(VkCommandBuffer commands, uint32_t count, uint32_t instances, uint32_t first,
			int32_t offset, uint32_t firstInstance)
		{
			if (!IsLeftOut())
			{
				s_cmdDrawIndexed(commands, count, instances, first, offset, firstInstance);
			}
		}

		void VKAPI_CALL CmdDrawMultiIndexed(VkCommandBuffer commands, uint32_t count,
			const VkMultiDrawIndexedInfoEXT* draws, uint32_t instances, uint32_t firstInstance, uint32_t stride,
			const int32_t* offset)
		{
			if (!IsLeftOut())
			{
				s_cmdDrawMultiIndexed(commands, count, draws, instances, firstInstance, stride, offset);
			}
		}

		// ---- window

		VkResult VKAPI_CALL CreateSwapchain(
			VkDevice, const VkSwapchainCreateInfoKHR*, const VkAllocationCallbacks*, VkSwapchainKHR*)
		{
			return VK_ERROR_INVALID_EXTERNAL_HANDLE;
		}

		// ---- second

		void VKAPI_CALL CmdExecuteCommands(VkCommandBuffer, uint32_t, const VkCommandBuffer*) {}
	} // namespace

	PFN_vkVoidFunction FaultyProc(const Driver& driver, const char* name, PFN_vkVoidFunction given, bool hasSlots)
	{
		const auto is = [name](const char* other)
		{
			return !std::strcmp(name, other);
		};
		const bool leavesOut = Has("flicker") || Has("empty") || Has("stuck");
		if (Has("strides") && is("vkCmdBindVertexBuffers2"))
		{
			s_cmdBindVertexBuffers2 = reinterpret_cast<PFN_vkCmdBindVertexBuffers2>(given);
			return AsProc(CmdBindVertexBuffers2);
		}
		if (Has("states") && is("vkCmdBindPipeline"))
		{
			s_cmdBindPipeline = reinterpret_cast<PFN_vkCmdBindPipeline>(given);
			driver.Load(s_cmdSetCullMode, "vkCmdSetCullMode");
			driver.Load(s_cmdSetDepthWriteEnable, "vkCmdSetDepthWriteEnable");
			driver.Load(s_cmdSetDepthCompareOp, "vkCmdSetDepthCompareOp");
			driver.Load(s_cmdSetStencilWriteMask, "vkCmdSetStencilWriteMask");
			driver.Load(s_cmdSetStencilReference, "vkCmdSetStencilReference");
			driver.Load(s_cmdSetScissor, "vkCmdSetScissor");
			return AsProc(CmdBindPipeline);
		}
		if ((Has("colourless") || Has("holes") || Has("marks") || Has("table")) && is("vkCreateGraphicsPipelines"))
		{
			s_createGraphicsPipelines = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(given);
			driver.Load(s_createShaderModule, "vkCreateShaderModule");
			driver.Load(s_destroyShaderModule, "vkDestroyShaderModule");
			s_hasSlots = hasSlots;
			return AsProc(CreateGraphicsPipelines);
		}
		if ((Has("holes") || Has("marks")) && is("vkCreateShaderModule"))
		{
			s_createShaderModule = reinterpret_cast<PFN_vkCreateShaderModule>(given);
			return AsProc(CreateShaderModule);
		}
		if (leavesOut && is("vkCmdDrawIndexed"))
		{
			s_cmdDrawIndexed = reinterpret_cast<PFN_vkCmdDrawIndexed>(given);
			return AsProc(CmdDrawIndexed);
		}
		if (leavesOut && is("vkCmdDrawMultiIndexedEXT"))
		{
			s_cmdDrawMultiIndexed = reinterpret_cast<PFN_vkCmdDrawMultiIndexedEXT>(given);
			return AsProc(CmdDrawMultiIndexed);
		}
		if (Has("window") && is("vkCreateSwapchainKHR"))
		{
			return AsProc(CreateSwapchain);
		}
		if (Has("second") && is("vkCmdExecuteCommands"))
		{
			return AsProc(CmdExecuteCommands);
		}
		return given;
	}
} // namespace driver
