#include "programs.h"
#include "measure.h"
#include "formats.h"
#include "ways.h"
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>

namespace justvk
{
	namespace
	{
		constexpr u64 kSumStart = 14695981039346656037ull, kSumStep = 1099511628211ull;

		u64 SumOf(const void* data, size_t size, u64 sum = kSumStart)
		{
			const u8* const bytes = static_cast<const u8*>(data);
			for (size_t i = 0; i < size; ++i)
			{
				sum = (sum ^ bytes[i]) * kSumStep;
			}
			return sum;
		}
	} // namespace

	// ---- Program

	namespace
	{
		std::vector<std::unique_ptr<Program>> s_programs;
		std::unordered_map<u64, Program*> s_bySum;

		void MakeAwaited(const Program& program);
	} // namespace

	// For testing: adds each of the game's shaders to the file SASRT_KEEPSHADERS, as the number of its words and those
	// (test/metal_shader_test.py).
	static void KeepWords(const u32* words, size_t count)
	{
		static const char* const s_path = getenv("SASRT_KEEPSHADERS");
		if (FILE* const file = s_path ? fopen(s_path, "ab") : nullptr)
		{
			const u32 size = u32(count);
			fwrite(&size, sizeof(size), 1, file);
			fwrite(words, sizeof(u32), count, file);
			fclose(file);
		}
	}

	Program::Program(const u32* words, size_t count, u64 sum)
		: number(u32(s_programs.size())), m_words(words, words + count), m_sum(sum)
	{
		KeepWords(words, count);
		shader::Program program;
		std::string error;
		m_isGood = shader::Parse(words, count, program, error);
		if (!m_isGood)
		{
			Log("NOT AVAILABLE: shader %016llx: %s", (unsigned long long)sum, error.c_str());
			return;
		}
		m_kinds = program.samplers;
		m_places = shader::PlacesOf(program);
		for (int i = 0; i < shader::kSamplers; ++i)
		{
			m_samplers |= u16(program.samplers[i] != shader::TextureKind::kNone) << i;
		}
		m_constants = shader::ConstantsOf(program);
		m_isEmpty = program.instructions.empty();
		for (const shader::Instruction& instruction : program.instructions)
		{
			if (instruction.hasTarget && instruction.target.file == shader::File::kPixelOut)
			{
				m_outputs |= 1 << instruction.target.index;
			}
			m_changesShape |= instruction.op == shader::Op::kTexKill ||
							  (instruction.hasTarget && instruction.target.file == shader::File::kDepthOut);
		}
		for (const shader::Declaration& declaration : program.declarations)
		{
			if (program.stage == shader::Stage::kVertex && declaration.file == shader::File::kInput)
			{
				m_inputs.push_back(declaration.semantic);
			}
		}
	}

	// For testing: writes each program into the folder SASRT_PROGRAMS as the driver gets it (dev/translators.py).
	static void KeepForLooking(const std::vector<u32>& code, shader::Stage stage)
	{
		static const char* const s_folder = getenv("SASRT_PROGRAMS");
		if (!s_folder)
		{
			return;
		}
		char path[512];
		const size_t size = code.size() * sizeof(u32);
		snprintf(path, sizeof(path), "%s/%016llx.%s.spv", s_folder, (unsigned long long)SumOf(code.data(), size),
			stage == shader::Stage::kVertex ? "vert" : "frag");
		if (FILE* const file = fopen(path, "wb"))
		{
			fwrite(code.data(), 1, size, file);
			fclose(file);
		}
	}

	VkShaderModule Program::MakeModule(const shader::Variant& variant) const
	{
		shader::Program program;
		std::string error;
		shader::Settings settings;
		settings.canDemote = g_chip.canDemote && !g_ways.endsAtHoles;
		settings.givesDepth = g_ways.depthOfHoles;
		shader::Parse(m_words.data(), m_words.size(), program, error);
		shader::KeepPreciseWhereItShows(program);
		const shader::Shader made = shader::Translate(program, variant, settings, error);
		if (made.code.empty())
		{
			Log("NOT AVAILABLE: shader %016llx: %s", (unsigned long long)m_sum, error.c_str());
			return VK_NULL_HANDLE;
		}
		KeepForLooking(made.code, program.stage);
		VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		info.codeSize = made.code.size() * sizeof(u32);
		info.pCode = made.code.data();
		VkShaderModule module = VK_NULL_HANDLE;
		Check(vk.CreateShaderModule(g_chip.device, &info, nullptr, &module), "vkCreateShaderModule");
		return module;
	}

	Program* FindProgram(const u32* words)
	{
		const size_t count = shader::CountWords(words);
		const u64 sum = SumOf(words, count * sizeof(u32));
		Program*& program = s_bySum[sum];
		if (!program)
		{
			s_programs.push_back(std::make_unique<Program>(words, count, sum));
			program = s_programs.back().get();
			if (program->IsGood())
			{
				MakeAwaited(*program);
			}
		}
		return program->IsGood() ? program : nullptr;
	}

	const Program& NoPixels()
	{
		static const u32 kWords[] = {0xFFFF0300, 0x0000FFFF}; // (a pixel shader of model 3 that ends at once)
		static const Program* const s_program = FindProgram(kWords);
		return *s_program;
	}

	// ---- layouts

	namespace
	{
		std::vector<VertexLayout> s_layouts;

		VkDescriptorSetLayout MakeSetLayout(const std::vector<VkDescriptorSetLayoutBinding>& bindings)
		{
			VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
			info.bindingCount = u32(bindings.size());
			info.pBindings = bindings.data();
			VkDescriptorSetLayout layout = VK_NULL_HANDLE;
			Check(vk.CreateDescriptorSetLayout(g_chip.device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
			return layout;
		}
	} // namespace

	u16 NumberOf(const VertexLayout& layout)
	{
		const auto found = std::find(s_layouts.begin(), s_layouts.end(), layout);
		const u16 number = u16(found - s_layouts.begin());
		if (found == s_layouts.end())
		{
			s_layouts.push_back(layout);
		}
		return number;
	}

	VkDescriptorSetLayout ConstantsLayout()
	{
		const VkDescriptorType type =
			g_ways.eachConstants ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
		static const VkDescriptorSetLayout s_layout = MakeSetLayout(
			{{0, type, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}, {1, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
		return s_layout;
	}

	VkDescriptorSetLayout TexturesLayout(u32 count)
	{
		static std::array<VkDescriptorSetLayout, shader::kSamplers + 1> s_made{};
		if (!s_made[count])
		{
			std::vector<VkDescriptorSetLayoutBinding> bindings;
			for (u32 i = 0; i < count; ++i)
			{
				bindings.push_back(
					{i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
			}
			s_made[count] = MakeSetLayout(bindings);
		}
		return s_made[count];
	}

	VkPipelineLayout FindLayout(u32 count)
	{
		static std::array<VkPipelineLayout, shader::kSamplers + 1> s_made{};
		if (!s_made[count])
		{
			const VkDescriptorSetLayout sets[] = {ConstantsLayout(), TexturesLayout(count)};
			const VkPushConstantRange numbers = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(shader::PixelNumbers)};
			VkPipelineLayoutCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
			info.setLayoutCount = 2;
			info.pSetLayouts = sets;
			info.pushConstantRangeCount = 1;
			info.pPushConstantRanges = &numbers;
			Check(vk.CreatePipelineLayout(g_chip.device, &info, nullptr, &s_made[count]), "vkCreatePipelineLayout");
		}
		return s_made[count];
	}

	// ---- from Direct3D's numbers to Vulkan's

	namespace
	{
		VkBlendFactor FactorOf(u8 blend, bool isAlpha, bool hasNoAlpha)
		{
			switch (blend)
			{
			case D3DBLEND_ONE:
				return VK_BLEND_FACTOR_ONE;
			case D3DBLEND_SRCCOLOR:
				return VK_BLEND_FACTOR_SRC_COLOR;
			case D3DBLEND_INVSRCCOLOR:
				return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
			case D3DBLEND_SRCALPHA:
			case D3DBLEND_BOTHSRCALPHA:
				return VK_BLEND_FACTOR_SRC_ALPHA;
			case D3DBLEND_INVSRCALPHA:
			case D3DBLEND_BOTHINVSRCALPHA:
				return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
			case D3DBLEND_DESTALPHA:
				return hasNoAlpha ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_DST_ALPHA;
			case D3DBLEND_INVDESTALPHA:
				return hasNoAlpha ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
			case D3DBLEND_DESTCOLOR:
				return VK_BLEND_FACTOR_DST_COLOR;
			case D3DBLEND_INVDESTCOLOR:
				return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
			case D3DBLEND_SRCALPHASAT:
				return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
			case D3DBLEND_BLENDFACTOR:
				return isAlpha ? VK_BLEND_FACTOR_CONSTANT_ALPHA : VK_BLEND_FACTOR_CONSTANT_COLOR;
			case D3DBLEND_INVBLENDFACTOR:
				return isAlpha ? VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
			case D3DBLEND_SRCCOLOR2:
				return VK_BLEND_FACTOR_SRC1_COLOR;
			case D3DBLEND_INVSRCCOLOR2:
				return VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
			default:
				return VK_BLEND_FACTOR_ZERO;
			}
		}

		VkBlendOp OperationOf(u8 operation)
		{
			switch (operation)
			{
			case D3DBLENDOP_SUBTRACT:
				return VK_BLEND_OP_SUBTRACT;
			case D3DBLENDOP_REVSUBTRACT:
				return VK_BLEND_OP_REVERSE_SUBTRACT;
			case D3DBLENDOP_MIN:
				return VK_BLEND_OP_MIN;
			case D3DBLENDOP_MAX:
				return VK_BLEND_OP_MAX;
			default:
				return VK_BLEND_OP_ADD;
			}
		}

		VkCompareOp TestOf(u8 test)
		{
			return test >= D3DCMP_NEVER && test <= D3DCMP_ALWAYS ? VkCompareOp(test - D3DCMP_NEVER)
																 : VK_COMPARE_OP_ALWAYS;
		}

		VkStencilOp StencilOf(u8 operation)
		{
			// (in Direct3D's order, from 1 on)
			static const VkStencilOp kOperations[] = {VK_STENCIL_OP_KEEP, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_REPLACE,
				VK_STENCIL_OP_INCREMENT_AND_CLAMP, VK_STENCIL_OP_DECREMENT_AND_CLAMP, VK_STENCIL_OP_INVERT,
				VK_STENCIL_OP_INCREMENT_AND_WRAP, VK_STENCIL_OP_DECREMENT_AND_WRAP};
			return operation >= 1 && operation <= 8 ? kOperations[operation - 1] : VK_STENCIL_OP_KEEP;
		}

		VkPrimitiveTopology TopologyOf(u8 primitive)
		{
			static const VkPrimitiveTopology kTopologies[] = {VK_PRIMITIVE_TOPOLOGY_POINT_LIST,
				VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
				VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN};
			return primitive >= 1 && primitive <= 6 ? kTopologies[primitive - 1] : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		}

		VkStencilOpState WayOf(const StencilWay& way, u32 writes)
		{
			// (which bits are looked at and written, and what with, is set while drawing)
			return {
				StencilOf(way.fail), StencilOf(way.pass), StencilOf(way.depthFail), TestOf(way.test), 0xFF, writes, 0};
		}
	} // namespace

	// ---- making a pipeline

	namespace
	{
		VkPipelineCache s_cache;

		// How the vertices of a layout come into a shader.
		struct VertexInput
		{
			std::vector<VkVertexInputBindingDescription> streams;
			std::vector<VkVertexInputAttributeDescription> parts;

			VertexInput(const Program& program, const VertexLayout& layout, const PipelineState& state)
			{
				u32 used = 0;
				for (u32 location = 0; location < program.Inputs().size(); ++location)
				{
					const shader::Semantic semantic = program.Inputs()[location];
					const auto part = std::find_if(
						layout.begin(), layout.end(), [&](const VertexPart& p) { return p.semantic == semantic; });
					if (part == layout.end())
					{
						// it isn't there: nothing but zeroes, out of a stream of its own (Painter)
						parts.push_back({location, kStreams, VK_FORMAT_R32G32B32A32_SFLOAT, 0});
						used |= 1 << kStreams;
						continue;
					}
					parts.push_back({location, part->stream, FormatOfVertex(D3DDECLTYPE(part->type)), part->offset});
					used |= 1 << part->stream;
				}
				for (u32 stream = 0; stream < kStreams; ++stream)
				{
					if (used >> stream & 1)
					{
						streams.push_back({stream, state.strides[stream],
							state.instanced >> stream & 1 ? VK_VERTEX_INPUT_RATE_INSTANCE
														  : VK_VERTEX_INPUT_RATE_VERTEX});
					}
				}
				if (used >> kStreams & 1)
				{
					streams.push_back({kStreams, 0, VK_VERTEX_INPUT_RATE_VERTEX});
				}
			}
		};

		VkPipeline Make(const Program& vertex, const Program& pixel, const PipelineState& state,
			const VertexLayout& vertexLayout, const TargetFormats& formats, VkRenderPass pass, VkPipelineLayout layout)
		{
			if (state.variant.blendsTwo && !MayBlendTwo())
			{
				return VK_NULL_HANDLE;
			}
			static std::mutex& s_makerLock = *new std::mutex;
			std::unique_lock<std::mutex> hold(s_makerLock, std::defer_lock);
			if (g_ways.oneMaker)
			{
				hold.lock();
			}
			const VkShaderModule modules[] = {
				vertex.MakeModule({}), pixel.IsEmpty() ? VK_NULL_HANDLE : pixel.MakeModule(state.variant)};
			VkPipelineShaderStageCreateInfo stages[2] = {};
			for (int i = 0; i < 2; ++i)
			{
				stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
				stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
				stages[i].module = modules[i];
				stages[i].pName = "main";
			}

			const VertexInput input(vertex, vertexLayout, state);
			VkPipelineVertexInputStateCreateInfo vertices = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
			vertices.vertexBindingDescriptionCount = u32(input.streams.size());
			vertices.pVertexBindingDescriptions = input.streams.data();
			vertices.vertexAttributeDescriptionCount = u32(input.parts.size());
			vertices.pVertexAttributeDescriptions = input.parts.data();

			VkPipelineInputAssemblyStateCreateInfo assembly = {
				VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
			assembly.topology = TopologyOf(state.primitive);

			VkPipelineViewportStateCreateInfo viewport = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
			viewport.viewportCount = viewport.scissorCount = 1;

			VkPipelineRasterizationStateCreateInfo raster = {
				VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
			raster.polygonMode = state.fill == D3DFILL_WIREFRAME && g_chip.features.fillModeNonSolid
									 ? VK_POLYGON_MODE_LINE
									 : VK_POLYGON_MODE_FILL;
			raster.cullMode = state.cull == D3DCULL_CW    ? VK_CULL_MODE_FRONT_BIT
							  : state.cull == D3DCULL_CCW ? VK_CULL_MODE_BACK_BIT
														  : VK_CULL_MODE_NONE;
			raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
			raster.depthBiasEnable = state.hasBias;
			raster.lineWidth = 1;

			VkPipelineMultisampleStateCreateInfo samples = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
			samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

			VkPipelineDepthStencilStateCreateInfo depth = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
			depth.depthTestEnable = state.testsDepth;
			depth.depthWriteEnable = state.testsDepth && state.writesDepth;
			depth.depthCompareOp = TestOf(state.depthTest);
			depth.stencilTestEnable = state.hasStencil;
			const u32 stencilWrites = state.stencilWrites || g_ways.stencilMask ? 0xFF : 0;
			depth.front = WayOf(state.front, stencilWrites);
			depth.back = WayOf(state.isTwoSided ? state.back : state.front, stencilWrites);

			VkPipelineColorBlendAttachmentState blends[kColours] = {};
			u32 colourCount = 0;
			for (u32 i = 0; i < kColours; ++i)
			{
				if (formats.colours[i] == VK_FORMAT_UNDEFINED)
				{
					continue;
				}
				colourCount = i + 1;
				const bool hasNoAlpha = state.noAlpha >> i & 1;
				blends[i].blendEnable = state.isBlended;
				blends[i].srcColorBlendFactor = FactorOf(state.source, false, hasNoAlpha);
				blends[i].dstColorBlendFactor = FactorOf(state.destination, false, hasNoAlpha);
				blends[i].colorBlendOp = OperationOf(state.operation);
				blends[i].srcAlphaBlendFactor = FactorOf(state.alphaSource, true, hasNoAlpha);
				blends[i].dstAlphaBlendFactor = FactorOf(state.alphaDestination, true, hasNoAlpha);
				blends[i].alphaBlendOp = OperationOf(state.alphaOperation);
				blends[i].colorWriteMask = state.writes[i]; // (the same bits)
			}
			for (u32 i = 1; i < colourCount && !g_chip.features.independentBlend; ++i)
			{
				blends[i] = blends[0]; // (the chip can't tell them apart)
			}
			VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
			blend.attachmentCount = colourCount;
			blend.pAttachments = blends;

			const VkDynamicState kLater[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
				VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
				VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
			VkPipelineDynamicStateCreateInfo later = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
			later.dynamicStateCount = sizeof(kLater) / sizeof(kLater[0]);
			later.pDynamicStates = kLater;

			VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
			info.stageCount = pixel.IsEmpty() ? 1 : 2;
			info.pStages = stages;
			info.pVertexInputState = &vertices;
			info.pInputAssemblyState = &assembly;
			info.pViewportState = &viewport;
			info.pRasterizationState = &raster;
			info.pMultisampleState = &samples;
			info.pDepthStencilState = &depth;
			info.pColorBlendState = &blend;
			info.pDynamicState = &later;
			info.layout = layout;
			info.renderPass = pass;
			VkPipeline pipeline = VK_NULL_HANDLE;
			if (modules[0] && (modules[1] || pixel.IsEmpty()))
			{
				const VkResult result =
					vk.CreateGraphicsPipelines(g_chip.device, s_cache, 1, &info, nullptr, &pipeline);
				if (state.variant.blendsTwo)
				{
					TriedBlendsTwo(result);
				}
				if (!Check(result, "vkCreateGraphicsPipelines"))
				{
					Log("of %016llx and %016llx", (unsigned long long)vertex.Sum(), (unsigned long long)pixel.Sum());
				}
			}
			for (const VkShaderModule module : modules)
			{
				vk.DestroyShaderModule(g_chip.device, module, nullptr);
			}
			return pipeline;
		}
	} // namespace

	// ---- finding them again

	namespace
	{
		struct KeyHash
		{
			size_t operator()(const PipelineKey& key) const { return SumOf(&key, sizeof(key)); }
		};

		struct KeyEqual
		{
			bool operator()(const PipelineKey& a, const PipelineKey& b) const { return !memcmp(&a, &b, sizeof(a)); }
		};

		static_assert(sizeof(PipelineState) == 54 && alignof(PipelineState) == 2, "there is a gap in it");

		struct Pipeline
		{
			VkPipeline pipeline = VK_NULL_HANDLE;
			bool isReady = false;
		};

		// One that was drawn with at an earlier start: all that its key stands for.
		struct Record
		{
			u64 vertex, pixel; // the sums of the shaders
			PipelineState state;
			TargetFormats formats;
			VertexLayout layout;
		};

		struct Job
		{
			const Program *vertex, *pixel;
			PipelineState state;
			VertexLayout layout;
			TargetFormats formats;
			VkRenderPass pass;
			VkPipelineLayout pipelineLayout;
			Pipeline* pipeline;
		};

		constexpr u32 kFileKind = 0x324B5650 + sizeof(PipelineState); // changes with what is in it
		constexpr u32 kMostRecords = 20000;
		constexpr int kThreads = 2;
		constexpr int kCalmFrames = 300;

		std::unordered_map<PipelineKey, std::unique_ptr<Pipeline>, KeyHash, KeyEqual> s_pipelines;
		std::unordered_multimap<u64, Record> s_awaited; // by each of its two shaders
		std::vector<Record> s_records;
		size_t s_keptRecords;
		int s_framesSince;

		struct Jobs
		{
			std::mutex lock; // for the list, and for whether a pipeline is ready
			std::condition_variable isLonger, isReady;
			std::deque<Job> list;
		};

		Jobs& s_jobs = *new Jobs; // (never taken down: its threads go on until the very end)

		void Finish(const Job& job)
		{
			const VkPipeline made =
				Make(*job.vertex, *job.pixel, job.state, job.layout, job.formats, job.pass, job.pipelineLayout);
			{
				std::lock_guard<std::mutex> hold(s_jobs.lock);
				job.pipeline->pipeline = made;
				job.pipeline->isReady = true;
			}
			s_jobs.isReady.notify_all();
		}

		void WorkOnJobs()
		{
			constexpr int kBelowTheGame = 5;
			setpriority(PRIO_PROCESS, 0, kBelowTheGame);
			while (true)
			{
				std::unique_lock<std::mutex> hold(s_jobs.lock);
				s_jobs.isLonger.wait(hold, [] { return !s_jobs.list.empty(); });
				const Job job = std::move(s_jobs.list.front());
				s_jobs.list.pop_front();
				hold.unlock();
				Finish(job);
			}
		}

		Job JobFor(const Program& vertex, const Program& pixel, const PipelineState& state, Pipeline* pipeline)
		{
			return {&vertex, &pixel, state, s_layouts[state.layout], FormatsOf(state.formats), AnyPass(state.formats),
				FindLayout(u32(__builtin_popcount(pixel.Samplers()))), pipeline};
		}

		// Makes what an earlier start needed of this shader, when the other one is there too.
		void MakeAwaited(const Program& program)
		{
			const auto [first, last] = s_awaited.equal_range(program.Sum());
			for (auto it = first; it != last; ++it)
			{
				const Record& record = it->second;
				const auto vertex = s_bySum.find(record.vertex), pixel = s_bySum.find(record.pixel);
				if (vertex == s_bySum.end() || pixel == s_bySum.end() || !vertex->second || !pixel->second ||
					!vertex->second->IsGood() || !pixel->second->IsGood())
				{
					continue;
				}
				PipelineKey key;
				memset(&key, 0, sizeof(key));
				key.vertex = vertex->second->number;
				key.pixel = pixel->second->number;
				key.state = record.state;
				key.state.formats = NumberOf(record.formats);
				key.state.layout = NumberOf(record.layout);
				std::unique_ptr<Pipeline>& pipeline = s_pipelines[key];
				if (pipeline)
				{
					continue;
				}
				pipeline = std::make_unique<Pipeline>();
				{
					std::lock_guard<std::mutex> hold(s_jobs.lock);
					s_jobs.list.push_back(JobFor(*vertex->second, *pixel->second, key.state, pipeline.get()));
				}
				s_jobs.isLonger.notify_one();
			}
		}

		// ---- on the device

		std::string FilePath(const char* name)
		{
			return CacheFolder() + "/" + name;
		}

		bool Read(FILE* file, void* data, size_t size)
		{
			return fread(data, 1, size, file) == size;
		}

		bool ReadRecord(FILE* file, Record& record)
		{
			u32 parts = 0;
			if (!Read(file, &record.vertex, 8) || !Read(file, &record.pixel, 8) ||
				!Read(file, &record.state, sizeof(record.state)) ||
				!Read(file, &record.formats, sizeof(record.formats)) || !Read(file, &parts, 4) || parts > kMostParts)
			{
				return false;
			}
			record.layout.resize(parts);
			return Read(file, record.layout.data(), parts * sizeof(VertexPart));
		}

		void WriteRecord(FILE* file, const Record& record)
		{
			const u32 parts = u32(record.layout.size());
			fwrite(&record.vertex, 8, 1, file);
			fwrite(&record.pixel, 8, 1, file);
			fwrite(&record.state, sizeof(record.state), 1, file);
			fwrite(&record.formats, sizeof(record.formats), 1, file);
			fwrite(&parts, 4, 1, file);
			fwrite(record.layout.data(), sizeof(VertexPart), parts, file);
		}

		void ReadRecords()
		{
			FILE* const file = fopen(FilePath("justvk_programs.bin").c_str(), "rb");
			if (!file)
			{
				return;
			}
			u32 kind = 0;
			Record record;
			if (Read(file, &kind, 4) && kind == kFileKind)
			{
				while (s_records.size() < kMostRecords && ReadRecord(file, record))
				{
					s_records.push_back(record);
					s_awaited.emplace(record.vertex, record);
					s_awaited.emplace(record.pixel, record);
				}
			}
			fclose(file);
			s_keptRecords = s_records.size();
			Log("%zu programs known from earlier starts", s_records.size());
		}

		// Writes beside the old file and puts it in its place, so that there is never half a file.
		template <class Write>
		void WriteFile(const char* name, Write write)
		{
			mkdir(CacheFolder().c_str(), 0700);
			const std::string path = FilePath(name), fresh = path + ".new";
			if (FILE* const file = fopen(fresh.c_str(), "wb"))
			{
				write(file);
				const bool isWritten = !ferror(file);
				if (!fclose(file) && isWritten)
				{
					rename(fresh.c_str(), path.c_str());
				}
			}
		}

		std::vector<u8> ReadCache()
		{
			std::vector<u8> data;
			if (FILE* const file = fopen(FilePath("justvk_pipelines.bin").c_str(), "rb"))
			{
				fseek(file, 0, SEEK_END);
				data.resize(size_t(std::max(ftell(file), 0l)));
				rewind(file);
				if (!Read(file, data.data(), data.size()))
				{
					data.clear();
				}
				fclose(file);
			}
			return data;
		}
	} // namespace

	void StartPipelines()
	{
		const std::vector<u8> data = ReadCache();
		VkPipelineCacheCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
		info.initialDataSize = data.size();
		info.pInitialData = data.data();
		if (vk.CreatePipelineCache(g_chip.device, &info, nullptr, &s_cache) != VK_SUCCESS)
		{
			info.initialDataSize = 0; // (of another driver)
			Check(vk.CreatePipelineCache(g_chip.device, &info, nullptr, &s_cache), "vkCreatePipelineCache");
		}
		ReadRecords();
		for (int i = 0; i < kThreads; ++i)
		{
			std::thread(WorkOnJobs).detach(); // (they live as long as the game)
		}
	}

	VkPipeline FindPipeline(const Program& vertex, const Program& pixel, const PipelineState& state)
	{
		PipelineKey key;
		memset(&key, 0, sizeof(key));
		key.vertex = vertex.number;
		key.pixel = pixel.number;
		key.state = state;
		std::unique_ptr<Pipeline>& pipeline = s_pipelines[key];
		if (!pipeline)
		{
			pipeline = std::make_unique<Pipeline>();
			s_records.push_back({vertex.Sum(), pixel.Sum(), state, FormatsOf(state.formats), s_layouts[state.layout]});
			s_framesSince = 0;
			const Timed timed(Counter::kPipelinesMade);
			Finish(JobFor(vertex, pixel, state, pipeline.get()));
			return pipeline->pipeline;
		}
		std::unique_lock<std::mutex> hold(s_jobs.lock);
		if (!pipeline->isReady)
		{
			// Still in line: done here and now, rather than waiting for all before it.
			const auto job = std::find_if(
				s_jobs.list.begin(), s_jobs.list.end(), [&](const Job& j) { return j.pipeline == pipeline.get(); });
			if (job != s_jobs.list.end())
			{
				const Job own = std::move(*job);
				s_jobs.list.erase(job);
				hold.unlock();
				Finish(own);
				return pipeline->pipeline;
			}
			s_jobs.isReady.wait(hold, [&] { return pipeline->isReady; });
		}
		return pipeline->pipeline;
	}

	void KeepPipelines()
	{
		if (s_records.size() == s_keptRecords || ++s_framesSince < kCalmFrames)
		{
			return;
		}
		s_keptRecords = s_records.size();
		std::thread(
			[records = s_records]
			{
				WriteFile("justvk_programs.bin",
					[&](FILE* file)
					{
						fwrite(&kFileKind, 4, 1, file);
						std::for_each(records.begin(), records.end(), [&](const Record& r) { WriteRecord(file, r); });
					});
				size_t size = 0;
				vk.GetPipelineCacheData(g_chip.device, s_cache, &size, nullptr);
				std::vector<u8> data(size);
				if (vk.GetPipelineCacheData(g_chip.device, s_cache, &size, data.data()) == VK_SUCCESS)
				{
					WriteFile("justvk_pipelines.bin", [&](FILE* file) { fwrite(data.data(), 1, size, file); });
				}
			})
			.detach();
	}
} // namespace justvk
