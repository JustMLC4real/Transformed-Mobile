// The game's shaders and its vertices as Direct3D's side knows them. What the graphics chip gets of them is in programs.h, of
// Vulkan or of Metal.
#pragma once
#include "driver.h"
#include "shader/translate.h"
#include <array>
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

		// It, taken apart anew: to make a program for the chip of it. For any thread.
		shader::Program Parsed() const;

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
	// The one with this sum, or nullptr: the game didn't bring it yet.
	Program* KnownProgram(u64 sum);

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
	const VertexLayout& LayoutOf(u16 number);

	// ---- pipelines (programs.h), as far as Direct3D's side has to do with them

	// The game brought this one: what an earlier start made with it can be made now.
	void MakeAwaited(const Program& program);
} // namespace justvk
