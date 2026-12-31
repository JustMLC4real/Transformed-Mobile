// Decodes every sound of a package and says how it went; for sound_test.py. Nothing is heard.
//
// usage: decoder_test <the game's program> <file.pck> [the id of a sound to write as out.wav]
#include "../host/sound/inverse_mdct.h"
#include "../host/sound/wave.h"
#include "sound_files.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

namespace
{
	const int kMostTold = 5; // of each kind of mistake

	float RandomNumber()
	{
		return rand() / float(RAND_MAX) - 0.5f;
	}

	// Against the sum that the transform stands for, by which it would take far too long.
	void TestTransform()
	{
		const int kSize = 256, kFrequencies = kSize / 2;
		std::vector<float> frequencies(kFrequencies), samples(kSize);
		for (float& frequency : frequencies)
		{
			frequency = RandomNumber();
		}
		sound::InverseMdct transform;
		transform.Make(kSize);
		transform.Transform(frequencies.data(), samples.data());
		double worst = 0;
		for (int i = 0; i < kSize; ++i)
		{
			double sum = 0;
			for (int k = 0; k < kFrequencies; ++k)
			{
				sum += frequencies[k] * cos(M_PI / (2 * kSize) * (2 * i + 1 + kFrequencies) * (2 * k + 1));
			}
			worst = std::max(worst, fabs(sum - samples[i]));
		}
		printf("turn: worst difference %g\n", worst);
	}

	void TestCodebooks(const sound::CodebookSet& set)
	{
		int bad = 0;
		for (unsigned i = 0; i < sound::CodebookSet::kBooks; ++i)
		{
			sound::BitReader bits(set.data + set.offsets[i], set.offsets[i + 1] - set.offsets[i]);
			sound::Codebook book;
			if (!book.Read(bits) || !bits.IsUsedUp())
			{
				++bad;
			}
		}
		// (About a hundred have bytes left over, which does no harm.)
		printf("books: %d of %u wrong\n", bad, sound::CodebookSet::kBooks);
	}

	class DecoderTest
	{
	public:
		DecoderTest(const sound::CodebookSet& books, uint32_t written) : m_books(books), m_written(written) {}

		void Test(uint32_t id, const sound::Media& media)
		{
			++m_sounds;
			const std::shared_ptr<const sound::Wave> wave = sound::OpenWave(media, m_books);
			if (!wave)
			{
				if (m_unopened++ < kMostTold)
				{
					printf("%u does not open, size %zu\n", id, media.size);
				}
				return;
			}
			++m_kinds[{wave->format, wave->rate}];

			const auto begin = Clock::now();
			sound::WaveReader reader(wave);
			std::vector<float> samples(size_t(wave->samples) * wave->channels);
			const unsigned got = reader.Read(samples.data(), wave->samples);
			m_spent += Clock::now() - begin;
			m_seconds += wave->samples / double(wave->rate);
			m_blocks += reader.Decoder().m_blocks;
			m_blocksNotUsedUp += reader.Decoder().m_blocksNotUsedUp;
			AddToSum(id, samples);

			if (got != wave->samples && m_tooShort++ < kMostTold)
			{
				printf("%u format %x: %u of %u samples\n", id, wave->format, got, wave->samples);
			}
			TestPeak(id, *wave, samples);
			TestJump(id, *wave, samples, reader);
			if (id == m_written)
			{
				Write(*wave, samples);
			}
		}

		bool Report() const
		{
			for (const auto& kind : m_kinds)
			{
				printf("format %x at %u: %d\n", kind.first.first, kind.first.second, kind.second);
			}
			printf(
				"%d sounds, %.0f s decoded in %.1f s; %d unopened, %d too short, %d too loud, %d wrong after a jump; "
				"packets with bits left over or too few: %llu of %llu\n",
				m_sounds, m_seconds, std::chrono::duration<double>(m_spent).count(), m_unopened, m_tooShort, m_tooLoud,
				m_wrongJumps, m_blocksNotUsedUp, m_blocks);
			printf("sum of all samples: %016llx\n", m_sum);
			return !m_unopened && !m_tooShort && !m_tooLoud && !m_wrongJumps;
		}

	private:
		using Clock = std::chrono::steady_clock;

		// (FNV-1a for each sound; the sounds come in no order in particular.)
		void AddToSum(uint32_t id, const std::vector<float>& samples)
		{
			const unsigned long long kPrime = 0x100000001b3;
			unsigned long long sum = 0xcbf29ce484222325 ^ id;
			const uint8_t* const bytes = reinterpret_cast<const uint8_t*>(samples.data());
			for (size_t i = 0; i < samples.size() * sizeof(float); ++i)
			{
				sum = (sum ^ bytes[i]) * kPrime;
			}
			m_sum += sum;
		}

		// What is wrongly decoded is mostly far too loud.
		void TestPeak(uint32_t id, const sound::Wave& wave, const std::vector<float>& samples)
		{
			const float kLoudest = 1.5f;
			float peak = 0;
			for (float sample : samples)
			{
				peak = std::max(peak, fabsf(sample));
			}
			if (peak > kLoudest && m_tooLoud++ < kMostTold)
			{
				printf("%u format %x: peak %g\n", id, wave.format, peak);
			}
		}

		// Somewhere in the middle there must be the same as when it is read from the start.
		void TestJump(
			uint32_t id, const sound::Wave& wave, const std::vector<float>& samples, sound::WaveReader& reader)
		{
			const uint32_t kRead = 2000, kFromEnd = 3000;
			if (wave.samples <= 5000)
			{
				return;
			}
			const uint32_t to = rand() % (wave.samples - kFromEnd);
			reader.Seek(to);
			std::vector<float> some(kRead * wave.channels);
			reader.Read(some.data(), kRead);
			float difference = 0;
			for (size_t i = 0; i < some.size(); ++i)
			{
				difference = std::max(difference, fabsf(some[i] - samples[to * wave.channels + i]));
			}
			if (difference > 0.001f && m_wrongJumps++ < kMostTold)
			{
				printf("%u format %x: after a jump to %u differs %g\n", id, wave.format, to, difference);
			}
		}

		static void Write(const sound::Wave& wave, const std::vector<float>& samples)
		{
			std::vector<int16_t> whole;
			for (float sample : samples)
			{
				whole.push_back(int16_t(std::clamp(sample * 32767, -32768.0f, 32767.0f)));
			}
			WriteWave("out.wav", whole, wave.channels, wave.rate);
		}

		const sound::CodebookSet& m_books;
		uint32_t m_written;
		std::map<std::pair<unsigned, unsigned>, int> m_kinds; // how many there are of each format and rate
		int m_sounds = 0, m_unopened = 0, m_tooShort = 0, m_tooLoud = 0, m_wrongJumps = 0;
		unsigned long long m_blocks = 0, m_blocksNotUsedUp = 0, m_sum = 0;
		double m_seconds = 0;
		Clock::duration m_spent{};
	};
} // namespace

int main(int count, char** arguments)
{
	if (count < 3)
	{
		printf("usage: decoder_test <the game's program> <file.pck> [id]\n");
		return 1;
	}
	sound::Library library;
	UseCodebooksOf(arguments[1], library);
	TestTransform();
	TestCodebooks(library.codebooks);
	if (!library.AddPackage(arguments[2]))
	{
		printf("%s is no package\n", arguments[2]);
		return 1;
	}
	DecoderTest test(library.codebooks, count > 3 ? uint32_t(strtoul(arguments[3], nullptr, 10)) : 0);
	for (const auto* all : {&library.bankMedia, &library.packageMedia})
	{
		for (const auto& media : *all)
		{
			test.Test(media.first, media.second);
		}
	}
	return test.Report() ? 0 : 1;
}
