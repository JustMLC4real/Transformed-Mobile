#include "small_pictures.h"
#include "run.h"
#include <vector>

namespace d3d9
{
	namespace
	{
		const D3DFORMAT kFormat = D3DFMT_A8R8G8B8;
		const int kFramesLater = 3; // a copy is read, so that nothing has to wait for the video chip

		struct Copy
		{
			IDirect3DSurface9* onChip = nullptr;
			IDirect3DSurface9* inMemory = nullptr;
			D3DSURFACE_DESC of = {}; // the frame
			bool isTaken = false;

			bool Make(IDirect3DDevice9* device)
			{
				return onChip || (SUCCEEDED(device->CreateRenderTarget(kSmallWidth, kSmallHeight, kFormat,
									  D3DMULTISAMPLE_NONE, 0, FALSE, &onChip, nullptr)) &&
									 SUCCEEDED(device->CreateOffscreenPlainSurface(
										 kSmallWidth, kSmallHeight, kFormat, D3DPOOL_SYSTEMMEM, &inMemory, nullptr)));
			}

			void Forget()
			{
				for (IDirect3DSurface9** surface : {&onChip, &inMemory})
				{
					if (*surface)
					{
						(*surface)->Release();
						*surface = nullptr;
					}
				}
				isTaken = false;
			}

			void HandOver()
			{
				isTaken = false;
				D3DLOCKED_RECT locked;
				if (FAILED(inMemory->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
				{
					return;
				}
				std::vector<u32> pixels(kSmallWidth * kSmallHeight);
				for (int y = 0; y < kSmallHeight; ++y)
				{
					memcpy(&pixels[y * kSmallWidth], static_cast<const u8*>(locked.pBits) + y * locked.Pitch,
						kSmallWidth * sizeof(u32));
				}
				inMemory->UnlockRect();
				HostSmallPicture(pixels, float(of.Width) / float(of.Height));
			}
		};

		Copy s_copies[kFramesLater];
		int s_next;
		bool s_isWanted; // (a renderer may have to do the next frames another way first)
	} // namespace

	void TakeSmallPicture(IDirect3DDevice9* device, IDirect3DSurface9* frame)
	{
		Copy& copy = s_copies[s_next];
		s_next = (s_next + 1) % kFramesLater;
		if (copy.isTaken)
		{
			copy.HandOver();
		}
		s_isWanted = HostWantsSmallPicture() || s_isWanted;
		if (s_isWanted && copy.Make(device))
		{
			frame->GetDesc(&copy.of);
			copy.isTaken = SUCCEEDED(device->StretchRect(frame, nullptr, copy.onChip, nullptr, D3DTEXF_LINEAR)) &&
						   SUCCEEDED(device->GetRenderTargetData(copy.onChip, copy.inMemory));
			s_isWanted = !copy.isTaken;
		}
	}

	void ForgetSmallPictures()
	{
		for (Copy& copy : s_copies)
		{
			copy.Forget();
		}
	}
} // namespace d3d9
