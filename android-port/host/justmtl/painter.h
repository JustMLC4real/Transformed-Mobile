// Draws what the game asks for: from the state it has set (state9.h) to Metal's commands. It goes about it as JustVK's does
// (host/justvk/vulkan/painter.h tells why): a step starts only when there is something to draw, and goes on until something
// else is drawn to; what is to be cleared is only noted until a step draws to it.
#pragma once
#include "state9.h"
#include "work.h"
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace justmtl
{
	class Query9;

	class Painter
	{
	public:
		explicit Painter(State& state) : m_state(state) {}

		void Clear(u32 count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float depth, DWORD stencil);

		// vertices, indices: nullptr when they are in the buffers that are set.
		struct Drawing
		{
			D3DPRIMITIVETYPE kind;
			u32 count; // of primitives
			i32 firstVertex;
			u32 firstIndex;
			bool isIndexed;
			const void *vertices, *indices;
			u32 vertexCount, stride;
			IndexType indexType;
		};

		void Draw(const Drawing& drawing);

		// Before anything that isn't drawing.
		void EndPass();
		// What was to be cleared of this picture is done now: it is used otherwise than to draw to it.
		void ClearNow(Picture& picture);
		void ClearAlone(Picture& picture, u32 level, u32 layer, D3DCOLOR colour);

		// Where to copy to a picture from the processor's memory; and from or to one that was drawn to.
		id<MTLBlitCommandEncoder> CopiesToFill(Picture& picture);
		id<MTLBlitCommandEncoder> CopiesOf(Picture& picture);

		bool IsDrawing() const { return m_commands; }

		// It goes away.
		void Forget(const Picture& picture);
		void ForgetBuffer(const BufferStore& buffer);
		// A new batch: nothing is set in it yet.
		void StartBatch() {}

		void Begin(Query9& query);
		void End(Query9& query);

	private:
		struct Target
		{
			Picture* picture = nullptr;
			u32 level = 0, layer = 0;
			bool isSrgb = false;

			bool operator==(const Target& other) const
			{
				return picture == other.picture && level == other.level && layer == other.layer &&
					   isSrgb == other.isSrgb;
			}
		};

		struct Targets
		{
			std::array<Target, kColours> colours;
			Target depth;
			bool hasStencil = false; // that of the depth
			u32 width = 0, height = 0;

			bool HasSameDepth(const Targets& other) const
			{
				return depth == other.depth && hasStencil == other.hasStencil;
			}
		};

		// A picture that is to be cleared: its colour, or its depth or stencil or both.
		struct Clearing
		{
			Target target;
			bool ofColour, ofDepth, ofStencil;
			MTLClearColor colour;
			double depth;
			u32 stencil;
		};

		// What another thread than the one that draws changed: it goes to the state when something is drawn next.
		void TakeNews();

		static Target TargetOf(const Surface9* surface, bool isSrgb);
		Targets WantedTargets() const;
		// Whether only the depth is drawn: the colours can stay out of the step then.
		bool IsOnlyDepth() const;
		// The colours, and how large it all is. The depth is seen to when a step begins, or when it is used.
		void UseTargets();
		void SetTargets(const Targets& targets);

		// A depth that is in a step is loaded before it and stored after it, which takes time; and to add one or to take it
		// away the step has to be cut in two. So it is only there when something in the step uses it, and stays until the end.
		// The same goes for its stencil.
		Target OwnDepth() const { return TargetOf(m_state.depth.Get(), false); }
		bool UsesDepth() const; // what is drawn now; also when it only uses the stencil
		bool UsesStencil() const;
		bool LacksDepth() const; // it uses what isn't in the step
		void ChooseDepth(const Program& pixel); // for the step that is about to begin
		void AttachDepth(bool withStencil);     // it is used, and isn't in the step
		u64 StepKey(const Program* pixel) const;
		void BeginPass();
		void NoteClearing(const Clearing& clearing);
		// Takes it off the list. With nothing in it: there is nothing to be cleared.
		Clearing TakeClearing(const Target& target);
		void ClearAlone(const Clearing& clearing);
		// The samplers with which a shader reads this depth, a bit for each.
		u16 ReadersOf(const Program& pixel, const Picture* depth) const;

		bool Prepare(const Drawing& drawing);
		bool ShowsPixels(const Program& pixel) const; // or only changes the depth
		void CopySceneWhenRead(const Program& pixel);
		bool WritesDepth() const; // what is drawn now
		void MakeReadable(const Program& pixel);
		void NoteDepthUse(const Program& pixel);
		void ChoosePipeline(const Drawing& drawing, const Program& vertex, const Program& pixel);
		void SetDepthState();
		void SetNumbers();
		void SetViewport();
		void SetDepthBias();
		void SetConstants(const Program& vertex, const Program& pixel);
		void SetTextures(const Program& pixel);
		void SetStreams(const Drawing& drawing);
		// For measuring: which step it was.
		std::string DescribePass() const;
		void CountDraw();
		void DrawFan(const Drawing& drawing, u32 instances);

		State& m_state;
		std::atomic<u32> m_news{kAllChanged};
		Targets m_targets;
		u16 m_formats = 0;
		id<MTLRenderCommandEncoder> m_commands; // nil: no step is going on
		// Of the depth that is in the step. A shader reads it from the chip's large memory, which gets what the step writes
		// only when a part of the picture is done. So reading and then writing can go in one step, as long as the reader looks
		// at no other pixel than its own: another part may be done already. What is written can't be read in the same step.
		bool m_isDepthRead = false;     // by what is drawn now
		bool m_hasReadDepth = false;    // by something in the step
		bool m_hasReadAround = false;   // the same, and maybe at other pixels
		bool m_hasDepthChanged = false; // in the step: it isn't what the large memory has
		u32 m_passDraws = 0;
		// For measuring: draws in this step behind which the chip can't leave out what is hidden.
		struct SeeThrough
		{
			u32 blended, withHoles, partial;
		};

		SeeThrough m_seeThrough{};
		std::vector<Clearing> m_clearings;
		u64 m_stepKey = 0;
		// Steps in which the depth came to be used halfway, by how they began: from then on it is in them from the start.
		struct LaterDepth
		{
			Target depth;
			bool hasStencil;
		};

		std::unordered_map<u64, LaterDepth> m_laterDepths;
		std::vector<const Picture*> m_mixed; // depths with which colours are drawn halfway a step: those stay in it

		// What is set in this step
		id<MTLRenderPipelineState> m_pipeline;
		const Program *m_vertex = nullptr, *m_pixel = nullptr;
		PipelineState m_pipelineState;
		DepthState m_depthState;
		// What Metal was told, so that it isn't told again: that takes time with each of a thousand draws.
		struct Told
		{
			std::array<std::optional<std::pair<const void*, u64>>, kStreams + 1> streams; // which buffer, and where in it
			std::optional<D3DCOLOR> blendFactor;
			std::optional<DWORD> stencil, cullMode, fillMode;
			std::optional<std::pair<float, float>> alphaTest; // PixelNumbers
			std::optional<float> slopeBias, depthBias;
		};

		Told m_told;
		std::array<const void*, 2> m_constants{};
		std::array<const void*, shader::kSamplers> m_textures{}, m_samplers{};
		bool m_isWhole = false;     // the pixel shader may leave pixels out, but surely doesn't (holes.h)
		bool m_isAreaEmpty = false; // nothing of what is drawn would be seen

		std::vector<Query9*> m_queries;
	};

	// levels: how many the texture has.
	id<MTLSamplerState> FindSampler(const DWORD* states, bool isCompared, bool canSmooth, bool isCube, u32 levels);
	// What a shader gets that reads a texture which isn't there: black, or no depth.
	Picture& EmptyPicture(Kind kind, bool isDepth);
} // namespace justmtl
