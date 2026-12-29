// The pictures of the chip test. Each does something that a graphics driver of a phone went wrong at, or may, in the
// way that the game does it, and of each it is known what must come out.
#include "probes.h"
#include "../d3d9/astc.h"
#include "../d3d9/formats.h"
#include "random_pictures.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <iterator>

namespace chip
{
	namespace
	{
		const int kCannot = -1; // the device doesn't have what it takes

		using Expected = std::function<Colour(int cell, bool isRight)>;

		// How many cells are not as they must be.
		int CountWrong(Painter& painter, const Expected& expected)
		{
			Painter::Seen seen;
			if (!painter.Read(seen))
			{
				return kCannot;
			}
			int wrong = 0;
			for (int cell = 0; cell < kCells; ++cell)
			{
				wrong +=
					!IsNear(seen.left[cell], expected(cell, false)) || !IsNear(seen.right[cell], expected(cell, true));
			}
			return wrong;
		}

		// How far a cell lies from the first.
		void PlaceOf(int cell, float place[2])
		{
			place[0] = float(cell % kCellsAcross) * 2 / kCellsAcross;
			place[1] = float(cell / kCellsAcross) * -2 / kCellsAcross;
		}

		int Fills(Painter& painter)
		{
			painter.PaintColours();
			return CountWrong(painter, [](int cell, bool) { return ColourOf(cell); });
		}

		// Models whose points are not equally far apart in memory, one after the other: Mali r36 to r41.
		int Models(Painter& painter)
		{
			const UINT kStrides[] = {20, 24, 32, 48};
			const int kModels = std::size(kStrides), kCellsOfModel = kCells / kModels;
			Held<IDirect3DVertexBuffer9> models[kModels];
			for (int model = 0; model < kModels; ++model)
			{
				const UINT stride = kStrides[model];
				BYTE* bytes;
				if (FAILED(painter.Device()->CreateVertexBuffer(kCellsOfModel * kCellVertices * stride,
						D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, models[model].Out(), nullptr)) ||
					FAILED(models[model]->Lock(0, 0, reinterpret_cast<void**>(&bytes), 0)))
				{
					return kCannot;
				}
				for (int i = 0; i < kCellsOfModel; ++i)
				{
					for (const Vertex& vertex : CellQuad(i * kModels + model, .5f))
					{
						memset(bytes, 0xff, stride); // (what lies between the points is no number)
						memcpy(bytes, &vertex, sizeof vertex);
						bytes += stride;
					}
				}
				models[model]->Unlock();
			}
			painter.Begin();
			for (int cell = 0; cell < kCells; ++cell)
			{
				const int model = cell % kModels;
				painter.Use(ColourOf(cell));
				painter.Device()->SetStreamSource(0, models[model], 0, kStrides[model]);
				painter.Device()->DrawPrimitive(D3DPT_TRIANGLELIST, cell / kModels * kCellVertices, kCellVertices / 3);
			}
			painter.Device()->SetStreamSource(0, nullptr, 0, 0);
			return CountWrong(painter, [](int cell, bool) { return ColourOf(cell); });
		}

		// One model many times, as the game's trees and crowds.
		int Instances(Painter& painter)
		{
			IDirect3DDevice9* const device = painter.Device();
			const D3DVERTEXELEMENT9 elements[] = {
				{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
				{0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
				{1, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1}, D3DDECL_END()};
			Held<IDirect3DVertexDeclaration9> declaration;
			Held<IDirect3DVertexShader9> program;
			Held<IDirect3DVertexBuffer9> model, places;
			Held<IDirect3DIndexBuffer9> indices;
			Vertex* vertices;
			float (*moved)[2];
			WORD* numbers;
			if (FAILED(device->CreateVertexDeclaration(elements, declaration.Out())) ||
				FAILED(device->CreateVertexShader(InstanceProgram(), program.Out())) ||
				FAILED(device->CreateVertexBuffer(
					kCellVertices * sizeof(Vertex), D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, model.Out(), nullptr)) ||
				FAILED(device->CreateVertexBuffer(kCells * sizeof *moved, D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC, 0,
					D3DPOOL_DEFAULT, places.Out(), nullptr)) ||
				FAILED(device->CreateIndexBuffer(kCellVertices * sizeof(WORD), D3DUSAGE_WRITEONLY, D3DFMT_INDEX16,
					D3DPOOL_DEFAULT, indices.Out(), nullptr)) ||
				FAILED(model->Lock(0, 0, reinterpret_cast<void**>(&vertices), 0)) ||
				FAILED(places->Lock(0, 0, reinterpret_cast<void**>(&moved), D3DLOCK_DISCARD)) ||
				FAILED(indices->Lock(0, 0, reinterpret_cast<void**>(&numbers), 0)))
			{
				return kCannot;
			}
			const std::vector<Vertex> quad = CellQuad(0, .5f);
			memcpy(vertices, quad.data(), quad.size() * sizeof(Vertex));
			for (int cell = 0; cell < kCells; ++cell)
			{
				PlaceOf(cell, moved[cell]);
			}
			for (WORD i = 0; i < kCellVertices; ++i)
			{
				numbers[i] = i;
			}
			model->Unlock();
			places->Unlock();
			indices->Unlock();

			painter.Begin();
			painter.Use(kYellow);
			device->SetVertexDeclaration(declaration);
			device->SetVertexShader(program);
			device->SetStreamSource(0, model, 0, sizeof(Vertex));
			device->SetStreamSource(1, places, 0, sizeof *moved);
			device->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | kCells);
			device->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 1);
			device->SetIndices(indices);
			device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, kCellVertices, 0, kCellVertices / 3);
			device->SetStreamSourceFreq(0, 1);
			device->SetStreamSourceFreq(1, 1);
			device->SetStreamSource(0, nullptr, 0, 0);
			device->SetStreamSource(1, nullptr, 0, 0);
			device->SetIndices(nullptr);
			return CountWrong(painter, [](int, bool) { return kYellow; });
		}

		// Another program while a state stays as it was: Arm's erratum 3809538, and Qualcomm before 512.800.
		int States(Painter& painter)
		{
			struct Case
			{
				std::function<void(int cell, Program one, Program another)> paint;
				Colour expected;
			};

			const auto paint = [&](Program program, int cell, float depth, const Colour& colour)
			{
				painter.Use(program);
				painter.Cell(cell, depth, colour);
			};
			const auto useStencil = [&](DWORD function, DWORD number, DWORD ifPassed)
			{
				painter.Set(D3DRS_STENCILENABLE, TRUE);
				painter.Set(D3DRS_STENCILFUNC, function);
				painter.Set(D3DRS_STENCILREF, number);
				painter.Set(D3DRS_STENCILPASS, ifPassed);
			};
			const Case cases[kCellsAcross] = {
				{[&](int cell, Program one, Program another) // the test of the depth
					{
						paint(one, cell, .2f, kRed);
						paint(another, cell, .8f, kGreen);
					},
					kRed},
				{[&](int cell, Program one, Program another) // not writing it
					{
						painter.Set(D3DRS_ZWRITEENABLE, FALSE);
						paint(one, cell, .2f, kRed);
						paint(another, cell, .3f, kBlue);
						painter.Set(D3DRS_ZWRITEENABLE, TRUE);
						paint(one, cell, .8f, kGreen);
					},
					kGreen},
				{[&](int cell, Program one, Program another) // how it is compared
					{
						painter.Set(D3DRS_ZFUNC, D3DCMP_ALWAYS);
						paint(one, cell, .2f, kRed);
						paint(another, cell, .8f, kGreen);
						painter.Set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
					},
					kGreen},
				{[&](int cell, Program one, Program another) // which side is left out
					{
						painter.Set(D3DRS_CULLMODE, D3DCULL_CW);
						paint(one, cell, .2f, kRed);
						paint(another, cell, .2f, kGreen);
						painter.Set(D3DRS_CULLMODE, D3DCULL_CCW);
					},
					kBlack},
				{[&](int cell, Program one, Program another) // what is done to the stencil
					{
						useStencil(D3DCMP_ALWAYS, 1, D3DSTENCILOP_REPLACE);
						paint(one, cell, .5f, kRed);
						useStencil(D3DCMP_ALWAYS, 1, D3DSTENCILOP_INCR);
						paint(another, cell, .5f, kBlue);
						paint(one, cell, .5f, kBlue);
						useStencil(D3DCMP_EQUAL, 3, D3DSTENCILOP_KEEP);
						paint(another, cell, .5f, kGreen);
						painter.Set(D3DRS_STENCILENABLE, FALSE);
					},
					kGreen},
				{[&](int cell, Program one, Program another) // which bits of it are written
					{
						painter.Set(D3DRS_STENCILWRITEMASK, 1);
						useStencil(D3DCMP_ALWAYS, 3, D3DSTENCILOP_REPLACE);
						paint(one, cell, .5f, kRed);
						paint(another, cell, .5f, kBlue);
						useStencil(D3DCMP_EQUAL, 1, D3DSTENCILOP_KEEP);
						paint(one, cell, .5f, kGreen);
						painter.Set(D3DRS_STENCILWRITEMASK, 0xff);
						painter.Set(D3DRS_STENCILENABLE, FALSE);
					},
					kGreen},
				{[&](int cell, Program one, Program another) // adding to what is there
					{
						painter.Set(D3DRS_ALPHABLENDENABLE, TRUE);
						painter.Set(D3DRS_SRCBLEND, D3DBLEND_ONE);
						painter.Set(D3DRS_DESTBLEND, D3DBLEND_ONE);
						paint(one, cell, .5f, kRed);
						paint(another, cell, .5f, kGreen);
						painter.Set(D3DRS_ALPHABLENDENABLE, FALSE);
					},
					kYellow},
				{[&](int cell, Program one, Program another) // which colours are written
					{
						painter.Set(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
						paint(one, cell, .5f, kWhite);
						paint(another, cell, .5f, kWhite);
						painter.Set(D3DRS_COLORWRITEENABLE, 0xf);
					},
					kRed},
			};
			painter.Begin();
			for (int cell = 0; cell < kCells; ++cell)
			{
				const bool isOtherWay = cell / kCellsAcross % 2;
				cases[cell % kCellsAcross].paint(cell, isOtherWay ? Program::kPlainToo : Program::kPlain,
					isOtherWay ? Program::kPlain : Program::kPlainToo);
			}
			return CountWrong(painter, [&](int cell, bool) { return cases[cell % kCellsAcross].expected; });
		}

		// Leaves: what is clear must not be there, neither in the colours nor in the depth. Half of the cells have the
		// holes made by the program, into two pictures; the other half by Direct3D's own test.
		int Leaves(Painter& painter)
		{
			const auto isByProgram = [](int cell)
			{
				return cell % 2 == 0;
			};
			painter.Begin(true);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Use(Program::kPlain);
				painter.Cell(cell, .9f, kRed);
				painter.Set(D3DRS_CULLMODE, D3DCULL_NONE); // (leaves have two sides)
				if (isByProgram(cell))
				{
					painter.Use(Program::kCutOut);
					painter.Use(ColourOf(cell), .5f);
				}
				else
				{
					painter.Use(Program::kPicture);
					painter.Set(D3DRS_ALPHATESTENABLE, TRUE);
					painter.Set(D3DRS_ALPHAREF, 0x80);
					painter.Set(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
				}
				painter.Cell(cell, .3f);
				painter.Set(D3DRS_ALPHATESTENABLE, FALSE);
				painter.Set(D3DRS_CULLMODE, D3DCULL_CCW);
				painter.Use(Program::kPlainToo);
				painter.Cell(cell, .6f, kBlue); // (behind the leaf, in front of what is behind it)
			}
			const auto leaf = [&](int cell)
			{
				return isByProgram(cell) ? ColourOf(cell) : kWhite;
			};
			int wrong = CountWrong(painter, [&](int cell, bool isRight) { return isRight ? kBlue : leaf(cell); });
			Painter::Seen second;
			if (wrong < 0 || !painter.Read(second, true))
			{
				return kCannot;
			}
			for (int cell = 0; cell < kCells; ++cell)
			{
				wrong += isByProgram(cell) && !IsNear(second.left[cell], ColourOf(cell).Swapped());
			}
			return wrong;
		}

		// A step that writes only depth, with holes in it: the shadow map, and an Adreno 740 with 512.676.
		int DepthAlone(Painter& painter)
		{
			painter.Begin();
			painter.Set(D3DRS_COLORWRITEENABLE, 0);
			painter.Use(Program::kCutOut);
			painter.Use(kRed, .5f);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .3f);
			}
			painter.Set(D3DRS_COLORWRITEENABLE, 0xf);
			painter.Use(Program::kPlain);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .6f, ColourOf(cell));
			}
			return CountWrong(painter, [](int cell, bool isRight) { return isRight ? ColourOf(cell) : kBlack; });
		}

		// Depth and stencil that are still wanted after something else was painted: Adreno 8xx.
		int DepthLater(Painter& painter)
		{
			const auto isMarked = [](int cell)
			{
				return cell % 3 == 0;
			};
			painter.Begin();
			painter.Set(D3DRS_STENCILENABLE, TRUE);
			painter.Set(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
			painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Set(D3DRS_STENCILREF, isMarked(cell));
				painter.Cell(cell, cell % 2 ? .3f : .7f, kRed);
			}
			painter.PaintElsewhere();
			painter.Set(D3DRS_STENCILENABLE, FALSE);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .1f, kWhite);
			}
			painter.GoOn();
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .5f, kGreen); // (before the far ones, behind the near ones)
			}
			painter.Set(D3DRS_STENCILENABLE, TRUE);
			painter.Set(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
			painter.Set(D3DRS_STENCILREF, 1);
			painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .1f, kBlue);
			}
			return CountWrong(
				painter, [&](int cell, bool) { return isMarked(cell) ? kBlue
													  : cell % 2     ? kRed
																	 : kGreen; });
		}

		// The game's lamps: marks in the stencil where a lamp reaches, then its light there, with the depth read as a
		// picture that is tested against at the same time. An Adreno 619 hung on it.
		int Lamps(Painter& painter)
		{
			const float kScene = .5f;
			painter.Begin();
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, kScene, kBlack);
			}
			painter.Set(D3DRS_ZWRITEENABLE, FALSE);
			painter.Set(D3DRS_STENCILENABLE, TRUE);
			for (int lamp = 0; lamp < kCellsAcross; ++lamp)
			{
				painter.Device()->SetTexture(0, nullptr);
				painter.Set(D3DRS_COLORWRITEENABLE, 0);
				painter.Set(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
				painter.Set(D3DRS_STENCILREF, 1);
				painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
				painter.Use(Program::kPlain);
				for (int cell = lamp; cell < kCells; cell += 2 * kCellsAcross)
				{
					painter.Cell(cell, .4f);
				}
				painter.Device()->SetTexture(0, painter.DepthPicture());
				painter.Set(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
				painter.Set(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
				painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_ZERO);
				painter.Use(Program::kPicture);
				for (int cell = lamp; cell < kCells; cell += kCellsAcross)
				{
					painter.Cell(cell, .45f);
				}
			}
			painter.Device()->SetTexture(0, nullptr);
			return CountWrong(
				painter, [&](int cell, bool) { return cell / kCellsAcross % 2 ? kBlack : Colour{kScene, 0, 0}; });
		}

		// The first number of a picture of one pixel, as it lies in memory, after painting a number over all of it.
		// false: it can't be painted or read.
		bool PaintNumber(Painter& painter, D3DFORMAT format, float number, int times, DWORD& seen)
		{
			IDirect3DDevice9* const device = painter.Device();
			Held<IDirect3DTexture9> picture;
			Held<IDirect3DSurface9> surface, readable;
			if (FAILED(device->CreateTexture(
					1, 1, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, picture.Out(), nullptr)) ||
				FAILED(picture->GetSurfaceLevel(0, surface.Out())) ||
				FAILED(device->CreateOffscreenPlainSurface(1, 1, format, D3DPOOL_SYSTEMMEM, readable.Out(), nullptr)))
			{
				return false;
			}
			painter.Begin();
			device->SetDepthStencilSurface(nullptr);
			device->SetRenderTarget(0, surface);
			device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
			painter.Set(D3DRS_ALPHABLENDENABLE, times > 1); // (they are added up)
			painter.Set(D3DRS_SRCBLEND, D3DBLEND_ONE);
			painter.Set(D3DRS_DESTBLEND, D3DBLEND_ONE);
			painter.Use({number, number, number});
			const Vertex all[3] = {{-1, 1, .5f, 0, 0}, {3, 1, .5f, 0, 0}, {-1, -3, .5f, 0, 0}};
			for (int i = 0; i < times; ++i)
			{
				device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, all, sizeof *all);
			}
			D3DLOCKED_RECT locked;
			if (FAILED(device->GetRenderTargetData(surface, readable)) ||
				FAILED(readable->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
			{
				return false;
			}
			memcpy(&seen, locked.pBits, sizeof seen);
			readable->UnlockRect();
			return true;
		}

		// The scene's brightness, which the game reads back, and light that adds up to more than a colour can hold.
		int Brightness(Painter& painter)
		{
			const float kBrightness = .4986f;
			const DWORD kFive = 0x4500; // as a half number
			DWORD brightness, light;
			if (!PaintNumber(painter, D3DFMT_R32F, kBrightness, 1, brightness) ||
				!PaintNumber(painter, D3DFMT_A16B16G16R16F, 2.5f, 2, light))
			{
				return kCannot;
			}
			float read;
			memcpy(&read, &brightness, sizeof read);
			return !(std::fabs(read - kBrightness) < 1e-4f) + ((light & 0xffff) != kFive);
		}

		int Directions(Painter& painter)
		{
			painter.Begin();
			painter.Use(Program::kDirection);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .5f);
			}
			return CountWrong(painter, [](int, bool) { return Colour{.6f, .8f, 0}; });
		}

		// Many pictures that are filled and used at once, as while a race is loaded.
		int Uploads(Painter& painter)
		{
			const UINT kPixels = 32;
			Held<IDirect3DTexture9> pictures[kCells];
			painter.Begin();
			painter.Use(Program::kPicture);
			for (int cell = 0; cell < kCells; ++cell)
			{
				const Colour colour = ColourOf(cell);
				D3DLOCKED_RECT locked;
				if (FAILED(painter.Device()->CreateTexture(
						kPixels, kPixels, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, pictures[cell].Out(), nullptr)) ||
					FAILED(pictures[cell]->LockRect(0, &locked, nullptr, 0)))
				{
					return kCannot;
				}
				const DWORD pixel = D3DCOLOR_COLORVALUE(colour.red, colour.green, colour.blue, 1);
				for (UINT y = 0; y < kPixels; ++y)
				{
					auto* const row = reinterpret_cast<DWORD*>(static_cast<BYTE*>(locked.pBits) + y * locked.Pitch);
					std::fill(row, row + kPixels, pixel);
				}
				pictures[cell]->UnlockRect(0);
				painter.Device()->SetTexture(0, pictures[cell]);
				painter.Cell(cell, .5f);
			}
			painter.Device()->SetTexture(0, nullptr);
			return CountWrong(painter, [](int cell, bool) { return ColourOf(cell); });
		}

		// A picture as the game's files have them, in the form that this chip gets it in: red, and blue that is clear.
		int PackedPictures(Painter& painter)
		{
			if (d3d9::g_dxtStorage == d3d9::DxtStorage::kUnpacked)
			{
				return 0;
			}
			const uint8_t kBlock[16] = {255, 0, // the alpha's ends; then for each pixel which of them, 3 bits
				0x40, 0x02, 0x24, 0x40, 0x02, 0x24, 0x00, 0xf8, 0x1f, 0x00, // red and blue; then 2 bits for each pixel
				0x50, 0x50, 0x50, 0x50};
			const UINT kPixels = 4;
			Held<IDirect3DTexture9> picture;
			D3DLOCKED_RECT locked;
			if (FAILED(painter.Device()->CreateTexture(
					kPixels, kPixels, 1, 0, D3DFMT_DXT5, D3DPOOL_MANAGED, picture.Out(), nullptr)) ||
				FAILED(picture->LockRect(0, &locked, nullptr, 0)))
			{
				return kCannot;
			}
			if (d3d9::g_dxtStorage == d3d9::DxtStorage::kAstc)
			{
				astc::FromDxt(dxt::Kind::kDxt5, kBlock, static_cast<uint8_t*>(locked.pBits));
			}
			else
			{
				memcpy(locked.pBits, kBlock, sizeof kBlock);
			}
			picture->UnlockRect(0);
			painter.Begin();
			painter.Device()->SetTexture(0, picture);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Set(D3DRS_ALPHATESTENABLE, FALSE);
				painter.Use(Program::kPlain);
				painter.Cell(cell, .9f, kGreen);
				painter.Set(D3DRS_ALPHATESTENABLE, cell % 2);
				painter.Set(D3DRS_ALPHAREF, 0x80);
				painter.Set(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
				painter.Use(Program::kPicture);
				painter.Cell(cell, .5f);
			}
			painter.Device()->SetTexture(0, nullptr);
			return CountWrong(painter,
				[](int cell, bool isRight)
				{
					const Colour clear = cell % 2 ? kGreen : kBlue;
					return isRight ? clear : kRed;
				});
		}

		// What is cut out must not leave a mark in the stencil: Mali and newer Adrenos, with the depth's test or its
		// writing off.
		int LeavesInStencil(Painter& painter)
		{
			painter.Begin();
			painter.Set(D3DRS_STENCILENABLE, TRUE);
			painter.Set(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
			painter.Set(D3DRS_STENCILREF, 1);
			painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
			painter.Set(D3DRS_ZWRITEENABLE, FALSE);
			painter.Use(Program::kCutOut);
			painter.Use(kRed, .5f);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Set(D3DRS_ZENABLE, cell % 2 ? D3DZB_TRUE : D3DZB_FALSE);
				painter.Cell(cell, .5f);
			}
			painter.Set(D3DRS_ZENABLE, D3DZB_TRUE);
			painter.Set(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
			painter.Set(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
			painter.Use(Program::kPlain);
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Cell(cell, .4f, kGreen);
			}
			return CountWrong(painter, [](int, bool isRight) { return isRight ? kBlack : kGreen; });
		}

		// A leaf in front of what was painted by the opposite test of the depth: Adreno 6xx.
		int LeavesInFront(Painter& painter)
		{
			painter.Begin();
			for (int cell = 0; cell < kCells; ++cell)
			{
				painter.Use(Program::kPlain);
				painter.Cell(cell, .5f, kRed);
				painter.Set(D3DRS_ZFUNC, D3DCMP_GREATEREQUAL);
				painter.Cell(cell, .8f, kBlue);
				painter.Set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				painter.Use(Program::kCutOut);
				painter.Use(ColourOf(cell), .5f);
				painter.Cell(cell, .3f);
			}
			return CountWrong(painter, [](int cell, bool isRight) { return isRight ? kBlue : ColourOf(cell); });
		}

		// All cells in one model, each with a bone that brings it to its place. Models stood still on an Adreno 660 and
		// 750: either the whole numbers in a point, or finding a bone by them.
		int Skins(Painter& painter, BYTE type)
		{
			struct SkinVertex
			{
				Vertex vertex;
				float bone; // or four bytes
			};

			IDirect3DDevice9* const device = painter.Device();
			const D3DVERTEXELEMENT9 elements[] = {
				{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
				{0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
				{0, 20, type, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BLENDINDICES, 0}, D3DDECL_END()};
			Held<IDirect3DVertexDeclaration9> declaration;
			Held<IDirect3DVertexShader9> program;
			if (FAILED(device->CreateVertexDeclaration(elements, declaration.Out())) ||
				FAILED(device->CreateVertexShader(SkinProgram(), program.Out())))
			{
				return kCannot;
			}
			std::vector<SkinVertex> model;
			float bones[kCells][4] = {};
			for (int cell = 0; cell < kCells; ++cell)
			{
				PlaceOf(cell, bones[cell]);
				for (const Vertex& vertex : CellQuad(0, .5f))
				{
					SkinVertex skinned = {vertex, float(cell)};
					if (type == D3DDECLTYPE_UBYTE4)
					{
						const BYTE bytes[4] = {BYTE(cell)};
						memcpy(&skinned.bone, bytes, sizeof bytes);
					}
					model.push_back(skinned);
				}
			}
			painter.Begin();
			painter.Use(kYellow);
			device->SetVertexDeclaration(declaration);
			device->SetVertexShader(program);
			device->SetVertexShaderConstantF(8, bones[0], kCells);
			device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, kCells * kCellVertices / 3, model.data(), sizeof(SkinVertex));
			return CountWrong(painter, [](int, bool) { return kYellow; });
		}

		// A program that writes one picture while there are two, added to what is there: Arm's erratum 4221390.
		int UnwrittenPicture(Painter& painter)
		{
			painter.Begin(true);
			painter.Set(D3DRS_ALPHABLENDENABLE, TRUE);
			painter.Set(D3DRS_SRCBLEND, D3DBLEND_ONE);
			painter.Set(D3DRS_DESTBLEND, D3DBLEND_ONE);
			for (const Colour& colour : {kRed, kGreen})
			{
				for (int cell = 0; cell < kCells; ++cell)
				{
					painter.Cell(cell, .5f, colour);
				}
			}
			return CountWrong(painter, [](int, bool) { return kYellow; });
		}

		// Pictures that come and go, each of another size: Arm's erratum 3786926.
		int ShortLivedPictures(Painter& painter)
		{
			const int kPictures = 6;
			IDirect3DDevice9* const device = painter.Device();
			int wrong = 0;
			for (int i = 0; i < kPictures; ++i)
			{
				DWORD seen;
				const Colour colour = ColourOf(i * 11);
				if (!PaintNumber(painter, D3DFMT_A8R8G8B8, colour.red, 1, seen))
				{
					return kCannot;
				}
				wrong += std::abs(int(seen & 0xff) - int(std::lround(colour.red * 255))) > 1;
				Held<IDirect3DTexture9> picture;
				Held<IDirect3DSurface9> surface;
				const UINT size = 16u << i;
				if (FAILED(device->CreateTexture(size, size / 2, 1, D3DUSAGE_RENDERTARGET,
						i % 2 ? D3DFMT_A16B16G16R16F : D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, picture.Out(), nullptr)) ||
					FAILED(picture->GetSurfaceLevel(0, surface.Out())))
				{
					return kCannot;
				}
				painter.Begin();
				device->SetDepthStencilSurface(nullptr);
				device->SetRenderTarget(0, surface);
				device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xffffffff, 1, 0);
				for (int cell = 0; cell < kCells; ++cell)
				{
					painter.Cell(cell, .5f, ColourOf(cell));
				}
				painter.GoOn();
				painter.Device()->SetTexture(0, picture);
				painter.Use(Program::kPicture);
				const Vertex all[3] = {{-1, 1, .5f, 0, 0}, {3, 1, .5f, 2, 0}, {-1, -3, .5f, 0, 2}};
				device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, all, sizeof *all);
				device->SetTexture(0, nullptr);
				wrong += CountWrong(painter, [](int cell, bool) { return ColourOf(cell); });
			}
			return wrong;
		}
	} // namespace

	// (the one that a chip hung on comes last: what is found before that counts)
	const std::vector<Probe>& Probes()
	{
		static const std::vector<Probe> probes = {{"fills", Fills}, {"models", Models}, {"instances", Instances},
			{"states", States}, {"leaves", Leaves}, {"leavesinstencil", LeavesInStencil},
			{"leavesinfront", LeavesInFront}, {"depthalone", DepthAlone}, {"depthlater", DepthLater},
			{"brightness", Brightness}, {"directions", Directions}, {"uploads", Uploads},
			{"skins",
				[](Painter& painter)
				{
					return Skins(painter, D3DDECLTYPE_UBYTE4);
				}},
			{"skinsbyfloat",
				[](Painter& painter)
				{
					return Skins(painter, D3DDECLTYPE_FLOAT1);
				}},
			{"unwritten", UnwrittenPicture}, {"shortlived", ShortLivedPictures}, {"random", RandomPictures},
			{"packed", PackedPictures}, {"lamps", Lamps, true}};
		return probes;
	}
} // namespace chip
