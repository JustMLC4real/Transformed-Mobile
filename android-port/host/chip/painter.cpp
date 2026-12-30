#include "painter.h"
#include "probes.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace chip
{
#include "../build/gen/chip_programs.inl"

	namespace
	{
		const DWORD* const kPrograms[] = {kPlain, kPlainToo, kCutOut, kPicture, kDirection};
		static_assert(std::size(kPrograms) == size_t(Program::kCount));

		const D3DFORMAT kReadableDepth = D3DFORMAT(MAKEFOURCC('I', 'N', 'T', 'Z')); // as the game's own
		const int kHolesPixels = 8;

		HRESULT MakeTarget(IDirect3DDevice9* device, int pixels, Held<IDirect3DTexture9>& target)
		{
			return device->CreateTexture(
				pixels, pixels, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, target.Out(), nullptr);
		}

		void SetTarget(IDirect3DDevice9* device, DWORD place, IDirect3DTexture9* picture)
		{
			Held<IDirect3DSurface9> surface;
			picture->GetSurfaceLevel(0, surface.Out());
			device->SetRenderTarget(place, surface);
		}

		Colour ColourAt(const D3DLOCKED_RECT& locked, int x, int y)
		{
			const auto* const row = static_cast<const BYTE*>(locked.pBits) + y * locked.Pitch;
			const BYTE* const pixel = row + x * 4;
			return {pixel[2] / 255.0f, pixel[1] / 255.0f, pixel[0] / 255.0f, pixel[3] / 255.0f};
		}
	} // namespace

	const DWORD* SkinProgram()
	{
		return kPlaceSkinned;
	}

	const DWORD* InstanceProgram()
	{
		return kPlaceInstance;
	}

	Colour ColourOf(int number)
	{
		// (three digits of four, each one of 0.25 to 1: no two are nearer than IsNear can tell apart, and none is
		// black)
		const auto digit = [&](int place)
		{
			return float((number >> 2 * place & 3) + 1) / 4;
		};
		return {digit(0), digit(1), digit(2)};
	}

	bool IsNear(const Colour& one, const Colour& other)
	{
		const float kSame = 3 / 255.0f;
		return std::fabs(one.red - other.red) <= kSame && std::fabs(one.green - other.green) <= kSame &&
			   std::fabs(one.blue - other.blue) <= kSame;
	}

	std::vector<Vertex> CellQuad(int cell, float depth)
	{
		const int x = cell % kCellsAcross, y = cell / kCellsAcross;
		return RectQuad(x, y, x + 1, y + 1, depth);
	}

	std::vector<Vertex> RectQuad(int left, int top, int right, int bottom, float depth)
	{
		const auto at = [&](int column, int row) -> Vertex
		{
			// (Direct3D 9 has a pixel's middle at its corner; half a pixel of the smallest picture is within a pixel's
			// reach in all: the edges only have to stay clear of the middles that are looked at)
			const float halfPixel = 1.0f / kSmall;
			return {-1 + 2.0f * float(column) / kCellsAcross - halfPixel,
				1 - 2.0f * float(row) / kCellsAcross + halfPixel, depth, float(column - left), float(row - top)};
		};
		const Vertex corners[4] = {at(left, top), at(right, top), at(right, bottom), at(left, bottom)};
		return {corners[0], corners[1], corners[2], corners[0], corners[2], corners[3]};
	}

	bool Painter::MakeAll()
	{
		const D3DVERTEXELEMENT9 elements[] = {
			{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
			{0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0}, D3DDECL_END()};
		bool isMade = SUCCEEDED(m_device->CreateVertexDeclaration(elements, m_declaration.Out())) &&
					  SUCCEEDED(m_device->CreateVertexShader(kPlace, m_place.Out())) &&
					  SUCCEEDED(MakeTarget(m_device, m_pixels, m_first)) &&
					  SUCCEEDED(MakeTarget(m_device, m_pixels, m_second)) &&
					  SUCCEEDED(MakeTarget(m_device, m_pixels, m_elsewhere)) &&
					  SUCCEEDED(m_device->CreateTexture(m_pixels, m_pixels, 1, D3DUSAGE_DEPTHSTENCIL, kReadableDepth,
						  D3DPOOL_DEFAULT, m_depth.Out(), nullptr)) &&
					  SUCCEEDED(m_device->CreateOffscreenPlainSurface(
						  m_pixels, m_pixels, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, m_readable.Out(), nullptr)) &&
					  SUCCEEDED(m_device->CreateTexture(
						  kHolesPixels, kHolesPixels, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, m_holes.Out(), nullptr));
		for (size_t i = 0; i < std::size(kPrograms) && isMade; ++i)
		{
			isMade = SUCCEEDED(m_device->CreatePixelShader(kPrograms[i], m_programs[i].Out()));
		}
		D3DLOCKED_RECT locked;
		if (!isMade || FAILED(m_holes->LockRect(0, &locked, nullptr, 0)))
		{
			return false;
		}
		for (int y = 0; y < kHolesPixels; ++y)
		{
			DWORD* const row = reinterpret_cast<DWORD*>(static_cast<BYTE*>(locked.pBits) + y * locked.Pitch);
			for (int x = 0; x < kHolesPixels; ++x)
			{
				row[x] = x < kHolesPixels / 2 ? 0xffffffff : 0; // (clear pixels are black, as in the game's leaves)
			}
		}
		return SUCCEEDED(m_holes->UnlockRect(0));
	}

	void Painter::UseTargets(bool isSecondUsed)
	{
		SetTarget(m_device, 0, m_first);
		if (isSecondUsed)
		{
			SetTarget(m_device, 1, m_second);
		}
		else
		{
			m_device->SetRenderTarget(1, nullptr);
		}
		Held<IDirect3DSurface9> depth;
		m_depth->GetSurfaceLevel(0, depth.Out());
		m_device->SetDepthStencilSurface(depth);
	}

	void Painter::Begin(bool isSecondUsed)
	{
		m_isSecondUsed = isSecondUsed;
		UseTargets(isSecondUsed);
		m_device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff000000, 1, 0);
		m_device->SetVertexDeclaration(m_declaration);
		m_device->SetVertexShader(m_place);
		m_device->SetTexture(0, m_holes);
		m_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		Use(Program::kPlain);

		const struct
		{
			D3DRENDERSTATETYPE state;
			DWORD value;
		} usual[] = {{D3DRS_ZENABLE, D3DZB_TRUE}, {D3DRS_ZWRITEENABLE, TRUE}, {D3DRS_ZFUNC, D3DCMP_LESSEQUAL},
			{D3DRS_CULLMODE, D3DCULL_CCW}, {D3DRS_COLORWRITEENABLE, 0xf}, {D3DRS_COLORWRITEENABLE1, 0xf},
			{D3DRS_ALPHABLENDENABLE, FALSE}, {D3DRS_ALPHATESTENABLE, FALSE}, {D3DRS_STENCILENABLE, FALSE},
			{D3DRS_STENCILMASK, 0xff}, {D3DRS_STENCILWRITEMASK, 0xff}, {D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP},
			{D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP}};

		for (const auto& [state, value] : usual)
		{
			Set(state, value);
		}
	}

	void Painter::PaintColours(IDirect3DSurface9* other)
	{
		Begin();
		float x = 0, y = 0; // how far the cells are off in a picture larger than those they were made for
		D3DSURFACE_DESC size;
		if (other && SUCCEEDED(other->GetDesc(&size)))
		{
			m_device->SetDepthStencilSurface(nullptr);
			m_device->SetRenderTarget(0, other);
			m_device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff000000, 1, 0);
			x = 1.0f / kSmall - 1.0f / float(size.Width);
			y = 1.0f / kSmall - 1.0f / float(size.Height);
		}
		for (int cell = 0; cell < kCells; ++cell)
		{
			Use(cell % 2 ? Program::kPlainToo : Program::kPlain);
			Use(ColourOf(cell));
			std::vector<Vertex> quad = CellQuad(cell, .5f);
			for (Vertex& vertex : quad)
			{
				vertex.x += x;
				vertex.y -= y;
			}
			Draw(quad);
		}
	}

	void Painter::GoOn()
	{
		UseTargets(m_isSecondUsed);
	}

	void Painter::PaintElsewhere()
	{
		m_device->SetRenderTarget(1, nullptr);
		SetTarget(m_device, 0, m_elsewhere);
		m_device->SetDepthStencilSurface(nullptr);
	}

	void Painter::Use(Program program)
	{
		m_device->SetPixelShader(m_programs[int(program)]);
	}

	void Painter::Use(const Colour& colour, float other)
	{
		const float constants[2][4] = {{colour.red, colour.green, colour.blue, colour.alpha}, {other, 0, 0, 0}};
		m_device->SetPixelShaderConstantF(0, constants[0], 2);
	}

	void Painter::Draw(const std::vector<Vertex>& quad)
	{
		m_device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(quad.size() / 3), quad.data(), sizeof(Vertex));
	}

	void Painter::Cell(int cell, float depth)
	{
		Draw(CellQuad(cell, depth));
	}

	void Painter::Rect(int left, int top, int right, int bottom, float depth, bool isTurned)
	{
		std::vector<Vertex> quad = RectQuad(left, top, right, bottom, depth);
		if (isTurned)
		{
			std::reverse(quad.begin(), quad.end());
		}
		Draw(quad);
	}

	void Painter::ClearStencil(int left, int top, int right, int bottom)
	{
		const int size = m_pixels / kCellsAcross;
		const D3DRECT place = {left * size, top * size, right * size, bottom * size};
		m_device->Clear(1, &place, D3DCLEAR_STENCIL, 0, 1, 0);
	}

	bool Painter::Read(Seen& seen, bool isSecond)
	{
		Held<IDirect3DSurface9> surface;
		(isSecond ? m_second : m_first)->GetSurfaceLevel(0, surface.Out());
		D3DLOCKED_RECT locked;
		if (FAILED(m_device->GetRenderTargetData(surface, m_readable)) ||
			FAILED(m_readable->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
		{
			return false;
		}
		const int size = m_pixels / kCellsAcross;
		for (int cell = 0; cell < kCells; ++cell)
		{
			const int left = cell % kCellsAcross * size, top = cell / kCellsAcross * size;
			seen.left[cell] = ColourAt(locked, left + size / 4, top + size / 2);
			seen.right[cell] = ColourAt(locked, left + size * 3 / 4, top + size / 2);
		}
		m_readable->UnlockRect();
		return true;
	}
} // namespace chip
