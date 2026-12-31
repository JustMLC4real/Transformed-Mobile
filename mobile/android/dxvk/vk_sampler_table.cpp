#include "vk_sampler_table.h"
#include "spirv/unified1/spirv.hpp"
#include "util/log/log.h"
#include <cstring>
#include <initializer_list>
#include <type_traits>
#include <unordered_map>

namespace dxvk::vkcompat
{
	void SamplerTable::Start(
		VkDevice device, const std::function<PFN_vkVoidFunction(const char*)>& get, VkDescriptorSetLayout layout)
	{
		m_device = device;
		m_layout = layout;
		const auto load = [&](auto& function, const char* name)
		{
			function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(get(name));
		};
		load(m_createPool, "vkCreateDescriptorPool");
		load(m_destroyPool, "vkDestroyDescriptorPool");
		load(m_allocateSets, "vkAllocateDescriptorSets");
		load(m_updateSets, "vkUpdateDescriptorSets");
		load(m_destroySampler, "vkDestroySampler");
	}

	void SamplerTable::Stop()
	{
		for (const VkDescriptorPool pool : m_pools)
		{
			m_destroyPool(m_device, pool, nullptr);
		}
		for (const VkSampler sampler : m_all)
		{
			m_destroySampler(m_device, sampler, nullptr);
		}
		m_pools.clear();
		m_all.clear();
		m_sets.clear();
	}

	void SamplerTable::Add(uint32_t index, VkSampler sampler)
	{
		std::lock_guard lock(m_mutex);
		m_all.push_back(sampler);
		if (index >= m_byNumber.size())
		{
			m_byNumber.resize(index + 1);
		}
		m_byNumber[index] = sampler;
	}

	VkDescriptorSet SamplerTable::MakeSet(const SamplersInSlots& samplers)
	{
		constexpr uint32_t kSetsInPool = 64;
		if (!m_setsLeft)
		{
			const VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_SAMPLER, kSetsInPool * kSamplerSlots};
			VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
			info.maxSets = kSetsInPool;
			info.poolSizeCount = 1;
			info.pPoolSizes = &size;
			VkDescriptorPool pool = VK_NULL_HANDLE;
			if (m_createPool(m_device, &info, nullptr, &pool) != VK_SUCCESS)
			{
				return VK_NULL_HANDLE;
			}
			m_pools.push_back(pool);
			m_setsLeft = kSetsInPool;
		}
		VkDescriptorSetAllocateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		info.descriptorPool = m_pools.back();
		info.descriptorSetCount = 1;
		info.pSetLayouts = &m_layout;
		VkDescriptorSet set = VK_NULL_HANDLE;
		if (m_allocateSets(m_device, &info, &set) != VK_SUCCESS)
		{
			return VK_NULL_HANDLE;
		}
		m_setsLeft--;

		std::array<VkDescriptorImageInfo, kSamplerSlots> infos = {};
		std::array<VkWriteDescriptorSet, kSamplerSlots> writes = {};
		for (uint32_t slot = 0; slot < kSamplerSlots; slot++)
		{
			infos[slot].sampler = samplers[slot];
			writes[slot] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			writes[slot].dstSet = set;
			writes[slot].dstBinding = slot;
			writes[slot].descriptorCount = 1;
			writes[slot].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
			writes[slot].pImageInfo = &infos[slot];
		}
		m_updateSets(m_device, kSamplerSlots, writes.data(), 0, nullptr);
		return set;
	}

	namespace
	{
		std::mutex s_slotsMutex;
		std::unordered_map<VkPipelineLayout, uint32_t> s_slots;
	} // namespace

	void noteSamplerSlots(VkPipelineLayout layout, uint32_t slots)
	{
		std::lock_guard lock(s_slotsMutex);
		s_slots[layout] |= slots;
	}

	VkDescriptorSet SamplerTable::SetOf(VkPipelineLayout layout, const void* pushData, size_t size)
	{
		uint32_t slots = 0;
		{
			std::lock_guard lock(s_slotsMutex);
			slots = s_slots[layout];
		}
		std::lock_guard lock(m_mutex);
		if (m_all.empty())
		{
			return VK_NULL_HANDLE;
		}
		SamplersInSlots samplers;
		samplers.fill(m_all.front()); // (no slot may be empty)
		for (uint32_t slot = 0; slot < kSamplerSlots && (slot + 1) * kBytesInSlot <= size; slot++)
		{
			if (!(slots >> slot & 1))
			{
				continue;
			}
			uint16_t number = 0;
			std::memcpy(&number, static_cast<const char*>(pushData) + slot * kBytesInSlot, sizeof(number));
			if (number < m_byNumber.size() && m_byNumber[number])
			{
				samplers[slot] = m_byNumber[number];
			}
		}
		const auto [place, isNew] = m_sets.try_emplace(samplers, VkDescriptorSet(VK_NULL_HANDLE));
		if (isNew)
		{
			place->second = MakeSet(samplers);
			if (!place->second)
			{
				Logger::err("No room for another set of samplers");
			}
		}
		return place->second;
	}

	// ---- the programs

	namespace
	{
		using Ids = std::unordered_map<uint32_t, uint32_t>;

		// Calls act(op, words, count) for each instruction.
		template <class Act>
		void ForEach(const uint32_t* code, size_t words, const Act& act)
		{
			constexpr size_t kHeaderWords = 5;
			for (size_t at = kHeaderWords; at < words && code[at] >> 16; at += code[at] >> 16)
			{
				act(spv::Op(code[at] & 0xFFFF), code + at, code[at] >> 16);
			}
		}

		uint32_t Find(const Ids& ids, uint32_t id)
		{
			const auto found = ids.find(id);
			return found != ids.end() ? found->second : 0;
		}

		// What a program says about its table of samplers.
		struct Table
		{
			uint32_t samplerType = 0, type = 0, pointerType = 0, variable = 0;
			uint32_t pointerToOne = 0;
			Ids slotOf; // of each pointer into the table: its slot
			bool isClear = true;

			// How a program comes by the number of a sampler: it loads a member of the push data, takes 16 bits out of
			// it when two numbers are in one, and makes it as wide as it needs.
			struct Number
			{
				Ids widened, loaded, member; // what each comes from; of a member: its place in bytes, plus one
				std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> bits; // and from which bit on

				// The place in bytes, plus one. Zero when it comes from something else.
				uint32_t Place(uint32_t id) const
				{
					constexpr uint32_t kBitsInByte = 8;
					while (const uint32_t from = Find(widened, id))
					{
						id = from;
					}
					uint32_t bytes = 0;
					if (const auto part = bits.find(id); part != bits.end())
					{
						id = part->second.first;
						bytes = part->second.second / kBitsInByte;
					}
					const uint32_t place = Find(member, Find(loaded, id));
					return place ? place + bytes : 0;
				}
			};

			Table(const uint32_t* code, size_t words)
			{
				Number number;
				Ids constants, pushStruct, structOf;
				std::map<std::pair<uint32_t, uint32_t>, uint32_t> offsets; // of a struct and the number of a member
				ForEach(code, words,
					[&](spv::Op op, const uint32_t* is, uint32_t count)
					{
						if (op == spv::OpTypeSampler)
						{
							samplerType = is[1];
						}
						else if (op == spv::OpTypeRuntimeArray && samplerType && is[2] == samplerType)
						{
							type = is[1];
						}
						else if (op == spv::OpMemberDecorate && is[3] == spv::DecorationOffset)
						{
							offsets[{is[1], is[2]}] = is[4];
						}
						else if (op == spv::OpTypePointer && is[2] == spv::StorageClassPushConstant)
						{
							structOf[is[1]] = is[3];
						}
						else if (op == spv::OpTypePointer && type && is[3] == type)
						{
							pointerType = is[1];
						}
						else if (op == spv::OpVariable && pointerType && is[1] == pointerType)
						{
							variable = is[2];
						}
						else if (op == spv::OpVariable && is[3] == spv::StorageClassPushConstant)
						{
							pushStruct[is[2]] = structOf[is[1]];
						}
						else if (op == spv::OpConstant && count == 4)
						{
							constants[is[2]] = is[3];
						}
						else if (op == spv::OpUConvert)
						{
							number.widened[is[2]] = is[3];
						}
						else if (op == spv::OpBitFieldUExtract)
						{
							number.bits[is[2]] = {is[3], Find(constants, is[4])};
						}
						else if (op == spv::OpLoad)
						{
							number.loaded[is[2]] = is[3];
						}
						else if (op == spv::OpAccessChain || op == spv::OpInBoundsAccessChain)
						{
							const uint32_t base = is[3];
							if (variable && base == variable)
							{
								pointerToOne = is[1];
								const uint32_t place = number.Place(is[4]);
								const uint32_t slot = (place - 1) / kBytesInSlot;
								isClear = isClear && place && slot < kSamplerSlots;
								slotOf[is[2]] = slot;
							}
							else if (const uint32_t of = Find(pushStruct, base); of && count == 5)
							{
								const auto offset = offsets.find({of, Find(constants, is[4])});
								number.member[is[2]] = offset != offsets.end() ? offset->second + 1 : 0;
							}
						}
					});
			}
		};
	} // namespace

	ProgramWithSlots withSamplerSlots(const uint32_t* code, size_t words)
	{
		constexpr size_t kHeaderWords = 5, kBound = 3; // (the bound: one more than the highest number in use)
		const Table table(code, words);
		if (!table.variable || table.slotOf.empty())
		{
			return {};
		}
		if (!table.isClear)
		{
			Logger::err("NOT AVAILABLE: a program looks up a sampler in another way");
			return {};
		}

		ProgramWithSlots out;
		out.code.assign(code, code + kHeaderWords);
		std::array<uint32_t, kSamplerSlots> variables = {};
		std::vector<uint32_t> used;
		for (const auto& [pointer, slot] : table.slotOf)
		{
			if (!variables[slot])
			{
				variables[slot] = out.code[kBound]++;
				used.push_back(slot);
				out.slots |= 1u << slot;
			}
		}
		const auto add = [&out](spv::Op op, std::initializer_list<uint32_t> values)
		{
			out.code.push_back(uint32_t(values.size() + 1) << 16 | op);
			out.code.insert(out.code.end(), values);
		};
		ForEach(code, words,
			[&](spv::Op op, const uint32_t* is, uint32_t count)
			{
				const bool isAboutTable = (op == spv::OpName || op == spv::OpDecorate) &&
										  (is[1] == table.variable || is[1] == table.type);
				if (isAboutTable && op == spv::OpDecorate && is[2] == spv::DecorationDescriptorSet)
				{
					for (const uint32_t slot : used)
					{
						add(op, {variables[slot], spv::DecorationDescriptorSet, is[3]});
						add(op, {variables[slot], spv::DecorationBinding, slot});
					}
				}
				const bool isTable = (op == spv::OpTypeRuntimeArray && is[1] == table.type) ||
									 (op == spv::OpTypePointer && is[1] == table.pointerType) ||
									 (op == spv::OpVariable && is[2] == table.variable) ||
									 (op == spv::OpCapability && is[1] == spv::CapabilityRuntimeDescriptorArray);
				const bool isPointer =
					(op == spv::OpAccessChain || op == spv::OpInBoundsAccessChain) && is[3] == table.variable;
				if (isAboutTable || isTable || isPointer)
				{
					return;
				}
				const size_t start = out.code.size();
				if (op == spv::OpEntryPoint)
				{
					// lists all that the program uses from outside, after its name
					for (uint32_t i = 0; i < count; i++)
					{
						if (i < 3 || is[i] != table.variable)
						{
							out.code.push_back(is[i]);
							continue;
						}
						for (const uint32_t slot : used)
						{
							out.code.push_back(variables[slot]);
						}
					}
					out.code[start] = uint32_t(out.code.size() - start) << 16 | op;
					return;
				}
				out.code.insert(out.code.end(), is, is + count);
				if (op == spv::OpLoad && table.slotOf.count(is[3]))
				{
					out.code[start + 3] = variables[table.slotOf.at(is[3])];
				}
				else if (op == spv::OpTypePointer && is[1] == table.pointerToOne)
				{
					for (const uint32_t slot : used)
					{
						add(spv::OpVariable, {table.pointerToOne, variables[slot], spv::StorageClassUniformConstant});
					}
				}
			});
		return out;
	}
} // namespace dxvk::vkcompat
