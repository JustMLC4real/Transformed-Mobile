// A sound of the game's files (.wem, a kind of .wav), and reading its samples.
#pragma once
#include "block_decoder.h"
#include "package_file.h"
#include "vorbis_decoder.h"
#include <cstddef>
#include <memory>
#include <vector>

namespace sound
{
	struct Wave
	{
		std::shared_ptr<const FilePart> part; // the file, when it isn't in a bank
		unsigned format = 0; // as in a .wav: a WaveFormat
		unsigned channels = 0, rate = 0;
		uint32_t samples = 0; // of each channel
		bool hasLoop = false;
		uint32_t loopBegin = 0, loopEnd = 0; // the part that is repeated, when the bank asks for that

		// false: damaged, or of a kind that the game doesn't have. The file must stay where it is.
		bool Open(const uint8_t* file, size_t size, const CodebookSet& books);

		std::unique_ptr<BlockDecoder> MakeDecoder() const;

	private:
		struct Chunks;

		bool OpenVorbis(const Chunks& chunks, const CodebookSet& books);

		const uint8_t* m_data = nullptr;
		size_t m_size = 0;
		VorbisStream m_vorbis;
	};

	// Reads a wave from its start on, or from any sample.
	class WaveReader
	{
	public:
		explicit WaveReader(std::shared_ptr<const Wave> wave);

		const Wave& GetWave() const { return *m_wave; }

		uint32_t Position() const { return m_position; } // the next sample

		const BlockDecoder& Decoder() const { return *m_decoder; }

		void Seek(uint32_t sample);

		// The next frames, the wave's channels in turn. Gives how many there were: less than asked at the end.
		unsigned Read(float* to, unsigned frames);

	private:
		std::shared_ptr<const Wave> m_wave;
		std::unique_ptr<BlockDecoder> m_decoder;
		uint32_t m_position = 0;
		uint32_t m_framesToSkip = 0;  // of what is unpacked next
		std::vector<float> m_block;   // unpacked
		unsigned m_blockPosition = 0; // the first frame of it that is still to be read
	};
} // namespace sound
