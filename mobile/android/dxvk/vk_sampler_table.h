// DXVK has one table of all samplers, which it writes to while the chip uses it, and programs look up a number in it.
// Chips without descriptorIndexing, such as a Mali-G52, get each sampler in a slot of its own instead.
#pragma once
#include "vulkan/vulkan.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <vector>

namespace dxvk::vkcompat
{
	// A slot goes with a place in the push data, where the number of the sampler is: one for each two bytes.
	constexpr uint32_t kSamplerSlots = 32;
	constexpr uint32_t kBytesInSlot = sizeof(uint16_t);

	// The sets with samplers. A set is never written to again and nothing is taken away before the end, as draws that
	// are under way may still use it. The game has a few dozen samplers, in a few hundred combinations at most.
	class SamplerTable
	{
	public:
		void Start(VkDevice device, const std::function<PFN_vkVoidFunction(const char*)>& get,
			VkDescriptorSetLayout layout);
		void Stop();

		// A new sampler and its number.
		void Add(uint32_t index, VkSampler sampler);

		// The set for a pipeline of this layout and the numbers in its push data. None when there is no sampler yet, or
		// no room for another set.
		VkDescriptorSet SetOf(VkPipelineLayout layout, const void* pushData, size_t size);

	private:
		using SamplersInSlots = std::array<VkSampler, kSamplerSlots>;

		VkDescriptorSet MakeSet(const SamplersInSlots& samplers);

		VkDevice m_device = VK_NULL_HANDLE;
		VkDescriptorSetLayout m_layout = VK_NULL_HANDLE;
		PFN_vkCreateDescriptorPool m_createPool = nullptr;
		PFN_vkDestroyDescriptorPool m_destroyPool = nullptr;
		PFN_vkAllocateDescriptorSets m_allocateSets = nullptr;
		PFN_vkUpdateDescriptorSets m_updateSets = nullptr;
		PFN_vkDestroySampler m_destroySampler = nullptr;

		std::mutex m_mutex;
		std::vector<VkDescriptorPool> m_pools;
		uint32_t m_setsLeft = 0; // in the last pool
		std::vector<VkSampler> m_byNumber;
		std::vector<VkSampler> m_all;
		std::map<SamplersInSlots, VkDescriptorSet> m_sets;
	};

	// The same program with the samplers it uses in slots, and which slots those are (a bit for each). Empty when it
	// has no table of samplers.
	struct ProgramWithSlots
	{
		std::vector<uint32_t> code;
		uint32_t slots = 0;
	};
	ProgramWithSlots withSamplerSlots(const uint32_t* code, size_t words);

	// A pipeline of this layout has a program that uses these slots.
	void noteSamplerSlots(VkPipelineLayout layout, uint32_t slots);
} // namespace dxvk::vkcompat
