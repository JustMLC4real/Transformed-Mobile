// The game's shaders, and what Vulkan calls pipelines: a vertex and a pixel shader together with nearly everything else
// that says how something is drawn. A driver takes long to make one, so each is made once, and what they were is kept
// on the device: at the next start they are made on another thread as soon as the game brings their shaders.
#pragma once
#include "driver.h"
#include "passes.h"
#include "shader/translate.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace justvk
{
	class Program
	{
	public:
		Program(const u32* words, size_t count, u64 sum);

		bool IsGood() const { return m_isGood; }

		u64 Sum() const { return m_sum; } // of its words, by which it is known at the next start

		// Of a vertex shader: what it wants of each vertex, in the order of the locations.
		const std::vector<shader::Semantic>& Inputs() const { return m_inputs; }

		// Those that it fills or reads between the two shaders (shader::PlaceOf).
		u16 Places() const { return m_places; }

		// Which samplers it reads, a bit for each.
		u16 Samplers() const { return m_samplers; }

		const std::array<shader::TextureKind, shader::kSamplers>& Kinds() const { return m_kinds; }

		const std::vector<u8>& Constants() const { return m_constants; }

		// Which colours a pixel shader gives, a bit for each.
		u8 Outputs() const { return m_outputs; }

		// Whether it leaves pixels out, or gives them a depth of its own.
		bool ChangesShape() const { return m_changesShape; }

		// Whether there is anything in it (NoPixels).
		bool IsEmpty() const { return m_isEmpty; }

		// nullptr: it can't be made. For any thread.
		VkShaderModule MakeModule(const shader::Variant& variant) const;

		const u32 number; // counts up from 0

	private:
		std::vector<u32> m_words;
		u64 m_sum;
		bool m_isGood;
		std::vector<shader::Semantic> m_inputs;
		u16 m_places = 0, m_samplers = 0;
		std::array<shader::TextureKind, shader::kSamplers> m_kinds;
		std::vector<u8> m_constants;
		u8 m_outputs = 0;
		bool m_changesShape = false, m_isEmpty = true;
	};

	// The one with these words, which ends where the shader ends. It stays until the game ends.
	Program* FindProgram(const u32* words);

	// The pixel shader for what is drawn only for its depth: none at all, which saves the chip all work on pixels.
	const Program& NoPixels();

	// ---- vertices

	constexpr u32 kStreams = 4, kMostParts = 16;

	// A part of a vertex, as the game declares it.
	struct VertexPart
	{
		u16 offset;
		u8 stream, type; // D3DDECLTYPE
		shader::Semantic semantic;

		bool operator==(const VertexPart& other) const
		{
			return offset == other.offset && stream == other.stream && type == other.type && semantic == other.semantic;
		}
	};

	typedef std::vector<VertexPart> VertexLayout;

	// A number for such a layout, the same each time.
	u16 NumberOf(const VertexLayout& layout);

	// ---- pipelines

	struct StencilWay
	{
		u8 test, fail, depthFail, pass; // D3DCMPFUNC and D3DSTENCILOP
	};

	// All that a pipeline is made of besides its shaders, as Direct3D has it. Without gaps: it is compared as bytes.
	struct PipelineState
	{
		shader::Variant variant;
		u16 formats; // NumberOf(TargetFormats)
		u16 layout;  // NumberOf(VertexLayout)
		std::array<u16, kStreams> strides;
		u8 instanced; // streams that go on with each instance, a bit for each
		u8 primitive; // D3DPRIMITIVETYPE
		u8 cull, fill;
		u8 isBlended, source, destination, operation, alphaSource, alphaDestination, alphaOperation;
		u8 noAlpha;                      // targets without alpha, a bit for each: it counts as 1
		std::array<u8, kColours> writes; // which parts of each colour
		u8 testsDepth, writesDepth, depthTest;
		u8 hasStencil, isTwoSided, stencilWrites; // the last: whether any bit is written
		StencilWay front, back;
		u8 hasBias; // the depth is moved a little, for shadows
		u8 rest;
	};

	struct PipelineKey
	{
		u32 vertex, pixel; // Program::number
		PipelineState state;
	};

	// Makes the threads and reads what was kept.
	void StartPipelines();

	// What all of them share. count: of textures.
	VkPipelineLayout FindLayout(u32 count);
	VkDescriptorSetLayout ConstantsLayout();
	VkDescriptorSetLayout TexturesLayout(u32 count);

	// Waits for it when it isn't ready. Null: it can't be made.
	VkPipeline FindPipeline(const Program& vertex, const Program& pixel, const PipelineState& state);

	// Writes what was made since the last time to the device's memory, when there was something and nothing new came
	// for a while. Called once a frame.
	void KeepPipelines();
} // namespace justvk
