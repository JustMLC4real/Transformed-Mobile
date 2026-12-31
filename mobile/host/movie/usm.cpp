// Each piece of the file has a head of 32 bytes (offsets in it, numbers with the highest byte first):
//    0  "@SFV" pictures, "@SFA" sound; other names tell about the movie
//    4  how many bytes follow after these 8
//    9  where the data starts, counted from byte 8
//   10  how many unused bytes come after the data (2 bytes)
//   12  which of several streams of this kind it belongs to
//   15  what is in it, in the lowest 2 bits; 0: pictures or sound
//   20  the rate, in hundredths
#include "usm.h"
#include "bits.h"
#include <cstring>

namespace movie
{
	namespace
	{
		const size_t kHeadBytes = 32, kBeforeSize = 8;
	}

	bool IsUsm(const uint8_t* file, size_t size)
	{
		return size >= kSmallestUsm && !memcmp(file, "CRID", 4);
	}

	bool UsmStream::Next(Piece& piece)
	{
		while (m_at + kHeadBytes <= m_size)
		{
			const uint8_t* const head = m_file + m_at;
			const size_t size = ReadBig32(head + 4);
			m_at += kBeforeSize + size;
			if (size < kHeadBytes - kBeforeSize || m_at > m_size)
			{
				return false;
			}
			const int stream = head[12], content = head[15] & 3;
			if (memcmp(head, "@SF", 3) || head[3] != m_kind || stream || content)
			{
				continue;
			}
			const size_t start = head[9], unused = ReadBig16(head + 10);
			if (start + unused > size)
			{
				return false;
			}
			piece.data = head + kBeforeSize + start;
			piece.size = size - start - unused;
			piece.rate = ReadBig32(head + 20);
			return true;
		}
		return false;
	}
} // namespace movie
