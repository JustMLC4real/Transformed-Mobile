// Deflate64, as Windows packs large files in a .zip: Deflate that looks back 64 KB instead of 32, with longer repeats.
// Android's own unpacker doesn't know it.
#include "art.h"
#include <algorithm>
#include <unistd.h>

namespace art
{
	namespace
	{
		const int kLongestCode = 16;

		// Which symbol a code stands for. Codes come as lengths: those of the same length count up, in the order of the
		// symbols.
		class CodeTable
		{
		public:
			CodeTable(const uint8_t* lengths, int symbols)
			{
				for (int symbol = 0; symbol < symbols; ++symbol)
				{
					++m_count[lengths[symbol]];
				}
				m_count[0] = 0; // these symbols aren't used
				int code = 0, place = 0, unused = 1;
				for (int length = 1; length <= kLongestCode; ++length)
				{
					unused = unused * 2 - m_count[length];
					if (unused < 0)
					{
						Fail("damaged");
					}
					code = (code + m_count[length - 1]) << 1;
					m_firstCode[length] = code;
					m_firstPlace[length] = place;
					place += m_count[length];
				}
				int next[kLongestCode + 1];
				std::copy(std::begin(m_firstPlace), std::end(m_firstPlace), next);
				for (int symbol = 0; symbol < symbols; ++symbol)
				{
					if (lengths[symbol])
					{
						m_symbols[next[lengths[symbol]]++] = uint16_t(symbol);
					}
				}
				FillShortCodes();
			}

			// The next symbol of these bits (the first is the lowest); used: how many bits it took.
			int Find(uint32_t bits, int& used) const
			{
				const ShortCode& quick = m_shortCodes[bits & (kShortCodes - 1)];
				if (quick.length)
				{
					used = quick.length;
					return quick.symbol;
				}
				int code = 0;
				for (int length = 1; length <= kLongestCode; ++length)
				{
					code = code << 1 | int(bits >> (length - 1) & 1);
					const int number = code - m_firstCode[length];
					if (number >= 0 && number < m_count[length])
					{
						used = length;
						return m_symbols[m_firstPlace[length] + number];
					}
				}
				Fail("damaged");
			}

		private:
			struct ShortCode
			{
				uint16_t symbol;
				uint8_t length; // 0: it is a longer one
			};

			static const int kShortLength = 10, kShortCodes = 1 << kShortLength;

			// Nearly all codes are short: those are looked up in one go, whatever bits come after them.
			void FillShortCodes()
			{
				for (int length = 1; length <= kShortLength; ++length)
				{
					for (int number = 0; number < m_count[length]; ++number)
					{
						const int code = m_firstCode[length] + number;
						int reversed = 0; // a code's first bit is its highest
						for (int bit = 0; bit < length; ++bit)
						{
							reversed |= (code >> bit & 1) << (length - 1 - bit);
						}
						for (int bits = reversed; bits < kShortCodes; bits += 1 << length)
						{
							m_shortCodes[bits] = {m_symbols[m_firstPlace[length] + number], uint8_t(length)};
						}
					}
				}
			}

			int m_count[kLongestCode + 1] = {}, m_firstCode[kLongestCode + 1] = {}, m_firstPlace[kLongestCode + 1] = {};
			uint16_t m_symbols[320] = {};
			ShortCode m_shortCodes[kShortCodes] = {};
		};

		class BitReader
		{
		public:
			BitReader(int file, int64_t offset, int64_t size)
				: m_file(file), m_offset(offset), m_left(size), m_buffer(1 << 18)
			{
			}

			uint32_t Take(int bits)
			{
				if (!bits)
				{
					return 0;
				}
				Need(bits);
				const uint32_t value = uint32_t(m_bits & ((1ull << bits) - 1));
				Skip(bits);
				return value;
			}

			int TakeSymbol(const CodeTable& codes)
			{
				Need(kLongestCode);
				int used = 0;
				const int symbol = codes.Find(uint32_t(m_bits), used);
				Skip(used);
				return symbol;
			}

			void SkipToByte() { Take(m_count & 7); }

		private:
			void Skip(int bits)
			{
				m_bits >>= bits;
				m_count -= bits;
			}

			void Need(int bits)
			{
				while (m_count < bits)
				{
					m_bits |= uint64_t(NextByte()) << m_count;
					m_count += 8;
				}
			}

			uint8_t NextByte()
			{
				if (m_position == m_filled)
				{
					const size_t wanted = size_t(std::min<int64_t>(m_buffer.size(), m_left));
					m_filled = size_t(std::max<ssize_t>(0, pread(m_file, m_buffer.data(), wanted, m_offset)));
					m_offset += m_filled;
					m_left -= m_filled;
					m_position = 0;
					if (!m_filled)
					{
						// a code is looked for in more bits than it may have, also at the very end
						if (++m_pastEnd > 8)
						{
							Fail("cut off");
						}
						return 0;
					}
				}
				return m_buffer[m_position++];
			}

			int m_file;
			int64_t m_offset, m_left;
			Bytes m_buffer;
			size_t m_filled = 0, m_position = 0;
			uint64_t m_bits = 0;
			int m_count = 0, m_pastEnd = 0;
		};

		class Writer
		{
		public:
			explicit Writer(int file) : m_file(file), m_buffer(kSize) {}

			void Put(uint8_t byte)
			{
				m_buffer[m_made++ % kSize] = byte;
				if (m_made - m_sent >= kSize / 2)
				{
					Send(kSize / 2); // half of it stays, to look back at
				}
			}

			void Repeat(uint32_t distance, uint32_t length)
			{
				if (distance > m_made)
				{
					Fail("damaged");
				}
				while (length--)
				{
					Put(m_buffer[(m_made - distance) % kSize]);
				}
			}

			void Finish() { Send(m_made - m_sent); }

		private:
			void Send(size_t size)
			{
				while (size)
				{
					const size_t start = m_sent % kSize;
					const ssize_t written = write(m_file, &m_buffer[start], std::min(size, kSize - start));
					if (written <= 0)
					{
						Fail("stopped");
					}
					m_sent += written;
					size -= written;
				}
			}

			static const size_t kSize = 1 << 18;
			int m_file;
			Bytes m_buffer;
			size_t m_made = 0, m_sent = 0;
		};

		const size_t Writer::kSize;

		class Unpacker
		{
		public:
			Unpacker(int from, int64_t offset, int64_t size, int to) : m_in(from, offset, size), m_out(to) {}

			void Run()
			{
				bool isLast = false;
				while (!isLast)
				{
					isLast = m_in.Take(1);
					switch (m_in.Take(2))
					{
					case 0:
						CopyBlock();
						break;
					case 1:
						UnpackBlockWithFixedCodes();
						break;
					case 2:
						UnpackBlockWithOwnCodes();
						break;
					default:
						Fail("damaged");
					}
				}
				m_out.Finish();
			}

		private:
			static const int kFixedLengthCodes = 288, kFixedDistanceCodes = 32;

			void CopyBlock()
			{
				m_in.SkipToByte();
				const uint32_t size = m_in.Take(16), check = m_in.Take(16);
				if ((size ^ check) != 0xffff)
				{
					Fail("damaged");
				}
				for (uint32_t i = 0; i < size; ++i)
				{
					m_out.Put(uint8_t(m_in.Take(8)));
				}
			}

			void UnpackBlockWithFixedCodes()
			{
				uint8_t lengths[kFixedLengthCodes], distances[kFixedDistanceCodes];
				for (int i = 0; i < kFixedLengthCodes; ++i)
				{
					lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
				}
				std::fill(std::begin(distances), std::end(distances), 5);
				UnpackBlock(CodeTable(lengths, kFixedLengthCodes), CodeTable(distances, kFixedDistanceCodes));
			}

			// The block starts with the lengths of its codes, which are packed with codes themselves.
			void UnpackBlockWithOwnCodes()
			{
				static const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
				const int lengthCodes = int(m_in.Take(5)) + 257, distanceCodes = int(m_in.Take(5)) + 1;
				const int codesOfLengths = int(m_in.Take(4)) + 4;
				uint8_t first[19] = {};
				for (int i = 0; i < codesOfLengths; ++i)
				{
					first[kOrder[i]] = uint8_t(m_in.Take(3));
				}
				const CodeTable forLengths(first, 19);

				uint8_t lengths[320] = {};
				const int total = lengthCodes + distanceCodes;
				for (int i = 0; i < total;)
				{
					const int symbol = m_in.TakeSymbol(forLengths);
					if (symbol < 16)
					{
						lengths[i++] = uint8_t(symbol);
						continue;
					}
					if (symbol == 16 && !i)
					{
						Fail("damaged");
					}
					const uint8_t repeated = symbol == 16 ? lengths[i - 1] : 0;
					const int times = symbol == 16   ? 3 + int(m_in.Take(2))
									  : symbol == 17 ? 3 + int(m_in.Take(3))
													 : 11 + int(m_in.Take(7));
					if (i + times > total)
					{
						Fail("damaged");
					}
					std::fill_n(lengths + i, times, repeated);
					i += times;
				}
				UnpackBlock(CodeTable(lengths, lengthCodes), CodeTable(lengths + lengthCodes, distanceCodes));
			}

			void UnpackBlock(const CodeTable& lengthCodes, const CodeTable& distanceCodes)
			{
				const int kEnd = 256;
				static const uint16_t kLengths[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43,
					51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 3};
				static const uint8_t kExtraBits[29] = {
					0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 16};
				for (int symbol = m_in.TakeSymbol(lengthCodes); symbol != kEnd; symbol = m_in.TakeSymbol(lengthCodes))
				{
					if (symbol < kEnd)
					{
						m_out.Put(uint8_t(symbol));
						continue;
					}
					const int number = symbol - kEnd - 1;
					if (number > 28)
					{
						Fail("damaged");
					}
					const uint32_t length = kLengths[number] + m_in.Take(kExtraBits[number]);
					m_out.Repeat(TakeDistance(distanceCodes), length);
				}
			}

			uint32_t TakeDistance(const CodeTable& codes)
			{
				const int symbol = m_in.TakeSymbol(codes);
				if (symbol > 31)
				{
					Fail("damaged");
				}
				if (symbol < 2)
				{
					return symbol + 1;
				}
				const int extraBits = symbol / 2 - 1;
				return ((2 + (symbol & 1)) << extraBits) + 1 + m_in.Take(extraBits);
			}

			BitReader m_in;
			Writer m_out;
		};
	} // namespace

	void UnpackDeflate64(int from, int64_t offset, int64_t size, int to)
	{
		Unpacker(from, offset, size, to).Run();
	}
} // namespace art
