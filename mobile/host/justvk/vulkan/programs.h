// The game's shaders, and what Vulkan calls pipelines: a vertex and a pixel shader together with nearly everything else
// that says how something is drawn. A driver takes long to make one, so each is made once, and what they were is kept
// on the device: at the next start they are made on another thread as soon as the game brings their shaders.
#pragma once
#include "passes.h"
#include "program.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace justvk
{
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
