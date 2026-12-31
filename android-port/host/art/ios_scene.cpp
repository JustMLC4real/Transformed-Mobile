// A screen of the iOS version (a .sip file): several zlib streams, with JPEG XR and PowerVR pictures apart from the
// rest.
#include "scene.h"
#include <algorithm>
#include <cmath>
#include <unistd.h>

namespace art
{
	namespace
	{
		const uint32_t kJpegXr = 7;

		std::string KeptName(const std::string& name)
		{
			return name.substr(name.find('/') + 1) + ".sip"; // (Art.java)
		}

		// The streams lie three at a time through each other, in turns of 32 KB; when one is complete, the next takes
		// its place.
		std::vector<Bytes> SplitStreams(const Bytes& file)
		{
			const size_t kTurn = 32768;
			std::vector<uint32_t> sizes;
			for (size_t at = 48; ReadU32(file, at); at += 4)
			{
				sizes.push_back(ReadU32(file, at));
			}
			std::vector<Bytes> streams(sizes.size());
			size_t at = ReadU32(file, 8), next = 3;
			std::vector<size_t> inTurn = {0, 1, 2};
			for (bool isDone = false; !isDone;)
			{
				isDone = true;
				for (size_t& stream : inTurn)
				{
					if (stream >= streams.size())
					{
						continue;
					}
					const size_t size = std::min(kTurn, sizes[stream] - streams[stream].size());
					Append(streams[stream], At(file, at, size), size);
					at += size;
					if (streams[stream].size() == sizes[stream])
					{
						stream = next++;
					}
					isDone = false;
				}
			}
			return streams;
		}
	} // namespace

	bool IosScene::IsKept(const std::string& folder, const std::string& name)
	{
		return access((folder + "/" + KeptName(name)).c_str(), R_OK) == 0;
	}

	IosScene::IosScene(const std::string& folder, const std::string& name) : Scene(kSceneAspect)
	{
		const Bytes file = ReadFile(folder + "/" + KeptName(name));
		const std::vector<Bytes> streams = SplitStreams(file);
		const size_t ofScene = *At(file, 28, 1),
					 ofPictures = *At(file, 36, 1); // the rest are the places of the addresses
		if (ofScene + ofPictures > streams.size())
		{
			Fail("a file of the iOS version is damaged");
		}
		Bytes scene, places;
		for (size_t i = 0; i < streams.size(); ++i)
		{
			Bytes& to = i < ofScene ? scene : i < ofScene + ofPictures ? m_sheetData : places;
			Append(to, Inflate(streams[i].data(), streams[i].size()));
		}
		ReadRelocations(places);
		ReadChunks(scene);

		const Bytes& pictures = chunks["PTEX"];
		const uint32_t sheets = ReadU32(pictures, 0), count = ReadU32(pictures, 4);
		for (uint32_t i = 0; i < sheets; ++i)
		{
			m_sheetParts.push_back(Read<Part>(pictures, 12 + 32ull * i));
		}
		for (uint32_t i = 0; i < count; ++i)
		{
			const size_t record = 8 + 32ull * sheets + 56ull * i;
			PlaceOnSheet onSheet;
			for (int k = 0; k < 8; ++k)
			{
				onSheet.corners[k] = ReadFloat(pictures, record + 4 + 4 * k);
			}
			onSheet.sheet = ReadU32(pictures, record + 36);
			m_places[ReadU32(pictures, record)] = onSheet;
		}
	}

	void IosScene::ReadRelocations(const Bytes& data)
	{
		size_t at = 0;
		while (at + 20 <= data.size())
		{
			const uint32_t size = ReadU32(data, at + 4), used = ReadU32(data, at + 8);
			if (size < 16 || used < 4)
			{
				break;
			}
			const uint8_t* const ofChunk = At(data, at + 16, used); // the chunk's name, then the places
			relocations[std::string(ofChunk, ofChunk + 4)].assign(ofChunk + 4, ofChunk + used);
			at += size;
		}
	}

	Sheet IosScene::UnpackSheet(uint32_t number) const
	{
		if (number >= m_sheetParts.size())
		{
			Fail("a sheet is missing in the iOS version");
		}
		const Part& part = m_sheetParts[number];
		if (part.width < 16 || part.height < 16 || part.width > 4096 || part.height > 4096)
		{
			Fail("a sheet of the iOS version has an odd size");
		}
		const uint8_t* const start = At(m_sheetData, part.offset, part.size);
		const Bytes data(start, start + part.size);
		return part.kind == kJpegXr ? UnpackJpegXr(data, part.width, part.height)
									: UnpackPvrtc4(data, part.width, part.height);
	}
} // namespace art
