#include "vk_holes.h"
#include "spirv/unified1/spirv.hpp"
#include "vk_compat.h"
#include <cstring>
#include <initializer_list>
#include <vector>

namespace dxvk::vkcompat
{
	namespace
	{
		using Words = std::vector<uint32_t>;

		constexpr size_t kHeaderWords = 5, kBound = 3; // (the bound: one more than the highest number in use)

		struct Instruction
		{
			spv::Op op;
			const uint32_t* words;
			uint32_t count;
		};

		std::vector<Instruction> Read(const uint32_t* code, size_t words)
		{
			std::vector<Instruction> all;
			for (size_t at = kHeaderWords; at < words && code[at] >> 16; at += code[at] >> 16)
			{
				all.push_back({spv::Op(code[at] & 0xffff), code + at, code[at] >> 16});
			}
			return all;
		}

		void Add(Words& out, spv::Op op, std::initializer_list<uint32_t> values)
		{
			out.push_back(uint32_t(values.size() + 1) << 16 | op);
			out.insert(out.end(), values);
		}

		void Add(Words& out, const Instruction& instruction)
		{
			out.insert(out.end(), instruction.words, instruction.words + instruction.count);
		}

		// What a program has already of what writing the depth takes; 0: not there.
		struct Found
		{
			uint32_t main = 0, number = 0, four = 0; // the types: a number, and four of them
			uint32_t place = 0;                      // of the pixel (FragCoord)
			bool hasHoles = false, writesDepth = false;

			explicit Found(const std::vector<Instruction>& all)
			{
				for (const auto& [op, is, count] : all)
				{
					if (op == spv::OpEntryPoint && is[1] == spv::ExecutionModelFragment)
					{
						main = is[2];
					}
					else if (op == spv::OpExecutionMode && is[2] == spv::ExecutionModeDepthReplacing)
					{
						writesDepth = true;
					}
					else if (op == spv::OpDecorate && is[2] == spv::DecorationBuiltIn && is[3] == spv::BuiltInFragCoord)
					{
						place = is[1];
					}
					else if (op == spv::OpTypeFloat && is[2] == 32)
					{
						number = is[1];
					}
					else if (op == spv::OpTypeVector && is[2] == number && is[3] == 4)
					{
						four = is[1];
					}
					hasHoles |= op == spv::OpDemoteToHelperInvocation;
				}
			}
		};

		// The pixel's program ends at a hole, instead of going on for the pixels beside it. All programs that DXVK
		// makes have a block of their own for that, with nothing else in it.
		void EndAtHoles(const std::vector<Instruction>& all, Words& out)
		{
			for (size_t i = 0; i < all.size(); ++i)
			{
				const bool isAlone = all[i].op == spv::OpDemoteToHelperInvocation && all[i - 1].op == spv::OpLabel &&
									 all[i + 1].op == spv::OpBranch;
				if (isAlone)
				{
					Add(out, spv::OpKill, {});
					++i; // (nothing comes after it)
				}
				else
				{
					Add(out, all[i]);
				}
			}
		}

		// The program writes the depth that the pixel has anyway: then the chip can't test and write depth and stencil
		// before it knows of the hole.
		void WriteDepth(const std::vector<Instruction>& all, Found found, Words& out)
		{
			uint32_t& bound = out[kBound];
			uint32_t next = bound;
			const bool hasPlace = found.place, hasFour = found.four;
			const uint32_t depth = next++, toDepth = next++, toPlace = next++, placeRead = next++, depthRead = next++;
			found.place = hasPlace ? found.place : next++;
			found.four = hasFour ? found.four : next++;
			bound = next;

			bool isDecorated = false, isDeclared = false, isInMain = false, isWritten = false;
			for (const Instruction& instruction : all)
			{
				const auto& [op, is, count] = instruction;
				if (op == spv::OpEntryPoint)
				{
					const size_t start = out.size();
					Add(out, instruction); // (which ends with all that comes in and goes out)
					out.push_back(depth);
					if (!hasPlace)
					{
						out.push_back(found.place);
					}
					out[start] = uint32_t(out.size() - start) << 16 | op;
					continue;
				}
				if (op == spv::OpDecorate && !isDecorated)
				{
					isDecorated = true;
					Add(out, spv::OpDecorate, {depth, spv::DecorationBuiltIn, spv::BuiltInFragDepth});
					if (!hasPlace)
					{
						Add(out, spv::OpDecorate, {found.place, spv::DecorationBuiltIn, spv::BuiltInFragCoord});
					}
				}
				if (op == spv::OpFunction)
				{
					if (!isDeclared)
					{
						isDeclared = true;
						if (!hasFour)
						{
							Add(out, spv::OpTypeVector, {found.four, found.number, 4});
						}
						Add(out, spv::OpTypePointer, {toDepth, spv::StorageClassOutput, found.number});
						Add(out, spv::OpVariable, {toDepth, depth, spv::StorageClassOutput});
						if (!hasPlace)
						{
							Add(out, spv::OpTypePointer, {toPlace, spv::StorageClassInput, found.four});
							Add(out, spv::OpVariable, {toPlace, found.place, spv::StorageClassInput});
						}
					}
					isInMain = is[2] == found.main;
				}
				const bool isStart = op == spv::OpFunction || op == spv::OpLabel || op == spv::OpVariable;
				if (isInMain && !isWritten && !isStart)
				{
					isWritten = true;
					Add(out, spv::OpLoad, {found.four, placeRead, found.place});
					Add(out, spv::OpCompositeExtract, {found.number, depthRead, placeRead, 2});
					Add(out, spv::OpStore, {depth, depthRead});
				}
				Add(out, instruction);
				if (op == spv::OpExecutionMode && is[2] == spv::ExecutionModeOriginUpperLeft)
				{
					Add(out, spv::OpExecutionMode, {found.main, spv::ExecutionModeDepthReplacing});
				}
			}
		}

		// Empty when nothing has to change.
		Words CutAnotherWay(const uint32_t* code, size_t words)
		{
			const std::vector<Instruction> all = Read(code, words);
			const Found found(all);
			if (!found.main || !found.hasHoles)
			{
				return {};
			}
			Words out(code, code + kHeaderWords);
			if (g_missing.endsAtHoles)
			{
				EndAtHoles(all, out);
			}
			if (g_missing.depthOfHoles && !found.writesDepth && found.number)
			{
				const Words before = g_missing.endsAtHoles ? out : Words(code, code + words);
				out.assign(before.begin(), before.begin() + kHeaderWords);
				WriteDepth(Read(before.data(), before.size()), found, out);
			}
			return out.size() > kHeaderWords ? out : Words();
		}

		PFN_vkCreateGraphicsPipelines s_createGraphicsPipelines;

		VkResult VKAPI_CALL CreateGraphicsPipelines(VkDevice device, VkPipelineCache cache, uint32_t count,
			const VkGraphicsPipelineCreateInfo* infos, const VkAllocationCallbacks* callbacks, VkPipeline* out)
		{
			struct Own
			{
				std::vector<VkPipelineShaderStageCreateInfo> stages;
				VkShaderModuleCreateInfo program;
				Words code;
			};

			std::vector<VkGraphicsPipelineCreateInfo> pipelines(infos, infos + count);
			std::vector<Own> owns(count);
			for (uint32_t i = 0; i < count; ++i)
			{
				Own& own = owns[i];
				own.stages.assign(pipelines[i].pStages, pipelines[i].pStages + pipelines[i].stageCount);
				for (VkPipelineShaderStageCreateInfo& stage : own.stages)
				{
					// (DXVK hangs the program on the stage itself, as the first thing)
					const auto* const program = static_cast<const VkShaderModuleCreateInfo*>(stage.pNext);
					if (stage.stage != VK_SHADER_STAGE_FRAGMENT_BIT || !program ||
						program->sType != VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO)
					{
						continue;
					}
					own.code = CutAnotherWay(program->pCode, program->codeSize / sizeof(uint32_t));
					if (!own.code.empty())
					{
						own.program = *program;
						own.program.pCode = own.code.data();
						own.program.codeSize = own.code.size() * sizeof(uint32_t);
						stage.pNext = &own.program;
					}
				}
				pipelines[i].pStages = own.stages.data();
			}
			return s_createGraphicsPipelines(device, cache, count, pipelines.data(), callbacks, out);
		}
	} // namespace

	PFN_vkVoidFunction HolesProc(const char* name, PFN_vkVoidFunction given)
	{
		if (!given || std::strcmp(name, "vkCreateGraphicsPipelines") ||
			(!g_missing.endsAtHoles && !g_missing.depthOfHoles))
		{
			return given;
		}
		s_createGraphicsPipelines = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(given);
		return AsProc(CreateGraphicsPipelines);
	}
} // namespace dxvk::vkcompat
