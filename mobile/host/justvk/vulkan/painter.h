// Draws what the game asks for: from the state it has set (state9.h) to Vulkan's commands.
//
// A phone's chip draws in tiles: it takes all that goes to the same pictures together, tile by tile, in a memory of its
// own. To begin and to end such a step costs reading and writing the whole picture. So a step (a render pass) starts
// only when there is something to draw, and goes on until something else is drawn to. What is to be cleared is only
// noted, for each picture by itself, until a step draws to it: to begin with a cleared picture costs nothing. Pictures
// that were drawn to are made ready for reading all at once, when the next step starts.
#pragma once
#include "state9.h"
#include "work.h"
#include <unordered_map>

namespace justvk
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

		// Where to put commands that fill all or a part of a picture, which is made ready for that; Filled ends it.
		VkCommandBuffer CommandsToFill(Picture& picture);
		void Filled(Picture& picture);
		// The same for a copy from or to a picture that was drawn to.
		VkCommandBuffer CommandsToCopy(Picture& picture, Use use);

		bool IsDrawing() const { return m_isInPass; }

		// The game drew to it or copied to it: it has to be made ready before it is read.
		void Written(Picture& picture);
		// It goes away.
		void Forget(const Picture& picture);
		void ForgetBuffer(const BufferStore& buffer);
		// A new batch: nothing is set in it yet.
		void StartBatch();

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
			u32 width = 0, height = 0;

			bool operator==(const Targets& other) const { return colours == other.colours && depth == other.depth; }
		};

		// A picture that is to be cleared: its colour, or its depth or stencil or both.
		struct Clearing
		{
			Target target;
			VkImageAspectFlags aspects;
			VkClearValue value;
		};

		// What another thread than the one that draws changed, such as one that fills buffers: it goes to the state
		// when something is drawn next. (The game sets its state without holding the device.)
		void TakeNews();

		static Target TargetOf(const Surface9* surface, bool isSrgb);
		Targets WantedTargets() const;
		// Whether only the depth is drawn: the colours can stay out of the step then, and needn't be read and written
		// back.
		bool IsOnlyDepth() const;
		// Sets m_targets to what the game wants now; what was still to be cleared of others is done first.
		void UseTargets();
		void BeginPass();
		void ReadDepthPixel(Picture& depth);
		void NoteClearing(const Target& target, VkImageAspectFlags aspects, const VkClearValue& value);
		// Takes it off the list. Without aspects: there is nothing to be cleared.
		Clearing TakeClearing(const Target& target);
		// Whether the depth that is drawn to is read by a shader too.
		bool ReadsOwnDepth(const Program& pixel) const;

		bool Prepare(const Drawing& drawing);
		// Whether anything comes of the pixels, or only of the depth.
		bool ShowsPixels(const Program& pixel) const;
		void CopySceneWhenRead(const Program& pixel);
		void MakeReadable(const Program& pixel);
		bool WritesInVain(const PipelineState& state) const;
		void ChoosePipeline(const Drawing& drawing, const Program& vertex, const Program& pixel);
		void SetNumbers();
		void SetViewport();
		void SetConstants(const Program& vertex, const Program& pixel);
		void SetTextures(const Program& pixel);
		void SetStreams(const Drawing& drawing);
		Space TakeConstants(const Program& program, const Constants& constants);

		// For measuring: which step it was.
		std::string DescribePass() const;

		State& m_state;
		std::atomic<u32> m_news{kAllChanged};
		std::atomic<bool> m_isNewBatch{true};
		Targets m_targets;
		u16 m_formats = 0;
		bool m_isInPass = false, m_isDepthRead = false;
		u8 m_passCleared = 0; // PassKey::cleared of this step
		u32 m_passDraws = 0;
		std::vector<Clearing> m_clearings;
		std::vector<Picture*> m_written;
		std::vector<const Picture*> m_mixed; // depths with which colours are drawn halfway a step: those stay in it

		VkPipeline m_pipeline = VK_NULL_HANDLE;
		VkPipelineLayout m_layout = VK_NULL_HANDLE;
		const Program *m_vertex = nullptr, *m_pixel = nullptr;
		PipelineState m_pipelineState;
		VkDescriptorSet m_constantSet = VK_NULL_HANDLE, m_textureSet = VK_NULL_HANDLE;
		u32 m_constantsAt[2] = {};
		Space m_constantSpaces[2] = {}; // for g_ways.eachConstants

		// The sets of textures of this batch, by what is in them.
		struct TextureKey
		{
			std::array<VkDescriptorImageInfo, shader::kSamplers> textures;
			u32 count;

			bool operator==(const TextureKey& other) const;
		};

		struct TextureKeyHash
		{
			size_t operator()(const TextureKey& key) const;
		};

		std::unordered_map<TextureKey, VkDescriptorSet, TextureKeyHash> m_textureSets;
		std::vector<Query9*> m_queries; // that count now
	};

	// canSmooth: the chip can mix the texels of such a picture.
	VkSampler FindSampler(const DWORD* states, bool isCompared, bool canSmooth, bool isCube, u32 levels);

	// A black picture for a sampler without a texture.
	Picture& EmptyPicture(Kind kind);
} // namespace justvk
