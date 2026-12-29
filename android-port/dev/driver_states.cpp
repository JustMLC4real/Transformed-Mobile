// Asks a driver for draws with settings that change in every way that Vulkan allows, and tells what was asked. What the
// driver told the chip comes from the imitated chip; dev/driver_states.py compares the two. Nothing has to be drawn.
//
// usage: driver_states <driver.so> <seed> <draws> [the names of the settings that may change while drawing]
//
// STATES_AGAIN=1   sets everything again after each other pipeline, which is what helps against a driver that forgets
// STATES_MASK=1    gives a pipeline whose stencil mask changes one of 0xff, never 0
// STATES_GROUPS=1  lets settings only change together with the others of their kind, as DXVK does: those of the sides,
// of
//                  the depth and of the stencil
// STATES_ALL=1     lets all the named settings change in every pipeline, as JustVK does
// STATES_WHOLE=1   sets a whole group as soon as one of it changes, and where a test is off gives values that do
// nothing,
//                  as DXVK does; 2: all groups, as DXVK does for a driver that forgets
//
// Each draw has a scissor of its own width, by which it is found back. After them comes each once more in the plainest
// way, with a pipeline that has all its settings fixed: the driver should tell the chip the same.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>
#include <vulkan/vulkan.h>

namespace
{
	const uint32_t kVertexCode[] = {
#include "driver_states.vert.inc"
	};
	const uint32_t kPixelCode[] = {
#include "driver_states.frag.inc"
	};
	const uint32_t kPixelCodeWithHoles[] = {
	// (it leaves pixels out)
#include "driver_states.holes.inc"
	};

	// ---- Android's own structures for a driver (hardware.h and hwvulkan.h)

	struct Module;

	struct Device
	{
		uint32_t tag, version;
		Module* module;
		uint64_t reserved[12];
		int (*close)(Device*);
		PFN_vkEnumerateInstanceExtensionProperties enumerateExtensions;
		PFN_vkCreateInstance createInstance;
		PFN_vkGetInstanceProcAddr getProc;
	};

	struct Module
	{
		uint32_t tag;
		uint16_t version, interfaceVersion;
		const char *id, *name, *author;

		struct
		{
			int (*open)(const Module*, const char* id, Device**);
		}* methods;
	};

	Device* s_driver;
	VkInstance s_instance;
	VkDevice s_device;
	std::mt19937 s_random;

	template <class Function>
	Function Get(const char* name)
	{
		return reinterpret_cast<Function>(s_driver->getProc(s_instance, name));
	}

#define VK(name) Get<PFN_##name>(#name)

	void Check(VkResult result, const char* what)
	{
		if (result != VK_SUCCESS)
		{
			printf("FAILED %s: %d\n", what, result);
			exit(1);
		}
	}

	uint32_t Below(uint32_t count)
	{
		return s_random() % count;
	}

	bool Chance(uint32_t oneIn)
	{
		return Below(oneIn) == 0;
	}

	// ---- the settings

	enum Setting
	{
		kCull,
		kFrontFace,
		kDepthTest,
		kDepthWrite,
		kDepthCompare,
		kStencilTest,
		kStencilOp, // compare, fail, depth fail, pass
		kReadMask,
		kWriteMask,
		kReference,
		kBias,
		kSettings
	};

	const char* const kNames[kSettings] = {"cull", "front", "depthtest", "depthwrite", "depthcompare", "stenciltest",
		"stencilop", "readmask", "writemask", "reference", "bias"};
	const VkDynamicState kDynamic[kSettings] = {VK_DYNAMIC_STATE_CULL_MODE_EXT, VK_DYNAMIC_STATE_FRONT_FACE_EXT,
		VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE_EXT, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE_EXT,
		VK_DYNAMIC_STATE_DEPTH_COMPARE_OP_EXT, VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE_EXT,
		VK_DYNAMIC_STATE_STENCIL_OP_EXT, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
		VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_DEPTH_BIAS};

	bool IsOfExtension(int setting)
	{
		return setting <= kStencilOp;
	}

	const int kGroupOf[kSettings] = {0, 0, 1, 1, 1, 2, 2, 2, 2, 2, 3};

	struct Settings
	{
		uint32_t of[kSettings];
	};

	// The value that does nothing, for a test that is off
	uint32_t Harmless(int setting, const Settings& settings)
	{
		const uint32_t kAlwaysAndKeep = VK_COMPARE_OP_ALWAYS;
		const bool isOff = (kGroupOf[setting] == 1 && !settings.of[kDepthTest]) ||
						   (kGroupOf[setting] == 2 && !settings.of[kStencilTest]);
		return !isOff || setting == kReference ? settings.of[setting]
			   : setting == kDepthCompare      ? uint32_t(VK_COMPARE_OP_ALWAYS)
			   : setting == kStencilOp         ? kAlwaysAndKeep
											   : 0;
	}

	uint32_t Pick(int setting)
	{
		const uint32_t kMasks[] = {0, 0xff, 1, 0x80, 0x0f};
		switch (setting)
		{
		case kCull:
			return Below(3); // (never both sides: a driver may leave such a draw out)
		case kDepthCompare:
			return 1 + Below(7); // (nor one that never passes)
		case kStencilOp:
			return (1 + Below(7)) | Below(8) << 4 | Below(8) << 8 | Below(8) << 12;
		case kReadMask:
		case kWriteMask:
			return kMasks[Below(5)];
		case kReference:
			return kMasks[1 + Below(4)];
		case kBias:
			return Below(3);
		case kStencilTest:
			return !Chance(4);
		default:
			return Below(2);
		}
	}

	void Say(const char* what, uint32_t number, const Settings& settings)
	{
		printf("%s %u", what, number);
		for (int i = 0; i < kSettings; ++i)
		{
			printf(" %s=%#x", kNames[i], settings.of[i]);
		}
		printf("\n");
	}

	void Set(VkCommandBuffer commands, int setting, uint32_t value)
	{
		const VkStencilFaceFlags kBoth = VK_STENCIL_FACE_FRONT_AND_BACK;
		switch (setting)
		{
		case kCull:
			return VK(vkCmdSetCullModeEXT)(commands, value);
		case kFrontFace:
			return VK(vkCmdSetFrontFaceEXT)(commands, VkFrontFace(value));
		case kDepthTest:
			return VK(vkCmdSetDepthTestEnableEXT)(commands, value);
		case kDepthWrite:
			return VK(vkCmdSetDepthWriteEnableEXT)(commands, value);
		case kDepthCompare:
			return VK(vkCmdSetDepthCompareOpEXT)(commands, VkCompareOp(value));
		case kStencilTest:
			return VK(vkCmdSetStencilTestEnableEXT)(commands, value);
		case kStencilOp:
			return VK(vkCmdSetStencilOpEXT)(commands, kBoth, VkStencilOp(value >> 4 & 15),
				VkStencilOp(value >> 12 & 15), VkStencilOp(value >> 8 & 15), VkCompareOp(value & 15));
		case kReadMask:
			return VK(vkCmdSetStencilCompareMask)(commands, kBoth, value);
		case kWriteMask:
			return VK(vkCmdSetStencilWriteMask)(commands, kBoth, value);
		case kReference:
			return VK(vkCmdSetStencilReference)(commands, kBoth, value);
		case kBias:
			return VK(vkCmdSetDepthBias)(commands, float(value * 16), 0, float(value));
		}
	}

	// ---- what a draw needs

	uint32_t MemoryOf(VkPhysicalDevice chip, uint32_t allowed)
	{
		VkPhysicalDeviceMemoryProperties all;
		VK(vkGetPhysicalDeviceMemoryProperties)(chip, &all);
		uint32_t kind = 0;
		while (!(allowed >> kind & 1))
		{
			++kind;
		}
		return kind;
	}

	const uint32_t kWidth = 1024, kHeight = 64;

	VkImageView MakePicture(VkPhysicalDevice chip, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect)
	{
		VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		info.imageType = VK_IMAGE_TYPE_2D;
		info.format = format;
		info.extent = {kWidth, kHeight, 1};
		info.mipLevels = info.arrayLayers = 1;
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.usage = usage;
		VkImage image;
		Check(VK(vkCreateImage)(s_device, &info, nullptr, &image), "an image");
		VkMemoryRequirements needs;
		VK(vkGetImageMemoryRequirements)(s_device, image, &needs);
		VkMemoryAllocateInfo memoryInfo = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		memoryInfo.allocationSize = needs.size;
		memoryInfo.memoryTypeIndex = MemoryOf(chip, needs.memoryTypeBits);
		VkDeviceMemory memory;
		Check(VK(vkAllocateMemory)(s_device, &memoryInfo, nullptr, &memory), "memory");
		Check(VK(vkBindImageMemory)(s_device, image, memory, 0), "binding");
		VkImageViewCreateInfo viewInfo = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		viewInfo.image = image;
		viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		viewInfo.format = format;
		viewInfo.subresourceRange = {aspect, 0, 1, 0, 1};
		VkImageView view;
		Check(VK(vkCreateImageView)(s_device, &viewInfo, nullptr, &view), "a view");
		return view;
	}

	VkFormat DepthFormat(VkPhysicalDevice chip)
	{
		VkFormatProperties known;
		VK(vkGetPhysicalDeviceFormatProperties)(chip, VK_FORMAT_D24_UNORM_S8_UINT, &known);
		return known.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT
				   ? VK_FORMAT_D24_UNORM_S8_UINT
				   : VK_FORMAT_D32_SFLOAT_S8_UINT;
	}

	VkRenderPass MakePass(VkFormat depthFormat)
	{
		VkAttachmentDescription pictures[2] = {};
		const VkImageLayout kLayouts[] = {
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
		for (int i = 0; i < 2; ++i)
		{
			pictures[i].format = i ? depthFormat : VK_FORMAT_R8G8B8A8_UNORM;
			pictures[i].samples = VK_SAMPLE_COUNT_1_BIT;
			pictures[i].loadOp = pictures[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
			pictures[i].storeOp = pictures[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
			pictures[i].finalLayout = kLayouts[i];
		}
		const VkAttachmentReference colour = {0, kLayouts[0]}, depth = {1, kLayouts[1]};
		VkSubpassDescription part = {};
		part.colorAttachmentCount = 1;
		part.pColorAttachments = &colour;
		part.pDepthStencilAttachment = &depth;
		VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
		info.attachmentCount = 2;
		info.pAttachments = pictures;
		info.subpassCount = 1;
		info.pSubpasses = &part;
		VkRenderPass pass;
		Check(VK(vkCreateRenderPass)(s_device, &info, nullptr, &pass), "a render pass");
		return pass;
	}

	VkShaderModule MakeModule(const uint32_t* code, size_t size)
	{
		VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		info.codeSize = size;
		info.pCode = code;
		VkShaderModule module;
		Check(VK(vkCreateShaderModule)(s_device, &info, nullptr, &module), "a program");
		return module;
	}

	struct Pipeline
	{
		VkPipeline it;
		Settings own;
		std::set<int> dynamic;
		bool hasHoles;
	};

	Pipeline MakePipeline(VkRenderPass pass, VkPipelineLayout layout, const Settings& settings,
		const std::set<int>& mayChange, bool hasHoles)
	{
		static const VkShaderModule s_vertex = MakeModule(kVertexCode, sizeof kVertexCode);
		static const VkShaderModule s_pixel = MakeModule(kPixelCode, sizeof kPixelCode);
		static const VkShaderModule s_withHoles = MakeModule(kPixelCodeWithHoles, sizeof kPixelCodeWithHoles);
		Pipeline made = {VK_NULL_HANDLE, settings, mayChange, hasHoles};
		std::vector<VkDynamicState> dynamic = {VK_DYNAMIC_STATE_SCISSOR};
		for (const int setting : mayChange)
		{
			dynamic.push_back(kDynamic[setting]);
		}
		const uint32_t* const own = made.own.of;

		VkPipelineShaderStageCreateInfo stages[2] = {};
		for (int i = 0; i < 2; ++i)
		{
			stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
			stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
			stages[i].module = !i ? s_vertex : hasHoles ? s_withHoles : s_pixel;
			stages[i].pName = "main";
		}
		const VkPipelineVertexInputStateCreateInfo vertices = {
			VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineInputAssemblyStateCreateInfo shape = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		shape.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		const VkViewport whole = {0, 0, float(kWidth), float(kHeight), 0, 1};
		VkPipelineViewportStateCreateInfo place = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		place.viewportCount = place.scissorCount = 1;
		place.pViewports = &whole;
		VkPipelineRasterizationStateCreateInfo fill = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		fill.cullMode = own[kCull];
		fill.frontFace = VkFrontFace(own[kFrontFace]);
		fill.depthBiasEnable = VK_TRUE;
		fill.depthBiasConstantFactor = float(own[kBias] * 16);
		fill.depthBiasSlopeFactor = float(own[kBias]);
		fill.lineWidth = 1;
		VkPipelineMultisampleStateCreateInfo samples = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		VkPipelineDepthStencilStateCreateInfo depth = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
		depth.depthTestEnable = own[kDepthTest];
		depth.depthWriteEnable = own[kDepthWrite];
		depth.depthCompareOp = VkCompareOp(own[kDepthCompare]);
		depth.stencilTestEnable = own[kStencilTest];
		const uint32_t operation = own[kStencilOp];
		depth.front = depth.back = {VkStencilOp(operation >> 4 & 15), VkStencilOp(operation >> 12 & 15),
			VkStencilOp(operation >> 8 & 15), VkCompareOp(operation & 15), own[kReadMask], own[kWriteMask],
			own[kReference]};
		VkPipelineColorBlendAttachmentState colour = {};
		colour.colorWriteMask = 15;
		VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		blend.attachmentCount = 1;
		blend.pAttachments = &colour;
		VkPipelineDynamicStateCreateInfo changing = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
		changing.dynamicStateCount = uint32_t(dynamic.size());
		changing.pDynamicStates = dynamic.data();

		VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		info.stageCount = 2;
		info.pStages = stages;
		info.pVertexInputState = &vertices;
		info.pInputAssemblyState = &shape;
		info.pViewportState = &place;
		info.pRasterizationState = &fill;
		info.pMultisampleState = &samples;
		info.pDepthStencilState = &depth;
		info.pColorBlendState = &blend;
		info.pDynamicState = &changing;
		info.layout = layout;
		info.renderPass = pass;
		Check(VK(vkCreateGraphicsPipelines)(s_device, VK_NULL_HANDLE, 1, &info, nullptr, &made.it), "a pipeline");
		return made;
	}

	Pipeline PickPipeline(VkRenderPass pass, VkPipelineLayout layout, const std::vector<int>& mayChange)
	{
		Settings own;
		for (int i = 0; i < kSettings; ++i)
		{
			own.of[i] = Pick(i);
		}
		const bool changes[] = {!Chance(3), !Chance(3), !Chance(3), !Chance(3)};
		static const bool s_isInGroups = getenv("STATES_GROUPS"), s_isInAll = getenv("STATES_ALL");
		std::set<int> dynamic;
		for (const int setting : mayChange)
		{
			if (s_isInAll || (s_isInGroups ? changes[kGroupOf[setting]] : !Chance(3)))
			{
				dynamic.insert(setting);
			}
		}
		// The value in a pipeline doesn't count for what changes while drawing. Some drivers look at it all the same,
		// and a mask of 0 is what they are misled by.
		if (dynamic.count(kWriteMask) && Chance(2))
		{
			own.of[kWriteMask] = 0;
		}
		if (dynamic.count(kWriteMask) && getenv("STATES_MASK"))
		{
			own.of[kWriteMask] = 0xff;
		}
		return MakePipeline(pass, layout, own, dynamic, Chance(2));
	}

	// ---- the start

	void Load(const char* driver)
	{
		if (const char* const others = getenv("SASRT_CHIP"))
		{
			std::istringstream list(others);
			for (std::string file; std::getline(list, file, ':');)
			{
				if (!dlopen(file.c_str(), RTLD_NOW | RTLD_GLOBAL))
				{
					printf("%s\n", dlerror());
				}
			}
		}
		void* const library = dlopen(driver, RTLD_NOW);
		Module* const module = library ? static_cast<Module*>(dlsym(library, "HMI")) : nullptr;
		if (!module || module->methods->open(module, "vk0", &s_driver) != 0)
		{
			printf("FAILED the driver: %s\n", library ? "it doesn't open" : dlerror());
			exit(1);
		}
	}

	VkPhysicalDevice Start()
	{
		VkApplicationInfo application = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
		application.pApplicationName = application.pEngineName = "states";
		uint32_t newest = VK_API_VERSION_1_0;
		if (const auto ask = Get<PFN_vkEnumerateInstanceVersion>("vkEnumerateInstanceVersion"))
		{
			ask(&newest);
		}
		application.apiVersion = std::clamp(newest, VK_API_VERSION_1_1, VK_API_VERSION_1_3);
		VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
		info.pApplicationInfo = &application;
		Check(s_driver->createInstance(&info, nullptr, &s_instance), "an instance");
		uint32_t count = 1;
		VkPhysicalDevice chip;
		VK(vkEnumeratePhysicalDevices)(s_instance, &count, &chip);
		VkPhysicalDeviceProperties about;
		VK(vkGetPhysicalDeviceProperties)(chip, &about);
		printf("CHIP %s, driver %u.%u.%u\n", about.deviceName, VK_VERSION_MAJOR(about.driverVersion),
			VK_VERSION_MINOR(about.driverVersion), VK_VERSION_PATCH(about.driverVersion));
		return chip;
	}

	bool HasExtension(VkPhysicalDevice chip, const char* name)
	{
		uint32_t count = 0;
		VK(vkEnumerateDeviceExtensionProperties)(chip, nullptr, &count, nullptr);
		std::vector<VkExtensionProperties> all(count);
		VK(vkEnumerateDeviceExtensionProperties)(chip, nullptr, &count, all.data());
		return std::any_of(all.begin(), all.end(), [&](const auto& one) { return !strcmp(one.extensionName, name); });
	}

	void MakeDevice(VkPhysicalDevice chip, bool hasMore)
	{
		const float kPriority = 1;
		VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
		queue.queueCount = 1;
		queue.pQueuePriorities = &kPriority;
		VkPhysicalDeviceExtendedDynamicStateFeaturesEXT more = {
			VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT, nullptr, VK_TRUE};
		const char* const kExtension = VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME;
		VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
		info.queueCreateInfoCount = 1;
		info.pQueueCreateInfos = &queue;
		if (hasMore)
		{
			info.pNext = &more;
			info.enabledExtensionCount = 1;
			info.ppEnabledExtensionNames = &kExtension;
		}
		Check(VK(vkCreateDevice)(chip, &info, nullptr, &s_device), "a device");
	}
} // namespace

int main(int count, char** words)
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	Load(words[1]);
	s_random.seed(unsigned(atoi(words[2])));
	const uint32_t draws = uint32_t(atoi(words[3]));
	const VkPhysicalDevice chip = Start();
	const bool hasMore = HasExtension(chip, VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME);
	MakeDevice(chip, hasMore);
	std::vector<int> mayChange;
	for (int i = 0; i < kSettings; ++i)
	{
		const bool isAsked = count == 4 || std::any_of(words + 4, words + count,
											   [&](const char* word) { return !strcmp(word, kNames[i]); });
		if (isAsked && (hasMore || !IsOfExtension(i)))
		{
			mayChange.push_back(i);
		}
	}
	printf("MAY CHANGE %zu, extended %d\n", mayChange.size(), hasMore);

	const VkFormat depthFormat = DepthFormat(chip);
	const VkRenderPass pass = MakePass(depthFormat);
	const VkImageView views[] = {
		MakePicture(chip, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT),
		MakePicture(chip, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
			VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)};
	VkFramebufferCreateInfo frameInfo = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
	frameInfo.renderPass = pass;
	frameInfo.attachmentCount = 2;
	frameInfo.pAttachments = views;
	frameInfo.width = kWidth;
	frameInfo.height = kHeight;
	frameInfo.layers = 1;
	VkFramebuffer frame;
	Check(VK(vkCreateFramebuffer)(s_device, &frameInfo, nullptr, &frame), "a framebuffer");
	const VkPipelineLayoutCreateInfo layoutInfo = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	VkPipelineLayout layout;
	Check(VK(vkCreatePipelineLayout)(s_device, &layoutInfo, nullptr, &layout), "a layout");
	const uint32_t kPipelines = 32;
	std::vector<Pipeline> pipelines;
	for (uint32_t i = 0; i < kPipelines; ++i)
	{
		pipelines.push_back(PickPipeline(pass, layout, mayChange));
	}

	VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
	VkCommandPool pool;
	Check(VK(vkCreateCommandPool)(s_device, &poolInfo, nullptr, &pool), "a pool");
	VkCommandBufferAllocateInfo commandsInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
	commandsInfo.commandPool = pool;
	commandsInfo.commandBufferCount = 1;
	VkCommandBuffer commands;
	Check(VK(vkAllocateCommandBuffers)(s_device, &commandsInfo, &commands), "commands");
	const VkCommandBufferBeginInfo beginInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	Check(VK(vkBeginCommandBuffer)(commands, &beginInfo), "the beginning");
	const VkClearValue clear[2] = {};
	VkRenderPassBeginInfo passInfo = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
	passInfo.renderPass = pass;
	passInfo.framebuffer = frame;
	passInfo.renderArea.extent = {kWidth, kHeight};
	passInfo.clearValueCount = 2;
	passInfo.pClearValues = clear;
	VK(vkCmdBeginRenderPass)(commands, &passInfo, VK_SUBPASS_CONTENTS_INLINE);

	// What was set while drawing counts until a pipeline is bound that has its own value for it
	const bool isAgain = getenv("STATES_AGAIN"), isWhole = getenv("STATES_WHOLE");
	const bool isAllAtOnce = isWhole && atoi(getenv("STATES_WHOLE")) == 2;
	Settings now = {};
	bool isKnown[kSettings] = {};
	const Pipeline* bound = nullptr;
	const auto drawAt = [&](uint32_t width)
	{
		const VkRect2D scissor = {{0, 0}, {width, kHeight}};
		VK(vkCmdSetScissor)(commands, 0, 1, &scissor);
		VK(vkCmdDraw)(commands, 3, 1, 0, 0);
	};
	std::vector<Pipeline> plain;
	for (uint32_t draw = 1; draw <= draws; ++draw)
	{
		bool isOther = false;
		if (!bound || !Chance(3))
		{
			const Pipeline* const next = &pipelines[Below(kPipelines)];
			if (next != bound)
			{
				bound = next;
				isOther = true;
				VK(vkCmdBindPipeline)(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bound->it);
				printf("BIND %u %td\n", draw, bound - pipelines.data());
			}
		}
		Settings wanted = bound->own;
		bool isTouched[4] = {isOther, isOther, isOther, isOther};
		for (int i = 0; i < kSettings; ++i)
		{
			if (!bound->dynamic.count(i))
			{
				isKnown[i] = false;
				continue;
			}
			if (isKnown[i] && isOther && isAgain)
			{
				Set(commands, i, now.of[i]);
			}
			if (!isKnown[i] || Chance(4))
			{
				now.of[i] = Pick(i);
				isKnown[i] = isTouched[kGroupOf[i]] = true;
				Set(commands, i, now.of[i]);
				printf("SET %u %s=%#x\n", draw, kNames[i], now.of[i]);
			}
			wanted.of[i] = now.of[i];
		}
		const bool isAnyTouched = std::any_of(std::begin(isTouched), std::end(isTouched), [](bool is) { return is; });
		for (const int i : bound->dynamic)
		{
			if (isWhole && (isAllAtOnce ? isAnyTouched : isTouched[kGroupOf[i]]))
			{
				Set(commands, i, Harmless(i, wanted));
			}
		}
		drawAt(draw);
		Say("WANT", draw, wanted);
		plain.push_back(MakePipeline(pass, layout, wanted, {}, bound->hasHoles));
	}
	for (uint32_t draw = 1; draw <= draws; ++draw)
	{
		VK(vkCmdBindPipeline)(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, plain[draw - 1].it);
		drawAt(draws + draw);
	}
	VK(vkCmdEndRenderPass)(commands);
	Check(VK(vkEndCommandBuffer)(commands), "the end");
	for (size_t i = 0; i < pipelines.size(); ++i)
	{
		Say("PIPELINE", uint32_t(i), pipelines[i].own);
		printf("CHANGES %zu%s", i, pipelines[i].hasHoles ? " (holes)" : "");
		for (const int setting : pipelines[i].dynamic)
		{
			printf(" %s", kNames[setting]);
		}
		printf("\n");
	}

	VkQueue queue;
	VK(vkGetDeviceQueue)(s_device, 0, 0, &queue);
	VkSubmitInfo work = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
	work.commandBufferCount = 1;
	work.pCommandBuffers = &commands;
	Check(VK(vkQueueSubmit)(queue, 1, &work, VK_NULL_HANDLE), "the work");
	VK(vkQueueWaitIdle)(queue);
	printf("DONE\n");
	_exit(0);
}
