#include "MobilePauseScenes.h"

#ifdef SASRT_MOBILE
#include "ErrorHandlingManager.h"
#include "RaceNetworkManager.h"
#include "ToolSceneManager.h"
#include "Libraries/Race/Source/Frontend/cFrontEndScene.h"
#include "Libraries/Race/Source/Frontend/cTouchAreaList.h"
#include "Libraries/Race/Source/Frontend/cTouchMenuHelper.h"
#include "Libraries/Race/Source/RacingGame/cFrontEndManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SceneManager.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffLoader.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffScreenFit.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/TextObject.h"
#include "Libraries/SeSumoTool/SumoTool/Siff/SiffFont.h"
#include "Libraries/DataConvert/Common/DataConvert.h"
#include "Libraries/Race/Source/SiffLoaderClass.h"
#include "Libraries/SumoPlatform/Common/SumoPlatform.h"
#include "Libraries/SumoPlatform/Common/SumoPlatform.inl"
#include "Libraries/SumoPlatform/Common/SumoPlatformLanguage.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace
{
	// pause_ios.bin: a mark, the number of parts, and of each part the place and size of its data and of the list of its
	// addresses. A part is a file as the game has them itself (SiffLoader).
	struct Part
	{
		unsigned int m_data;
		unsigned int m_dataSize;
		unsigned int m_relocations;
		unsigned int m_relocationsSize;
	};

	struct Header
	{
		char m_mark[4]; // "PIOS"
		unsigned int m_partCount;
		Part m_parts[1]; // m_partCount of them
	};

	// The screens come from two files of the iOS version, the pause menu itself and the options. First their scenes, then
	// for each language (in GetLanguage's order) their texts.
	const unsigned int kFileCount = 2;
	const unsigned int kLanguageCount = 5;
	const unsigned int kPartCount = kFileCount * (1 + kLanguageCount);

	const float kWidth = 1024.0f;
	const float kHeight = 768.0f;

	char* ReadFile(const char* name, unsigned int& size)
	{
		FILE* const file = fopen(name, "rb");
		if (file == 0)
		{
			return 0;
		}
		fseek(file, 0, SEEK_END);
		size = static_cast<unsigned int>(ftell(file));
		fseek(file, 0, SEEK_SET);
		char* data = new char[size];
		if (fread(data, 1, size, file) != size)
		{
			delete[] data;
			data = 0;
		}
		fclose(file);
		return data;
	}

	bool IsWhole(const char* data, unsigned int size)
	{
		if (size < sizeof(Header) + sizeof(Part) * (kPartCount - 1))
		{
			return false;
		}
		const Header* const header = reinterpret_cast<const Header*>(data);
		if (memcmp(header->m_mark, "PIOS", 4) != 0 || header->m_partCount != kPartCount)
		{
			return false;
		}
		for (unsigned int i = 0; i < kPartCount; ++i)
		{
			const Part& part = header->m_parts[i];
			if (part.m_data > size || part.m_dataSize > size - part.m_data ||
				part.m_relocations > size || part.m_relocationsSize > size - part.m_relocations)
			{
				return false;
			}
		}
		return true;
	}

	unsigned int GetLanguage()
	{
		switch (SumoPlatform::GetInstance()->m_language)
		{
		case SumoPlatformLanguage_French:
			return 1;
		case SumoPlatformLanguage_German:
			return 2;
		case SumoPlatformLanguage_Italian:
			return 3;
		case SumoPlatformLanguage_Spanish:
			return 4;
		default:
			return 0; // English
		}
	}

	void Link(const char* data, const Part& part, SiffLoadSet* loadSet)
	{
		DataConvert::SumoToolFile file = {};
		DataConvert::Failure failure;
		DataConvert::ConvertSumoTool(data + part.m_data, part.m_dataSize, data + part.m_relocations, part.m_relocationsSize, file, &failure);
		if (failure.m_error != DataConvert::kError_None)
		{
			char text[160];
			sprintf_s(text, "pause_ios.bin: %s in chunk %x at %x\n", DataConvert::GetErrorText(failure.m_error), failure.m_chunk, failure.m_offset);
			OutputDebugStringA(text);
		}
		if (file.m_pData != 0)
		{
			// (its data stays for as long as the game runs; the list of addresses is done with)
			g_SiffLoader_ChunkHandlers.LinkFile(file.m_pData, file.m_size, file.m_pRelocs, file.m_relocsSize, false, loadSet, SiffScreenFit::kMobileFile);
			delete[] file.m_pRelocs;
		}
	}
}

namespace MobilePauseScenes
{
	bool Load()
	{
		static bool s_read = false;
		static bool s_loaded = false;
		if (s_read)
		{
			return s_loaded;
		}
		s_read = true;
		unsigned int size = 0;
		char* const data = ReadFile("pause_ios.bin", size);
		if (data == 0 || !IsWhole(data, size))
		{
			OutputDebugStringA("pause_ios.bin is missing or damaged: the pause menu stays the Windows one\n");
			delete[] data;
			return false;
		}
		const Header* const header = reinterpret_cast<const Header*>(data);
		const unsigned int texts = kFileCount * (1 + GetLanguage());
		for (unsigned int i = 0; i < kFileCount; ++i)
		{
			SiffLoadSet* const loadSet = new SiffLoadSet;
			Link(data, header->m_parts[i], loadSet);
			Link(data, header->m_parts[texts + i], loadSet);
		}
		delete[] data;
		s_loaded = true;
		return true;
	}

	void Create(unsigned int scene, unsigned int renderList)
	{
		CSceneEntry* const entry = ToolSceneManager()->m_scenes.Find(scene);
		if (entry == 0 || entry->m_created)
		{
			return;
		}
		const float across = SiffScreenFit::MobileScale();
		const float down = across * kHeight / kWidth * SiffScreenFit::kDesignAspect;
		float* const fit = entry->m_transforms[2].m_matrix;
		fit[0] = across;
		fit[2] = (1.0f - across) * 0.5f;
		fit[4] = down;
		fit[5] = (1.0f - down) * 0.5f;
		// and back, for touches (cTouchMenuHelper::UpdateArea, which moves the y itself)
		float* const back = entry->m_transforms[3].m_matrix;
		back[0] = 1.0f / across;
		back[2] = (1.0f - 1.0f / across) * 0.5f;
		back[4] = 1.0f / down;
		ToolSceneManager()->CreateScene(scene, true, renderList);
		for (unsigned int i = 0; i < *entry->m_pNumObjects; ++i)
		{
			// (the screens slide in from the edge of the display, not from that of the 16:9 area)
			SumoTool_ShowBesideArea(entry->m_pObjects[i].m_pEntry->m_id);
		}
	}

	void Kill(unsigned int scene)
	{
		if (ToolSceneManager()->IsSceneCreated(scene))
		{
			ToolSceneManager()->KillScene(scene);
		}
	}

	void Play(unsigned int object, unsigned int from, unsigned int to, bool withChildren)
	{
		ToolSceneManager()->PlayObjectAnimByHash(object, from, to, PLAYBACK_LINEAR, withChildren);
	}

	void PlaySound(int sound)
	{
		cFrontEndScene::PlaySound(sound, OutputRouting_Main);
	}

	void ClearAreas()
	{
		cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchAreaList->Clear();
	}

	void AddArea(unsigned int object, unsigned int area)
	{
		cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchAreaList->AddArea(object, area, ::cTouchMenuArea::AreaType_Touch, TouchArea::kFlag_WhileShown);
	}

	void StartTouch(ITouchMenu* listener)
	{
		cTouchMenuHelper* const touch = cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchHelperPtr;
		touch->SetDefaultPadAndTracker();
		touch->m_pListener = listener;
		touch->Start();
	}

	void StopTouch(ITouchMenu* listener)
	{
		cTouchMenuHelper* const touch = cFrontEndManager::ms_pSE_RTTI_SINGLETON->m_pTouchHelperPtr;
		if (touch->m_pListener == listener)
		{
			touch->m_pListener = 0;
			ClearAreas();
		}
	}

	void Place(unsigned int object, float x, float y)
	{
		const CObjectEntry* const entry = ToolSceneManager()->GetSumoObject(object);
		if (entry == 0)
		{
			return;
		}
		CKeyFrameEntry* const frames = entry->m_pKeyFrames;
		for (unsigned int i = 0; i < frames->m_count; ++i)
		{
			frames->m_pFrames[i].m_x = x / kWidth;
			frames->m_pFrames[i].m_y = y / kHeight;
		}
	}

	void WidenTextBox(unsigned int text, unsigned int box, float width)
	{
		CTextObject* const entry = static_cast<CTextObject*>(ToolSceneManager()->GetSumoObject(text));
		const CObjectEntry* const boxEntry = ToolSceneManager()->GetSumoObject(box);
		if (entry == 0 || boxEntry == 0 || entry->m_pRecord->m_pFont == 0)
		{
			return;
		}
		CKeyFrameEntry* const frames = boxEntry->m_pKeyFrames;
		for (unsigned int i = 0; i < frames->m_count; ++i)
		{
			Siff::KeyFrame::KeyFrameData& frame = frames->m_pFrames[i];
			frame.m_x -= (width / kWidth - frame.m_scaleX) * 0.5f;
			frame.m_scaleX = width / kWidth;
		}
		// the renderer holds it against the text's width in the font's own units; some room at the sides, for the letters
		// come out a little wider than the sum of their widths
		const float room = width * 0.92f;
		Siff::Object::TextObject* const record = entry->m_pRecord;
		record->m_shrinkToFit = true;
		record->m_fitWidth = room / kWidth / (record->m_pFont->m_scaleX * kWidth);
	}

	float FromAreaX(float x)
	{
		return ((x - 0.5f) / SiffScreenFit::MobileScale() + 0.5f) * kWidth;
	}
}
#endif
