#include "vorbis_decoder.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace sound
{
	namespace
	{
		const unsigned kSizeBytes = 2;                   // in front of each packet
		const int kHeightRanges[4] = {256, 128, 86, 64}; // of a floor, by its multiplier

		unsigned BytesOf(const uint8_t* packet)
		{
			return packet[0] | packet[1] << 8;
		}

		// Which gain a height of the floor's curve stands for: from -139 dB to 0.
		float GainOfHeight(int height)
		{
			static const std::array<float, 256> kGains = []
			{
				std::array<float, 256> gains;
				for (int i = 0; i < 256; ++i)
				{
					gains[i] = float(pow(10.0, (i * 140.0 / 256 - 139.4531) / 20));
				}
				gains[255] = 1;
				return gains;
			}();
			return kGains[std::clamp(height, 0, 255)];
		}

		// Multiplies the values from x0 up to x1 by a line through both points, in whole steps as the specification
		// prescribes.
		void MultiplyByLine(std::vector<float>& values, int x0, int y0, int x1, int y1)
		{
			const int dx = x1 - x0, dy = y1 - y0;
			const int step = dy / dx;
			const int stepWhenOver = dy < 0 ? step - 1 : step + 1;
			const int rest = abs(dy) - abs(step) * dx;
			int y = y0, sumOfRests = 0;
			for (int x = x0; x < x1 && x < int(values.size()); ++x)
			{
				values[x] *= GainOfHeight(y);
				sumOfRests += rest;
				if (sumOfRests >= dx)
				{
					sumOfRests -= dx;
					y += stepWhenOver;
				}
				else
				{
					y += step;
				}
			}
		}

		// Takes a pair of channels apart again.
		void Uncouple(std::vector<float>& magnitudes, std::vector<float>& angles)
		{
			for (size_t i = 0; i < magnitudes.size(); ++i)
			{
				const float magnitude = magnitudes[i], angle = angles[i];
				if (magnitude > 0)
				{
					if (angle > 0)
					{
						angles[i] = magnitude - angle;
					}
					else
					{
						angles[i] = magnitude;
						magnitudes[i] = magnitude + angle;
					}
				}
				else
				{
					if (angle > 0)
					{
						angles[i] = magnitude + angle;
					}
					else
					{
						angles[i] = magnitude;
						magnitudes[i] = magnitude - angle;
					}
				}
			}
		}

		// The class of each partition of a residue, which says by what book its values are in each pass.
		class PartitionClasses
		{
		public:
			PartitionClasses(
				const VorbisSetup::Residue& residue, const Codebook& book, unsigned partitions, unsigned lines)
				: m_residue(residue), m_book(book)
			{
				for (unsigned line = 0; line < lines; ++line)
				{
					m_classes[line].assign(partitions + book.Dimensions(), 0);
				}
			}

			// Several are in one number, at the first partition of those. False at the end of the data.
			bool Read(BitReader& bits, unsigned line, unsigned partition)
			{
				const unsigned together = m_book.Dimensions();
				if (partition % together != 0)
				{
					return true;
				}
				const int code = m_book.Decode(bits);
				if (code < 0)
				{
					return false;
				}
				unsigned classes = unsigned(code);
				for (unsigned i = together; i--;)
				{
					m_classes[line][partition + i] = uint8_t(classes % m_residue.classes);
					classes /= m_residue.classes;
				}
				return true;
			}

			// -1: there is nothing in this pass.
			int BookOf(unsigned line, unsigned partition, unsigned pass) const
			{
				return m_residue.books[m_classes[line][partition] * VorbisSetup::Residue::kPasses + pass];
			}

		private:
			const VorbisSetup::Residue& m_residue;
			const Codebook& m_book;
			std::vector<uint8_t> m_classes[2]; // for each line
		};
	} // namespace

	VorbisDecoder::VorbisDecoder(const VorbisStream& stream) : m_stream(stream), m_packet(stream.packets) {}

	// How many samples the block of a packet has.
	unsigned VorbisDecoder::SizeOfPacket(const uint8_t* packet, unsigned bytes) const
	{
		const VorbisSetup& setup = m_stream.setup;
		const unsigned bitsBefore = m_stream.hasFullPackets ? 1 : 0;
		const unsigned number =
			bytes ? BitReader(packet + kSizeBytes, bytes).Peek(bitsBefore + setup.ModeBits()) >> bitsBefore : 0;
		return setup.blockSize[number < setup.modes.size() && setup.modes[number].isLong];
	}

	// Walks over the packets by their sizes alone, up to the one before the sample: a block needs the one before it.
	uint32_t VorbisDecoder::Seek(uint32_t sample)
	{
		m_packet = m_stream.packets;
		m_previousSize = 0;
		m_isDamaged = false;
		if (!sample)
		{
			return 0;
		}
		uint64_t samples = 0; // that come out up to and with the last packet
		unsigned lastSize = 0;
		for (const uint8_t* packet = m_stream.packets; packet + kSizeBytes < m_stream.end;)
		{
			const unsigned bytes = BytesOf(packet), size = SizeOfPacket(packet, bytes);
			const uint64_t next = lastSize ? samples + lastSize / 4 + size / 4 : 0; // (the first gives nothing yet)
			if (lastSize && next > sample)
			{
				break;
			}
			m_packet = packet;
			samples = next;
			lastSize = size;
			packet += kSizeBytes + bytes;
		}
		return uint32_t(sample - samples);
	}

	bool VorbisDecoder::Next(std::vector<float>& samples)
	{
		samples.clear();
		if (m_isDamaged || m_packet + kSizeBytes >= m_stream.end)
		{
			return false;
		}
		const unsigned bytes = BytesOf(m_packet);
		const uint8_t* const data = m_packet + kSizeBytes;
		if (data + bytes > m_stream.end)
		{
			return false;
		}
		m_packet = data + bytes;
		if (!bytes)
		{
			return true;
		}

		BitReader bits(data, bytes);
		Block block;
		if (!ReadHead(bits, block))
		{
			m_isDamaged = true;
			return false;
		}
		Channel channels[2];
		for (unsigned i = 0; i < m_stream.setup.channels; ++i)
		{
			channels[i].isSilent = !ReadHeights(bits, FloorOf(block, i), channels[i]);
			channels[i].spectrum.assign(block.size / 2, 0.0f);
		}
		ReadResidues(bits, block, channels);
		MakeSamples(block, channels, samples);
		++m_blocks;
		m_blocksNotUsedUp += !bits.IsUsedUp();
		return true;
	}

	bool VorbisDecoder::ReadHead(BitReader& bits, Block& block) const
	{
		const VorbisSetup& setup = m_stream.setup;
		if (m_stream.hasFullPackets)
		{
			bits.Skip(1); // says that this is sound
		}
		const unsigned number = bits.Take(setup.ModeBits());
		if (number >= setup.modes.size())
		{
			return false;
		}
		const VorbisSetup::Mode& mode = setup.modes[number];
		block.isLong = mode.isLong;
		block.size = setup.blockSize[mode.isLong];
		block.mapping = &setup.mappings[mode.mapping];
		block.isPreviousLong = block.isNextLong = true; // for a short block it makes no difference
		if (!mode.isLong)
		{
			return true;
		}
		if (m_stream.hasFullPackets)
		{
			block.isPreviousLong = bits.Take(1);
			block.isNextLong = bits.Take(1);
			return true;
		}
		// Taken out by Wwise: looked up in the packets on both sides. (m_packet is at the next one already.)
		block.isPreviousLong = !m_previousSize || m_previousSize == setup.blockSize[1];
		block.isNextLong = false;
		if (m_packet + kSizeBytes < m_stream.end && BytesOf(m_packet))
		{
			const unsigned next = BitReader(m_packet + kSizeBytes, 4).Peek(setup.ModeBits());
			block.isNextLong = next < setup.modes.size() && setup.modes[next].isLong;
		}
		return true;
	}

	const VorbisSetup::Floor& VorbisDecoder::FloorOf(const Block& block, unsigned channel) const
	{
		return m_stream.setup.floors[block.mapping->floors[block.mapping->submapOf[channel]]];
	}

	// Reads the heights of the curve's points; false when this channel is silent in this block.
	bool VorbisDecoder::ReadHeights(BitReader& bits, const VorbisSetup::Floor& floor, Channel& channel) const
	{
		if (!bits.Take(1))
		{
			return false;
		}
		const std::vector<Codebook>& books = m_stream.setup.books;
		const unsigned heightBits = BitsIn(kHeightRanges[floor.multiplier - 1] - 1);
		int* const heights = channel.heights;
		heights[0] = int(bits.Take(heightBits));
		heights[1] = int(bits.Take(heightBits));
		unsigned points = 2;
		for (uint8_t number : floor.groups)
		{
			const VorbisSetup::Floor::GroupKind& kind = floor.kinds[number];
			unsigned choices = kind.choiceBits ? unsigned(std::max(0, books[kind.choiceBook].Decode(bits))) : 0;
			for (unsigned i = 0; i < kind.points; ++i)
			{
				const int book = kind.heightBooks[choices & ((1u << kind.choiceBits) - 1)];
				choices >>= kind.choiceBits;
				heights[points++] = book >= 0 ? std::max(0, books[book].Decode(bits)) : 0;
			}
		}
		UnpackHeights(floor, points, channel);
		return !bits.IsPastEnd();
	}

	// Each height after the first two is kept as its distance to the line between the points on both sides of it. Small
	// distances go up and down in turn; what is over on the roomier side comes after that.
	void VorbisDecoder::UnpackHeights(const VorbisSetup::Floor& floor, unsigned points, Channel& channel)
	{
		const int range = kHeightRanges[floor.multiplier - 1];
		int* const heights = channel.heights;
		bool* const isUsed = channel.isPointUsed;
		isUsed[0] = isUsed[1] = true;
		for (unsigned i = 2; i < points; ++i)
		{
			const unsigned left = floor.left[i], right = floor.right[i];
			const int dy = heights[right] - heights[left], dx = floor.x[right] - floor.x[left];
			const int away = abs(dy) * (floor.x[i] - floor.x[left]) / dx;
			const int onLine = dy < 0 ? heights[left] - away : heights[left] + away;
			const int distance = heights[i];
			isUsed[i] = distance != 0;
			if (!distance)
			{
				heights[i] = onLine;
				continue;
			}
			isUsed[left] = isUsed[right] = true;
			const int roomAbove = range - onLine, roomBelow = onLine;
			if (distance >= std::min(roomAbove, roomBelow) * 2)
			{
				heights[i] = roomAbove > roomBelow ? distance : onLine - distance + roomAbove - 1;
			}
			else
			{
				heights[i] = distance & 1 ? onLine - (distance + 1) / 2 : onLine + distance / 2;
			}
		}
	}

	void VorbisDecoder::MultiplyByCurve(const VorbisSetup::Floor& floor, Channel& channel)
	{
		const int half = int(channel.spectrum.size());
		int x = 0, y = channel.heights[floor.byX[0]] * floor.multiplier;
		for (size_t i = 1; i < floor.byX.size(); ++i)
		{
			const unsigned point = floor.byX[i];
			if (channel.isPointUsed[point])
			{
				const int nextX = floor.x[point], nextY = channel.heights[point] * floor.multiplier;
				MultiplyByLine(channel.spectrum, x, y, nextX, nextY);
				x = nextX;
				y = nextY;
			}
		}
		if (x < half)
		{
			MultiplyByLine(channel.spectrum, x, y, half, y);
		}
	}

	void VorbisDecoder::ReadResidues(BitReader& bits, const Block& block, Channel* channels) const
	{
		const VorbisSetup& setup = m_stream.setup;
		const VorbisSetup::Mapping& mapping = *block.mapping;
		for (unsigned i = 0; i < setup.channels; ++i)
		{
			channels[i].hasResidue = !channels[i].isSilent;
		}
		for (const VorbisSetup::Mapping::Pair& pair : mapping.pairs)
		{
			if (!channels[pair.magnitude].isSilent || !channels[pair.angle].isSilent)
			{
				channels[pair.magnitude].hasResidue = channels[pair.angle].hasResidue = true;
			}
		}
		for (size_t submap = 0; submap < mapping.residues.size(); ++submap)
		{
			std::vector<Channel*> channelsOfSubmap;
			for (unsigned i = 0; i < setup.channels; ++i)
			{
				if (mapping.submapOf[i] == submap)
				{
					channelsOfSubmap.push_back(&channels[i]);
				}
			}
			if (!channelsOfSubmap.empty())
			{
				ReadResidue(bits, setup.residues[mapping.residues[submap]], channelsOfSubmap, block.size / 2);
			}
		}
		for (size_t i = mapping.pairs.size(); i--;)
		{
			Uncouple(channels[mapping.pairs[i].magnitude].spectrum, channels[mapping.pairs[i].angle].spectrum);
		}
	}

	// The end of the data in here is allowed: what is missing is 0.
	void VorbisDecoder::ReadResidue(BitReader& bits, const VorbisSetup::Residue& residue,
		const std::vector<Channel*>& channels, unsigned half) const
	{
		const std::vector<Codebook>& books = m_stream.setup.books;
		const bool isInterleaved = residue.type == 2;
		const unsigned length = isInterleaved ? half * unsigned(channels.size()) : half;
		const unsigned begin = std::min(residue.begin, length), end = std::min(residue.end, length);
		if (end <= begin)
		{
			return;
		}
		if (isInterleaved && std::none_of(channels.begin(), channels.end(), [](Channel* c) { return c->hasResidue; }))
		{
			return;
		}
		// Interleaved channels are read as if they were one.
		const unsigned lines = isInterleaved ? 1 : unsigned(channels.size());
		const auto isRead = [&](unsigned line)
		{
			return isInterleaved || channels[line]->hasResidue;
		};

		const unsigned partitions = (end - begin) / residue.partitionSize;
		PartitionClasses classes(residue, books[residue.classBook], partitions, lines);
		for (unsigned pass = 0; pass < VorbisSetup::Residue::kPasses; ++pass)
		{
			for (unsigned partition = 0; partition < partitions; ++partition)
			{
				for (unsigned line = 0; pass == 0 && line < lines; ++line)
				{
					if (isRead(line) && !classes.Read(bits, line, partition))
					{
						return;
					}
				}
				for (unsigned line = 0; line < lines; ++line)
				{
					const int number = isRead(line) ? classes.BookOf(line, partition, pass) : -1;
					if (number < 0 || number >= int(books.size()) || !books[number].HasValues())
					{
						continue;
					}
					const unsigned place = begin + partition * residue.partitionSize;
					if (!ReadPartition(bits, residue, books[number], place, line, channels))
					{
						return;
					}
				}
			}
		}
	}

	// Adds the values of one partition; false at the end of the data.
	bool VorbisDecoder::ReadPartition(BitReader& bits, const VorbisSetup::Residue& residue, const Codebook& book,
		unsigned begin, unsigned channel, const std::vector<Channel*>& channels) const
	{
		const unsigned dimensions = book.Dimensions();
		if (residue.type == 0)
		{
			float* const to = channels[channel]->spectrum.data() + begin;
			const unsigned codes = residue.partitionSize / dimensions;
			for (unsigned i = 0; i < codes; ++i)
			{
				const int entry = book.Decode(bits);
				if (entry < 0)
				{
					return false;
				}
				const float* const values = book.ValuesOf(entry);
				for (unsigned j = 0; j < dimensions; ++j)
				{
					to[i + j * codes] += values[j];
				}
			}
			return true;
		}

		const unsigned channelCount = unsigned(channels.size());
		for (unsigned i = 0; i < residue.partitionSize;)
		{
			const int entry = book.Decode(bits);
			if (entry < 0)
			{
				return false;
			}
			const float* const values = book.ValuesOf(entry);
			for (unsigned j = 0; j < dimensions && i < residue.partitionSize; ++j, ++i)
			{
				const unsigned place = begin + i;
				if (residue.type == 2)
				{
					channels[place % channelCount]->spectrum[place / channelCount] += values[j];
				}
				else
				{
					channels[channel]->spectrum[place] += values[j];
				}
			}
		}
		return true;
	}

	// The second half of the block before and the first half of this one are added up, middle on middle. The first
	// block gives nothing yet.
	void VorbisDecoder::MakeSamples(const Block& block, Channel* channels, std::vector<float>& samples)
	{
		const VorbisSetup& setup = m_stream.setup;
		const unsigned channelCount = setup.channels, half = block.size / 2;
		const unsigned count = m_previousSize ? m_previousSize / 4 + block.size / 4 : 0;
		samples.assign(size_t(count) * channelCount, 0.0f);
		m_wave.resize(block.size);
		for (unsigned channel = 0; channel < channelCount; ++channel)
		{
			std::vector<float>& spectrum = channels[channel].spectrum;
			if (channels[channel].isSilent)
			{
				std::fill(spectrum.begin(), spectrum.end(), 0.0f);
			}
			else
			{
				MultiplyByCurve(FloorOf(block, channel), channels[channel]);
			}
			setup.transform[block.isLong].Transform(spectrum.data(), m_wave.data());
			ApplyWindow(block);
			const std::vector<float>& tail = m_tails[channel];
			for (unsigned i = 0; i < count; ++i)
			{
				float sample = 0;
				if (i < m_previousSize / 2)
				{
					sample += tail[i];
				}
				const int inThisBlock = int(i) - int(m_previousSize / 4) + int(block.size / 4);
				if (inThisBlock >= 0 && inThisBlock < int(half))
				{
					sample += m_wave[inThisBlock];
				}
				samples[i * channelCount + channel] = sample;
			}
			m_tails[channel].assign(m_wave.begin() + half, m_wave.end());
		}
		m_previousSize = block.size;
	}

	// Fades the block in and out, each over the smaller of this block and its neighbour.
	void VorbisDecoder::ApplyWindow(const Block& block)
	{
		const VorbisSetup& setup = m_stream.setup;
		const bool isLeftLong = block.isLong && block.isPreviousLong, isRightLong = block.isLong && block.isNextLong;
		const float* const left = setup.transform[isLeftLong].Window();
		const float* const right = setup.transform[isRightLong].Window();
		const unsigned leftSize = setup.blockSize[isLeftLong] / 2, rightSize = setup.blockSize[isRightLong] / 2;
		const unsigned leftBegin = block.size / 4 - leftSize / 2, rightBegin = block.size * 3 / 4 - rightSize / 2;
		std::fill(m_wave.begin(), m_wave.begin() + leftBegin, 0.0f);
		for (unsigned i = 0; i < leftSize; ++i)
		{
			m_wave[leftBegin + i] *= left[i];
		}
		for (unsigned i = 0; i < rightSize; ++i)
		{
			m_wave[rightBegin + i] *= right[rightSize - 1 - i];
		}
		std::fill(m_wave.begin() + rightBegin + rightSize, m_wave.end(), 0.0f);
	}
} // namespace sound
