#pragma once
// Not in the original: the touch buttons' pictures of the iOS version, for the Android version. They are not part of the
// game's files: the app makes touch_ios.tex on the device from the player's own copy of the iOS version
// (android-port/host/art/touch_buttons.cpp), and it lies in the game's folder. It is one texture pack (TexturePack in
// ST_EmTextureManager.cpp) after a mark and the place of its pictures, in the layout of the game's own files. Without the
// file the buttons keep the Windows version's pictures.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "ST_TexturePack.h"

namespace TouchPictures
{
	const unsigned int kFirst = 0x70550000;  // a picture's name: kFirst + its kind * 256 + its frame (TouchLayout.h)
	const unsigned int kHudPicture = 0xE29E45F5;  // DESC_Bubble_Blue: the pack with it is the race HUD's

	// the pack, or 0; read once and kept
	inline char* Pack()
	{
		static char* s_pack = 0;
		static bool s_read = false;
		if (s_read)
		{
			return s_pack;
		}
		s_read = true;
		FILE* const file = fopen("touch_ios.tex", "rb");
		if (file == 0)
		{
			OutputDebugStringA("touch_ios.tex is missing: the touch buttons keep the Windows pictures\n");
			return 0;
		}
		fseek(file, 0, SEEK_END);
		const unsigned int size = static_cast<unsigned int>(ftell(file));
		fseek(file, 0, SEEK_SET);
		char* const data = new char[size];
		const bool whole = size > 64 && fread(data, 1, size, file) == size && memcmp(data, "TIOS", 4) == 0;
		fclose(file);

		// The file: the mark, the place of the pictures, how many there are and in how many packages (one), the package's
		// address (unused), the pictures' entries, the package (its address, unused, and its size), and the .dds itself.
		const unsigned int kEntrySize = sizeof(Siff::EMTexture::TextureEntry), kEntries = 20;
		const unsigned int* const words = reinterpret_cast<const unsigned int*>(data);
		const unsigned int dds = whole ? words[1] : 0;
		if (!whole || (dds & 3) != 0 || dds < 64 || dds > size || words[3] != 1 || dds != kEntries + words[2] * kEntrySize + 8 ||
			words[dds / 4 - 1] != size - dds)
		{
			OutputDebugStringA("touch_ios.tex is damaged: the touch buttons keep the Windows pictures\n");
			delete[] data;
			return 0;
		}
		Siff::EMTexture::Texture* const package = new Siff::EMTexture::Texture;
		package->m_pDds = reinterpret_cast<const unsigned char*>(data + dds);
		package->m_ddsSize = size - dds;
		s_pack = new char[offsetof(Siff::EMTexture::TexturePack, m_textures) + words[2] * kEntrySize];
		Siff::EMTexture::TexturePack* const pack = reinterpret_cast<Siff::EMTexture::TexturePack*>(s_pack);
		pack->m_numTextures = words[2];
		pack->m_numPackages = 1;
		pack->m_pPackages = package;
		memcpy(pack->m_textures, data + kEntries, words[2] * kEntrySize);
		return s_pack;
	}
}
