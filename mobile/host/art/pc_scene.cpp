// A screen of the Windows version: one zlib stream in its Frontend pack, with DDS pictures inside.
#include "packs.h"
#include "scene.h"
#include <cstdio>

namespace art
{
	PcScene::PcScene(const std::string& data, const Bytes& list, const std::string& name) : Scene(kScreenAspect)
	{
		const size_t kHead = 72;
		PackedFile place;
		if (!FindInPack(list, "ui/frontend/" + name + ".stz", place))
		{
			Fail(name + " is not in this PC version");
		}
		char extension[16];
		snprintf(extension, sizeof(extension), ".M%02u", place.part);
		const Bytes packed = ReadFile(data + "/Frontend" + extension, place.offset, place.size);
		At(packed, 0, kHead + 1);
		ReadChunks(Inflate(&packed[kHead], packed.size() - kHead));

		const Bytes& pictures = chunks["PTEX"];
		const uint32_t count = ReadU32(pictures, 0), sheets = ReadU32(pictures, 4), sheetList = ReadU32(pictures, 8);
		for (uint32_t i = 0; i < sheets; ++i)
		{
			m_sheetParts.push_back(
				{ReadU32(pictures, sheetList + 8ull * i), ReadU32(pictures, sheetList + 8ull * i + 4)});
		}
		for (uint32_t i = 0; i < count; ++i)
		{
			const size_t record = 12 + 40ull * i;
			PlaceOnSheet onSheet;
			for (int k = 0; k < 8; ++k)
			{
				onSheet.corners[k] = ReadFloat(pictures, record + 4 + 4 * k);
			}
			onSheet.sheet = ReadU32(pictures, record + 36);
			m_places[ReadU32(pictures, record)] = onSheet;
		}
	}

	Sheet PcScene::UnpackSheet(uint32_t number) const
	{
		if (number >= m_sheetParts.size())
		{
			Fail("a sheet is missing in the PC version");
		}
		const Part& part = m_sheetParts[number];
		const uint8_t* const data = At(chunks.at("PTEX"), part.offset, part.size);
		return UnpackDds(Bytes(data, data + part.size));
	}
} // namespace art
