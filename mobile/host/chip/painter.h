// What the chip test paints with (probes.cpp): a small picture of 8 by 8 cells, on Direct3D as the game uses it.
#pragma once
#include <d3d9.h>
#include <initializer_list>
#include <string>
#include <vector>

namespace chip
{
	const int kCellsAcross = 8, kCells = kCellsAcross * kCellsAcross;
	// Small pictures are quick; faults of the chip's tiles only come out in large ones.
	const int kSmall = 128, kLarge = 1024;

	struct Colour
	{
		float red = 0, green = 0, blue = 0, alpha = 1;

		Colour Swapped() const { return {blue, green, red, alpha}; }
	};

	const Colour kBlack, kRed = {1, 0, 0}, kGreen = {0, 1, 0}, kBlue = {0, 0, 1}, kYellow = {1, 1, 0},
						 kWhite = {1, 1, 1};

	// A colour for each number, all of them different.
	Colour ColourOf(int number);

	struct Vertex
	{
		float x, y, z, u, v;
	};

	// A cell as two triangles, clockwise.
	const int kCellVertices = 6;
	std::vector<Vertex> CellQuad(int cell, float depth);
	std::vector<Vertex> RectQuad(int left, int top, int right, int bottom, float depth);

	// Lets go of what Direct3D gave.
	template <class Interface>
	class Held
	{
	public:
		Held() = default;
		Held(const Held&) = delete;
		Held& operator=(const Held&) = delete;

		~Held() { Drop(); }

		Interface** Out()
		{
			Drop();
			return &m_object;
		}

		operator Interface*() const { return m_object; }

		Interface* operator->() const { return m_object; }

	private:
		void Drop()
		{
			if (m_object)
			{
				m_object->Release();
				m_object = nullptr;
			}
		}

		Interface* m_object = nullptr;
	};

	enum class Program
	{
		kPlain,
		kPlainToo,
		kCutOut,
		kPicture,
		kDirection,
		kCount
	};

	class Painter
	{
	public:
		// pixels: across the picture and down it.
		Painter(IDirect3DDevice9* device, int pixels) : m_device(device), m_pixels(pixels) {}

		// false: the device doesn't give what every probe needs.
		bool MakeAll();

		IDirect3DDevice9* Device() const { return m_device; }

		// A new picture: black, nothing near, and Direct3D's states as the game's scene has them. isSecondUsed: the
		// programs write a second picture beside it.
		void Begin(bool isSecondUsed = false);

		// Each cell in the colour of its number. other: all over that picture, of any size.
		void PaintColours(IDirect3DSurface9* other = nullptr);

		// On with the picture that was begun, after painting elsewhere.
		void GoOn();

		// A picture of its own, to paint between two parts of the other.
		void PaintElsewhere();

		void Set(D3DRENDERSTATETYPE state, DWORD value) { m_device->SetRenderState(state, value); }

		void Use(Program program);
		void Use(const Colour& colour, float other = 0);

		void Cell(int cell, float depth);

		// Some cells as one quad; the first ones of a row and column, and those after the last. isTurned: seen from
		// behind.
		void Rect(int left, int top, int right, int bottom, float depth, bool isTurned);
		void ClearStencil(int left, int top, int right, int bottom);

		void Cell(int cell, float depth, const Colour& colour)
		{
			Use(colour);
			Cell(cell, depth);
		}

		// What a picture has in the middle of the left and of the right half of each cell.
		struct Seen
		{
			Colour left[kCells], right[kCells];
		};

		// false: it can't be read.
		bool Read(Seen& seen, bool isSecond = false);

		IDirect3DTexture9* DepthPicture() const { return m_depth; }

		IDirect3DTexture9* HolesPicture() const { return m_holes; } // its right half is clear

	private:
		void UseTargets(bool isSecondUsed);
		void Draw(const std::vector<Vertex>& quad);

		IDirect3DDevice9* m_device;
		const int m_pixels;
		Held<IDirect3DVertexDeclaration9> m_declaration;
		Held<IDirect3DVertexShader9> m_place;
		Held<IDirect3DPixelShader9> m_programs[int(Program::kCount)];
		Held<IDirect3DTexture9> m_first, m_second, m_elsewhere, m_depth, m_holes;
		Held<IDirect3DSurface9> m_readable;
		bool m_isSecondUsed = false;
	};

	bool IsNear(const Colour& one, const Colour& other);
} // namespace chip
