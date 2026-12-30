// What the game has set on the device: everything that the next thing drawn depends on.
#pragma once
#include "programs.h"
#include "resources9.h"
#include <bitset>

namespace justvk
{
	// The game's shaders, and how its vertices are laid out.
	template <class Interface>
	class Shader9 final : public Counted<Interface>
	{
	public:
		Shader9(Device9* device, Program* program, const DWORD* words, size_t count)
			: program(program), m_device(device), m_words(words, words + count)
		{
		}

		HRESULT GetDevice(IDirect3DDevice9** out) override;

		HRESULT GetFunction(void* data, UINT* size) override
		{
			const UINT all = UINT(m_words.size() * sizeof(DWORD));
			if (data)
			{
				memcpy(data, m_words.data(), std::min(all, *size));
			}
			*size = all;
			return D3D_OK;
		}

		Program* const program; // nullptr: it can't be drawn with

	private:
		Device9* const m_device;
		const std::vector<DWORD> m_words;
	};

	typedef Shader9<IDirect3DVertexShader9> VertexShader9;
	typedef Shader9<IDirect3DPixelShader9> PixelShader9;

	class VertexDeclaration9 final : public Counted<IDirect3DVertexDeclaration9>
	{
	public:
		VertexDeclaration9(Device9* device, const D3DVERTEXELEMENT9* elements);

		HRESULT GetDevice(IDirect3DDevice9** out) override;
		HRESULT GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count) override;

		u16 layout;     // NumberOf
		u8 streams = 0; // that it uses, a bit for each

	private:
		Device9* const m_device;
		std::vector<D3DVERTEXELEMENT9> m_elements;
	};

	struct Stream
	{
		Held<VertexBuffer9> buffer;
		u32 offset, stride;
		u32 frequency = 1;
	};

	// The constants of one kind of shader.
	struct Constants
	{
		float values[256][4];
		bool isChanged;
	};

	constexpr u32 kRenderStates = 256, kSamplerStates = D3DSAMP_DMAPOFFSET + 1;

	// What was changed since the last thing was drawn.
	enum Change : u32
	{
		kTargetsChanged = 1 << 0,
		kPipelineChanged = 1 << 1,
		kTexturesChanged = 1 << 2,
		kStreamsChanged = 1 << 3,
		kIndicesChanged = 1 << 4,
		kViewportChanged = 1 << 5, // and the scissors
		kNumbersChanged = 1 << 6,  // those that are set while drawing: depth bias, stencil, blending, alpha test
		kAllChanged = (1 << 7) - 1
	};

	struct State
	{
		u32 changes = kAllChanged;
		DWORD render[kRenderStates];
		DWORD samplers[shader::kSamplers][kSamplerStates];

		struct Texture
		{
			IDirect3DBaseTexture9* texture = nullptr;
			PictureStore* store = nullptr;
			Held<Living> held;
			bool isFour = false; // GET4
		};

		std::array<Texture, shader::kSamplers> textures;
		std::array<Held<Surface9>, kColours> targets;
		Held<Surface9> depth;
		D3DVIEWPORT9 viewport;
		RECT scissor;

		Held<VertexShader9> vertexShader;
		Held<PixelShader9> pixelShader;
		Held<VertexDeclaration9> declaration;
		std::array<Stream, kStreams> streams;
		Held<IndexBuffer9> indices;
		Constants vertexConstants, pixelConstants;
	};
} // namespace justvk
