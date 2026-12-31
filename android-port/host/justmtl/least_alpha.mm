#include "least_alpha.h"
#include "d3d9/astc.h"
#include "sum.h"
#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace justmtl
{
	namespace
	{
		constexpr int kSolid = 255;
		constexpr u32 kAlphaByte = 3; // of the four of a colour

		int LeastOfDxt(dxt::Kind kind, const u8* block)
		{
			if (kind == dxt::Kind::kDxt1)
			{
				const dxt::Colours colours = dxt::ReadColours(kind, block);
				for (int pixel = 0; pixel < dxt::kBlockPixels && !colours.isFirstLarger; ++pixel)
				{
					if (colours.Choice(pixel) == 3)
					{
						return 0;
					}
				}
				return kSolid;
			}
			u8 alphas[dxt::kBlockPixels];
			dxt::ReadAlphas(kind, block, alphas);
			return *std::min_element(alphas, alphas + dxt::kBlockPixels);
		}

		// Of the smallest piece that a picture is stored in (Format::blockBytes).
		int LeastOfBlock(const Format& format, const u8* block)
		{
			switch (format.plain)
			{
			case MTLPixelFormatBGRA8Unorm:
			case MTLPixelFormatRGBA8Unorm:
				return block[kAlphaByte];
			case MTLPixelFormatASTC_4x4_LDR:
				return astc::LeastAlpha(block);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunguarded-availability-new"
			case MTLPixelFormatBC1_RGBA:
				return LeastOfDxt(dxt::Kind::kDxt1, block);
			case MTLPixelFormatBC2_RGBA:
				return LeastOfDxt(dxt::Kind::kDxt3, block);
			case MTLPixelFormatBC3_RGBA:
				return LeastOfDxt(dxt::Kind::kDxt5, block);
#pragma clang diagnostic pop
			default:
				return 0;
			}
		}
	} // namespace

	int LeastAlphaOf(const Format& format, const PixelBox& part, const u8* pixels)
	{
		if (!format.hasAlpha)
		{
			return kSolid;
		}
		if (!pixels || format.isDepth)
		{
			return 0;
		}
		const u32 rows = format.Rows(part.box.Bottom - part.box.Top) * (part.box.Back - part.box.Front);
		const u32 rowBytes = format.RowBytes(part.box.Right - part.box.Left);
		int least = kSolid;
		for (u32 row = 0; row < rows; ++row)
		{
			const u8* const blocks = pixels + size_t(row) * part.pitch;
			for (u32 at = 0; at < rowBytes && least; at += format.blockBytes)
			{
				least = std::min(least, LeastOfBlock(format, blocks + at));
			}
		}
		return least;
	}

	// ---- vertices

	namespace
	{
		// (compared as bytes)
		struct Colours
		{
			u32 vertexWriting, indexWriting; // BufferStore::Writing
			u32 at, stride;                  // of the first, and from each to the next
			u32 firstIndex, count;
			i32 firstVertex;

			bool operator==(const Colours& other) const { return !memcmp(this, &other, sizeof(*this)); }
		};

		struct ColoursHash
		{
			size_t operator()(const Colours& colours) const { return SumOf(&colours, sizeof(colours)); }
		};

		int LookAt(const State& state, u32 streamNumber, const Colours& colours, bool isIndexed)
		{
			const Stream& stream = state.streams[streamNumber];
			const BufferStore& vertices = *stream.buffer.Get();
			const u8* const data = vertices.GetRoom().data;
			const IndexBuffer9* const indices = isIndexed ? state.indices.Get() : nullptr;
			const u8* const indexData = indices ? indices->GetRoom().data : nullptr;
			if (!data || (isIndexed && !indexData))
			{
				return 0;
			}
			const u32 indexSize = indices && indices->Type() == kIndex32 ? 4 : 2;
			if (indices && (u64(colours.firstIndex) + colours.count) * indexSize > indices->Size())
			{
				return 0;
			}
			int least = kSolid;
			for (u32 i = 0; i < colours.count && least; ++i)
			{
				u32 number = i;
				if (indices)
				{
					number = 0; // (the lowest byte comes first)
					memcpy(&number, indexData + size_t(colours.firstIndex + i) * indexSize, indexSize);
				}
				const int64_t vertex = int64_t(colours.firstVertex) + number;
				const int64_t at = int64_t(colours.at) + vertex * colours.stride + kAlphaByte;
				if (vertex < 0 || at >= int64_t(vertices.Size()))
				{
					return 0;
				}
				least = std::min<int>(least, data[at]);
			}
			return least;
		}
	} // namespace

	int LeastAlphaOf(const State& state, u32 streamNumber, u32 at, const VertexChoice& vertices)
	{
		constexpr size_t kMostKnown = 20000;
		static std::unordered_map<Colours, int, ColoursHash> s_known;
		const Stream& stream = state.streams[streamNumber];
		const bool isOnePerVertex = stream.stride && !(stream.frequency & D3DSTREAMSOURCE_INSTANCEDATA);
		if (!stream.buffer || !isOnePerVertex || (vertices.isIndexed && !state.indices))
		{
			return 0;
		}
		D3DVERTEXBUFFER_DESC description;
		stream.buffer->GetDesc(&description);
		if (description.Usage & D3DUSAGE_DYNAMIC)
		{
			return 0;
		}
		const Colours colours = {stream.buffer->Writing(), vertices.isIndexed ? state.indices->Writing() : 0,
			stream.offset + at, stream.stride, vertices.firstIndex, vertices.count, vertices.firstVertex};
		if (s_known.size() > kMostKnown) // (what was drawn on the tracks before)
		{
			s_known.clear();
		}
		const auto [found, isNew] = s_known.try_emplace(colours);
		if (isNew)
		{
			found->second = LookAt(state, streamNumber, colours, vertices.isIndexed);
		}
		return found->second;
	}
} // namespace justmtl
