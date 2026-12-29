// Small copies of the frames that the game shows, for who looks after them (app/picture_check.h).
#pragma once
#include <d3d9.h>

namespace d3d9
{
	// Before a frame is shown: takes a copy when one is wanted, and hands over those that are ready.
	void TakeSmallPicture(IDirect3DDevice9* device, IDirect3DSurface9* frame);

	void ForgetSmallPictures(); // before the device is reset
} // namespace d3d9
