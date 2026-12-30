#pragma once
// Not in the original: a file with screens of the iOS version, hud_ios.bin and intro_ios.bin (HudOverlay.h). The app makes
// them on the device (android-port/host/art/race_screen.cpp), with the data in the layouts of the game's own files: the
// places of the addresses are listed, and an address is a place in the file. DataConvert::ConvertScreenFile gives it this
// build's layouts.
#include "SiffFont.h"
#include "SiffKeyFrame.h"

namespace ScreenFile
{
	// what hangs in the screen by itself
	struct Root
	{
		unsigned int m_id;
		int m_side;
		unsigned int m_keyFrames;
	};

	// what the Windows version says, and the iOS version
	struct TextPair
	{
		const char* m_pWindows;
		const char* m_pMobile;
	};

	struct Header
	{
		char m_mark[4];  // "HIOS"
		unsigned int m_size;
		const unsigned int* m_pFixups;  // the places of the addresses, but for those in this header
		unsigned int m_fixupCount;
		Siff::Object::Header* m_pLibrary;
		CKeyFrameEntry* m_pKeyFrames;
		unsigned int m_keyFrameCount;
		Siff::Font::Header* m_pFonts;
		const Root* m_pRoots;
		unsigned int m_rootCount;
		unsigned int m_mainObject;  // POS_GROUP: the library with it is the race HUD's
		float m_noticeLetters;  // the width of the iOS version's own letters in a notice, to these
		unsigned int m_firstKeyFrame;  // the names of the key frame lists, from here on
		const TextPair* m_pTexts;
		unsigned int m_textCount;
		unsigned int m_pad;
	};
}
