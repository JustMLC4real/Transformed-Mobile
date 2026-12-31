#include "wave.h"
#include "ima_adpcm.h"
#include <algorithm>
#include <cstring>

namespace sound
{
	namespace
	{
		enum WaveFormat : unsigned
		{
			kIma = 2,
			kVorbis = 0xffff
		};

		template <class T>
		T ReadAt(const uint8_t* from)
		{
			T value;
			memcpy(&value, from, sizeof(T));
			return value;
		}
	} // namespace

	struct Wave::Chunks
	{
		const uint8_t* format = nullptr;
		size_t formatSize = 0;
		const uint8_t* data = nullptr;
		size_t dataSize = 0;
		const uint8_t* loops = nullptr; // when there is one

		Chunks(const uint8_t* file, size_t size)
		{
			const size_t kHead = 8; // a chunk's name and size
			for (size_t offset = 12; offset + kHead <= size;)
			{
				const char* const name = reinterpret_cast<const char*>(file + offset);
				const uint32_t chunkSize = ReadAt<uint32_t>(file + offset + 4);
				const uint8_t* const chunk = file + offset + kHead;
				if (!memcmp(name, "fmt ", 4))
				{
					format = chunk;
					formatSize = chunkSize;
				}
				else if (!memcmp(name, "data", 4))
				{
					data = chunk;
					dataSize = std::min<size_t>(chunkSize, size - offset - kHead);
				}
				else if (!memcmp(name, "smpl", 4) && chunkSize >= 60 && ReadAt<uint32_t>(chunk + 28))
				{
					loops = chunk;
				}
				offset += kHead + size_t(chunkSize);
			}
		}
	};

	bool Wave::Open(const uint8_t* file, size_t size, const CodebookSet& books)
	{
		if (size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4))
		{
			return false;
		}
		const Chunks chunks(file, size);
		if (!chunks.format || !chunks.data || chunks.formatSize < 16)
		{
			return false;
		}
		m_data = chunks.data;
		m_size = chunks.dataSize;
		format = ReadAt<uint16_t>(chunks.format);
		channels = ReadAt<uint16_t>(chunks.format + 2);
		rate = ReadAt<uint32_t>(chunks.format + 4);
		if (!channels || channels > 2 || !rate)
		{
			return false;
		}
		if (chunks.loops)
		{
			hasLoop = true;
			loopBegin = ReadAt<uint32_t>(chunks.loops + 44);
			loopEnd = ReadAt<uint32_t>(chunks.loops + 48) + 1;
		}
		if (format == kIma)
		{
			const unsigned blockBytes = kImaBlockBytes * channels;
			samples = uint32_t(m_size / blockBytes * kImaBlockSamples);
			return ReadAt<uint16_t>(chunks.format + 12) == blockBytes;
		}
		return format == kVorbis && OpenVorbis(chunks, books);
	}

	// Wwise's own numbers come after those that every .wav has.
	bool Wave::OpenVorbis(const Chunks& chunks, const CodebookSet& books)
	{
		if (chunks.formatSize < 0x42)
		{
			return false;
		}
		const uint8_t* const numbers = chunks.format + 0x18;
		samples = ReadAt<uint32_t>(numbers);
		const uint32_t kind = ReadAt<uint32_t>(numbers + 4);
		const uint32_t setupOffset = ReadAt<uint32_t>(numbers + 0x10);
		const uint32_t packetsOffset = ReadAt<uint32_t>(numbers + 0x14);
		const uint8_t shortPower = numbers[0x28], longPower = numbers[0x29];
		if (setupOffset + 2 > m_size || packetsOffset > m_size)
		{
			return false;
		}
		m_vorbis.hasFullPackets = kind == 0x4a || kind == 0x4b || kind == 0x69 || kind == 0x70;
		m_vorbis.packets = m_data + packetsOffset;
		m_vorbis.end = m_data + m_size;
		const uint8_t* const setup = m_data + setupOffset; // its size, and then the setup itself
		return m_vorbis.setup.Read(setup + 2, ReadAt<uint16_t>(setup), channels, shortPower, longPower, books);
	}

	std::unique_ptr<BlockDecoder> Wave::MakeDecoder() const
	{
		if (format == kIma)
		{
			return std::make_unique<ImaDecoder>(m_data, m_size, channels);
		}
		return std::make_unique<VorbisDecoder>(m_vorbis);
	}

	WaveReader::WaveReader(std::shared_ptr<const Wave> wave) : m_wave(std::move(wave)), m_decoder(m_wave->MakeDecoder())
	{
	}

	void WaveReader::Seek(uint32_t sample)
	{
		m_block.clear();
		m_blockPosition = 0;
		m_position = std::min(sample, m_wave->samples);
		m_framesToSkip = m_decoder->Seek(m_position);
	}

	unsigned WaveReader::Read(float* to, unsigned frames)
	{
		const unsigned channels = m_wave->channels;
		unsigned done = 0;
		while (done < frames && m_position < m_wave->samples)
		{
			const unsigned ready = unsigned(m_block.size() / channels) - m_blockPosition;
			if (!ready)
			{
				if (!m_decoder->Next(m_block))
				{
					m_block.clear();
					m_blockPosition = 0;
					break;
				}
				m_blockPosition = std::min(unsigned(m_block.size() / channels), m_framesToSkip);
				m_framesToSkip -= m_blockPosition;
				continue;
			}
			const unsigned count = std::min({ready, frames - done, m_wave->samples - m_position});
			memcpy(to + done * channels, &m_block[m_blockPosition * channels], count * channels * sizeof(float));
			m_blockPosition += count;
			m_position += count;
			done += count;
		}
		return done;
	}
} // namespace sound
