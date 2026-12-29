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
// Of the chip test's own there is also "hang" (chip_test.cpp).
#include "vk_faults.h"
#include "vk_compat.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace dxvk::vkcompat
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

		void VKAPI_CALL CmdBindPipeline(VkCommandBuffer commands, VkPipelineBindPoint point, VkPipeline pipeline)
		{
			s_cmdBindPipeline(commands, point, pipeline);
			if (point == VK_PIPELINE_BIND_POINT_GRAPHICS)
			{
				s_cmdSetCullMode(commands, VK_CULL_MODE_NONE);
				s_cmdSetDepthWriteEnable(commands, VK_TRUE);
				s_cmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
			}
		}

		// ---- colourless, holes and marks

		PFN_vkCreateGraphicsPipelines s_createGraphicsPipelines;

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
		void FillHoles(std::vector<uint32_t>& code)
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
		void TestEarly(std::vector<uint32_t>& code)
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

		bool LooksUpSampler(const VkShaderModuleCreateInfo& program)
		{
			const uint32_t kHeaderWords = 5, kOpCapability = 17, kRuntimeArray = 5302;
			const uint32_t* const end = program.pCode + program.codeSize / sizeof(uint32_t);
			for (const uint32_t* at = program.pCode + kHeaderWords; at < end && (*at & 0xffff) == kOpCapability;
				at += *at >> 16)
			{
				if (at[1] == kRuntimeArray)
				{
					return true;
				}
			}
			return false;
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
				std::vector<VkPipelineShaderStageCreateInfo> stages(info.pStages, info.pStages + info.stageCount);
				std::vector<std::vector<uint32_t>> codes(stages.size());
				std::vector<VkShaderModuleCreateInfo> modules(stages.size());
				// (samplerTable: the program gets its slots after this)
				for (const VkPipelineShaderStageCreateInfo& stage : stages)
				{
					const auto* const program = static_cast<const VkShaderModuleCreateInfo*>(stage.pNext);
					if (Has("table") && !g_missing.samplerTable && program &&
						program->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO && LooksUpSampler(*program))
					{
						return VK_ERROR_INITIALIZATION_FAILED;
					}
				}
				const bool isChanged = Has("marks") || (Has("holes") && s_made % 2);
				for (size_t stage = 0; stage < stages.size() && isChanged; ++stage)
				{
					const auto* const module = static_cast<const VkShaderModuleCreateInfo*>(stages[stage].pNext);
					if (module && module->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
					{
						codes[stage].assign(module->pCode, module->pCode + module->codeSize / sizeof(uint32_t));
						Has("marks") ? TestEarly(codes[stage]) : FillHoles(codes[stage]);
						modules[stage] = *module;
						modules[stage].codeSize = codes[stage].size() * sizeof(uint32_t);
						modules[stage].pCode = codes[stage].data();
						stages[stage].pNext = &modules[stage];
					}
				}
				info.pStages = stages.data();
				++s_made;
				const VkResult result = s_createGraphicsPipelines(device, cache, 1, &info, allocator, &pipelines[i]);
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

	PFN_vkVoidFunction FaultyProc(const Driver& driver, const char* name, PFN_vkVoidFunction given)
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
			return AsProc(CmdBindPipeline);
		}
		if ((Has("colourless") || Has("holes") || Has("marks") || Has("table")) && is("vkCreateGraphicsPipelines"))
		{
			s_createGraphicsPipelines = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(given);
			return AsProc(CreateGraphicsPipelines);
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
} // namespace dxvk::vkcompat
