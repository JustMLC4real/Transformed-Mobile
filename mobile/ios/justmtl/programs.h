// What Metal calls pipelines: a vertex and a pixel shader together with much of what else says how something is drawn. Making
// one takes long, so each is made once, and what they were is kept on the device: at the next start they are made on another
// thread as soon as the game brings their shaders.
#pragma once
#include "metal_shader.h"
#include "picture.h"
#include "program.h"
#include <array>

namespace justmtl
{
	constexpr u32 kColours = 4;

	// The formats of all that is drawn to.
	struct TargetFormats
	{
		std::array<MTLPixelFormat, kColours> colours; // invalid: there is none
		MTLPixelFormat depth, stencil;

		bool operator==(const TargetFormats& other) const
		{
			return colours == other.colours && depth == other.depth && stencil == other.stencil;
		}
	};

	// A number for such a set, the same each time.
	u16 NumberOf(const TargetFormats& formats);
	const TargetFormats& FormatsOf(u16 number);

	// Buffers of a vertex shader: 0 has its constants, and from here on come the streams of vertices. After the last there is
	// one with nothing but zeroes, for what the vertices don't have.
	constexpr u32 kFirstStream = 16;

	// All that a pipeline is made of besides its shaders, as Direct3D has it. Without gaps: it is compared as bytes.
	struct PipelineState
	{
		justmtl::Variant variant;
		u16 formats; // NumberOf(TargetFormats)
		u16 layout;  // NumberOf(VertexLayout)
		std::array<u16, kStreams> strides;
		u8 instanced; // streams that go on with each instance, a bit for each
		u8 isBlended, source, destination, operation, alphaSource, alphaDestination, alphaOperation;
		u8 noAlpha;                      // targets without alpha, a bit for each: it counts as 1
		std::array<u8, kColours> writes; // which parts of each colour
		u8 rest;
	};

	// Reads what was kept, and makes the threads.
	void StartPipelines();

	// Waits for it when it isn't ready. nil: it can't be made.
	id<MTLRenderPipelineState> FindPipeline(const Program& vertex, const Program& pixel, const PipelineState& state);

	// Writes what was made since the last time to the device's memory, when there was something and nothing new came for a
	// while. Called once a frame.
	void KeepPipelines();

	// ---- the test of the depth and the stencil

	struct StencilWay
	{
		u8 test, fail, depthFail, pass; // D3DCMPFUNC and D3DSTENCILOP
	};

	// (compared as bytes too)
	struct DepthState
	{
		u8 testsDepth, writesDepth, depthTest;
		u8 hasStencil, readMask, writeMask;
		StencilWay front, back;
	};

	id<MTLDepthStencilState> FindDepthState(const DepthState& state);

	// The options that every shader is compiled with.
	MTLCompileOptions* CompileOptions();
} // namespace justmtl
