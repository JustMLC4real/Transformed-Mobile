// MPEG-1 video (ISO/IEC 11172-2), in the kind that CRI's movies have: the mean values of their blocks have 11 bits, as
// MPEG-2 allows, instead of 8.
//
// A picture is cut into macroblocks of 16x16 pixels, each with four blocks of 8x8 for the brightness and one for each
// of the two colours. A macroblock is copied from the picture before, the one after or both, moved by some half pixels,
// and its blocks are corrected; or its blocks stand on their own (intra).
#include "video.h"
#include "inverse_dct.h"
#include <algorithm>
#include <cstring>

namespace movie
{
	namespace
	{
		enum MarkerKind
		{
			kPictureMarker = 0,
			kFirstSliceMarker = 1,
			kLastSliceMarker = 0xaf,
			kSequenceMarker = 0xb3
		};

		const int kBlock = 8;  // points
		const int kBlocks = 6; // in a macroblock: four of the brightness, u and v
		const int kLumaBlocks = 4;
		const int kMiddleMean = 1024; // half of what 11 bits hold

		// The order in which a block's coefficients are written, from coarse to fine.
		const uint8_t kZigzag[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41,
			34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59,
			52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

		// The standard's quantizers, used unless the movie brings its own.
		const uint8_t kStandardInter = 16;
		// clang-format off
		const uint8_t kStandardIntra[64] = {
			8, 16, 19, 22, 26, 27, 29, 34,
			16, 16, 22, 24, 27, 29, 34, 37,
			19, 22, 26, 27, 29, 34, 34, 38,
			22, 22, 26, 27, 29, 34, 37, 40,
			22, 26, 27, 29, 32, 35, 40, 48,
			26, 27, 29, 32, 35, 40, 48, 58,
			26, 27, 29, 34, 38, 46, 56, 69,
			27, 29, 35, 38, 46, 56, 69, 83};
		// clang-format on

		// False: the movie doesn't bring them.
		bool ReadQuantizers(BitReader& bits, uint8_t* quantizers)
		{
			if (!bits.Get(1))
			{
				return false;
			}
			for (const uint8_t place : kZigzag)
			{
				quantizers[place] = uint8_t(bits.Get(8));
			}
			return true;
		}

		struct Plane
		{
			const uint8_t* points;
			int stride, rows;
		};

		// A row of a square of a plane, moved by whole points, or by half ones that lie between two or four points.
		void ReadRow(uint8_t* row, const uint8_t* from, int stride, int size, bool isHalfX, bool isHalfY)
		{
			const uint8_t* const below = from + stride;
			if (!isHalfX && !isHalfY)
			{
				memcpy(row, from, size);
			}
			else if (!isHalfY)
			{
				for (int x = 0; x < size; ++x)
				{
					row[x] = uint8_t((from[x] + from[x + 1] + 1) >> 1);
				}
			}
			else if (!isHalfX)
			{
				for (int x = 0; x < size; ++x)
				{
					row[x] = uint8_t((from[x] + below[x] + 1) >> 1);
				}
			}
			else
			{
				for (int x = 0; x < size; ++x)
				{
					row[x] = uint8_t((from[x] + from[x + 1] + below[x] + below[x + 1] + 2) >> 2);
				}
			}
		}

		// Copies the square that lies at x, y in `to` from another picture's plane, moved by these half points.
		// mix: the outcome is halfway what is there already.
		void CopySquare(uint8_t* to, const Plane& from, int size, int x, int y, int motionX, int motionY, bool mix)
		{
			const int halfX = motionX & 1, halfY = motionY & 1;
			const int fromX = std::clamp(x + (motionX >> 1), 0, from.stride - size - halfX);
			const int fromY = std::clamp(y + (motionY >> 1), 0, from.rows - size - halfY);
			const uint8_t* source = from.points + fromY * from.stride + fromX;
			uint8_t* target = to + y * from.stride + x;
			for (int row = 0; row < size; ++row, source += from.stride, target += from.stride)
			{
				uint8_t line[kMacroblock];
				ReadRow(line, source, from.stride, size, halfX, halfY);
				if (mix)
				{
					for (int i = 0; i < size; ++i)
					{
						target[i] = uint8_t((target[i] + line[i] + 1) >> 1);
					}
				}
				else
				{
					memcpy(target, line, size);
				}
			}
		}

		// Puts a block in its place, or adds it to what was copied there from another picture.
		void WriteBlock(uint8_t* to, int stride, const int* block, bool isAdded)
		{
			for (int y = 0; y < kBlock; ++y, to += stride)
			{
				for (int x = 0; x < kBlock; ++x)
				{
					to[x] = uint8_t(std::clamp(block[y * kBlock + x] + (isAdded ? to[x] : 0), 0, 255));
				}
			}
		}

		// The zeroes that go before a coefficient, and the coefficient itself.
		struct Coefficient
		{
			int zeroes, size;
		};

		Coefficient ReadRawCoefficient(BitReader& bits)
		{
			const int zeroes = bits.Get(6);
			const int size = int8_t(bits.Get(8));
			if (size == 0) // 128 to 255
			{
				return {zeroes, int(bits.Get(8))};
			}
			if (size == -128) // -255 to -128
			{
				return {zeroes, int(bits.Get(8)) - 256};
			}
			return {zeroes, size};
		}
	} // namespace

	void Picture::SetSize(int newWidth, int newHeight)
	{
		width = newWidth;
		height = newHeight;
		stride = WholeMacroblocks(width) * kMacroblock;
		const int points = stride * WholeMacroblocks(height) * kMacroblock;
		y.resize(points);
		u.resize(points / 4);
		v.resize(points / 4);
	}

	const Picture* VideoDecoder::Decode(const uint8_t* data, size_t size)
	{
		BitReader bits(data, size);
		const Picture* shown = nullptr;
		int kind;
		while (bits.FindMarker(kind))
		{
			if (kind == kSequenceMarker)
			{
				ReadSequence(bits);
			}
			else if (kind == kPictureMarker)
			{
				if (!ReadPicture(bits))
				{
					return nullptr;
				}
				if (const Picture* const ready = StartPicture())
				{
					shown = ready;
				}
			}
			else if (kind >= kFirstSliceMarker && kind <= kLastSliceMarker && m_now)
			{
				ReadSlice(bits, kind - kFirstSliceMarker);
			}
		}
		return shown;
	}

	// ---- what goes before the pictures

	void VideoDecoder::ReadSequence(BitReader& bits)
	{
		const int width = bits.Get(12), height = bits.Get(12);
		bits.Get(8);  // the pixels' shape and the pictures a second
		bits.Get(30); // the bits a second and the buffer they need
		if (!ReadQuantizers(bits, m_intraQuantizers))
		{
			memcpy(m_intraQuantizers, kStandardIntra, sizeof(m_intraQuantizers));
		}
		if (!ReadQuantizers(bits, m_interQuantizers))
		{
			memset(m_interQuantizers, kStandardInter, sizeof(m_interQuantizers));
		}
		if (width != m_width || height != m_height)
		{
			m_width = width;
			m_height = height;
			for (Picture& picture : m_store)
			{
				picture.SetSize(width, height);
			}
			m_kept = 0;
			m_now = nullptr;
		}
	}

	// False: there is nothing to be made of it.
	bool VideoDecoder::ReadPicture(BitReader& bits)
	{
		if (!m_width)
		{
			return false;
		}
		bits.Get(10); // its number, in the order in which they are shown
		m_type = bits.Get(3);
		bits.Get(16); // how full the buffer is
		if (m_type < kIntraPicture || m_type > kBothWaysPicture)
		{
			return false;
		}
		if (m_type != kIntraPicture)
		{
			ReadSource(bits, m_fromPast);
		}
		if (m_type == kBothWaysPicture)
		{
			ReadSource(bits, m_fromNext);
		}
		return true;
	}

	void VideoDecoder::ReadSource(BitReader& bits, Source& source)
	{
		source.hasWholeSteps = bits.Get(1);
		source.extraBits = std::max(0, int(bits.Get(3)) - 1);
	}

	// Chooses where the picture that comes in is made. Gives the one to be shown: itself when no other is made from it,
	// or else the one before it.
	const Picture* VideoDecoder::StartPicture()
	{
		if (m_type == kBothWaysPicture)
		{
			m_now = &m_store[2];
			return m_now;
		}
		std::swap(m_past, m_next);
		m_now = m_next;
		const Picture* const shown = m_kept ? m_past : nullptr;
		if (m_kept < 2)
		{
			++m_kept;
		}
		if (m_kept == 1)
		{
			// the past one doesn't exist: at least it is no other than the first, should one be made from it after all
			*m_past = *m_next;
		}
		return shown;
	}

	// ---- macroblocks

	int VideoDecoder::CountMacroblocks() const
	{
		return WholeMacroblocks(m_width) * WholeMacroblocks(m_height);
	}

	VideoDecoder::Position VideoDecoder::PositionOf(int macroblock) const
	{
		const int across = WholeMacroblocks(m_width);
		return {macroblock % across, macroblock / across};
	}

	void VideoDecoder::ResetMotions()
	{
		m_fromPast.motionX = m_fromPast.motionY = 0;
		m_fromNext.motionX = m_fromNext.motionY = 0;
	}

	void VideoDecoder::ResetMeans()
	{
		std::fill(std::begin(m_means), std::end(m_means), kMiddleMean);
	}

	// A slice: macroblocks from the start of a row on.
	void VideoDecoder::ReadSlice(BitReader& bits, int row)
	{
		if (row >= WholeMacroblocks(m_height))
		{
			return;
		}
		m_quantizer = bits.Get(5);
		while (bits.Get(1)) // more follows here, for the future
		{
			bits.Get(8);
			if (bits.IsAtEnd())
			{
				return;
			}
		}
		ResetMotions();
		ResetMeans();
		m_sources = 0;
		int at = row * WholeMacroblocks(m_width) - 1;
		bool isFirst = true;
		do
		{
			const int step = ReadStep(bits);
			if (step < 0)
			{
				return;
			}
			// (the first step only says where the slice starts)
			if (!isFirst && step > 1 && !SkipMacroblocks(at, step - 1))
			{
				return;
			}
			at += isFirst ? step : 1;
			isFirst = false;
			if (at >= CountMacroblocks() || !ReadMacroblock(bits, PositionOf(at)))
			{
				return;
			}
		} while (bits.Peek(23) != 0 && !bits.IsAtEnd()); // 23 zeroes: the next marker
	}

	// How many macroblocks further the next one is; -1 when the data is damaged.
	int VideoDecoder::ReadStep(BitReader& bits) const
	{
		int step = 0;
		for (;;)
		{
			const int code = bits.Get(m_codes.step);
			if (code < 0)
			{
				return -1;
			}
			if (code == kFurther)
			{
				step += kFurtherBy;
			}
			else if (code != kStuffing)
			{
				return step + code;
			}
		}
	}

	// Macroblocks that aren't written are as the picture before, or as the macroblock before when pictures from both
	// sides are used. False: these are more than there are.
	bool VideoDecoder::SkipMacroblocks(int& at, int count)
	{
		ResetMeans();
		if (m_type == kForwardPicture)
		{
			ResetMotions();
			m_sources = kUsesPast;
		}
		for (int i = 0; i < count; ++i)
		{
			if (++at >= CountMacroblocks())
			{
				return false;
			}
			if (m_type != kIntraPicture)
			{
				Predict(PositionOf(at), m_sources);
			}
		}
		return true;
	}

	// False: the data is damaged.
	bool VideoDecoder::ReadMacroblock(BitReader& bits, Position position)
	{
		const int flags = bits.Get(m_codes.macroblock[m_type - 1]);
		if (flags < 0)
		{
			return false;
		}
		if (flags & kNewQuantizer)
		{
			m_quantizer = bits.Get(5);
		}
		const bool isIntra = flags & kIntra;
		if (isIntra)
		{
			ResetMotions();
		}
		else
		{
			ResetMeans();
			ReadMotions(bits, flags);
			m_sources = m_type == kForwardPicture ? int(kUsesPast) : flags & (kUsesPast | kUsesNext);
			Predict(position, m_sources);
		}

		const int allBlocks = (1 << kBlocks) - 1;
		const int written = isIntra ? allBlocks : flags & kHasPattern ? bits.Get(m_codes.pattern) : 0;
		if (written < 0)
		{
			return false;
		}
		for (int number = 0; number < kBlocks; ++number)
		{
			if (written >> (kBlocks - 1 - number) & 1)
			{
				ReadBlock(bits, position, number, isIntra);
			}
		}
		return !bits.IsDamaged();
	}

	void VideoDecoder::ReadMotions(BitReader& bits, int flags)
	{
		if (flags & kUsesPast)
		{
			m_fromPast.motionX = ReadMotion(bits, m_fromPast.extraBits, m_fromPast.motionX);
			m_fromPast.motionY = ReadMotion(bits, m_fromPast.extraBits, m_fromPast.motionY);
		}
		else if (m_type == kForwardPicture)
		{
			m_fromPast.motionX = m_fromPast.motionY = 0;
		}
		if (flags & kUsesNext)
		{
			m_fromNext.motionX = ReadMotion(bits, m_fromNext.extraBits, m_fromNext.motionX);
			m_fromNext.motionY = ReadMotion(bits, m_fromNext.extraBits, m_fromNext.motionY);
		}
	}

	// A motion is written as the difference with the one before, and goes round when it leaves its range.
	int VideoDecoder::ReadMotion(BitReader& bits, int extraBits, int before) const
	{
		const int code = bits.Get(m_codes.motion);
		if (code <= 0)
		{
			return before;
		}
		const bool isNegative = bits.Get(1);
		const int extra = extraBits ? int(bits.Get(extraBits)) : 0;
		const int difference = ((code - 1) << extraBits) + extra + 1;
		const int motion = before + (isNegative ? -difference : difference);
		const int range = 16 << extraBits;
		if (motion < -range)
		{
			return motion + 2 * range;
		}
		return motion >= range ? motion - 2 * range : motion;
	}

	// ---- copying from other pictures

	void VideoDecoder::Predict(Position position, int sources)
	{
		if (sources & kUsesPast)
		{
			PredictFrom(*m_past, m_fromPast, position, false);
		}
		if (sources & kUsesNext)
		{
			PredictFrom(*m_next, m_fromNext, position, sources & kUsesPast);
		}
	}

	void VideoDecoder::PredictFrom(const Picture& picture, const Source& source, Position position, bool mix)
	{
		const int stride = m_now->stride;
		const int rows = WholeMacroblocks(m_height) * kMacroblock;
		const int halvesInStep = source.hasWholeSteps ? 2 : 1;
		const int motionX = source.motionX * halvesInStep, motionY = source.motionY * halvesInStep;
		const int x = position.x * kMacroblock, y = position.y * kMacroblock;
		CopySquare(m_now->y.data(), {picture.y.data(), stride, rows}, kMacroblock, x, y, motionX, motionY, mix);

		// the colours have half the points, so the same motion is half as many of them (rounded towards 0)
		CopySquare(m_now->u.data(), {picture.u.data(), stride / 2, rows / 2}, kMacroblock / 2, x / 2, y / 2,
			motionX / 2, motionY / 2, mix);
		CopySquare(m_now->v.data(), {picture.v.data(), stride / 2, rows / 2}, kMacroblock / 2, x / 2, y / 2,
			motionX / 2, motionY / 2, mix);
	}

	// ---- blocks

	void VideoDecoder::ReadBlock(BitReader& bits, Position position, int number, bool isIntra)
	{
		int coefficients[64] = {};
		int next = 0;
		if (isIntra)
		{
			coefficients[0] = ReadMean(bits, number);
			next = 1;
		}
		else if (bits.Peek(1)) // the first coefficient may be a single 1 bit and a sign: no zeroes and size 1
		{
			bits.Get(1);
			coefficients[0] = Rescale(bits.Get(1) ? -1 : 1, 0, false);
			next = 1;
		}
		for (;;)
		{
			const int code = bits.Get(m_codes.coefficient);
			if (code == kEndOfBlock || code < 0)
			{
				break;
			}
			Coefficient coefficient;
			if (code == kRawCoefficient)
			{
				coefficient = ReadRawCoefficient(bits);
			}
			else
			{
				coefficient = {ZeroesOf(code), bits.Get(1) ? -SizeOf(code) : SizeOf(code)};
			}
			next += coefficient.zeroes;
			if (next > 63)
			{
				bits.SetDamaged();
				break;
			}
			const int place = kZigzag[next++];
			coefficients[place] = std::clamp(Rescale(coefficient.size, place, isIntra), -2048, 2047);
		}
		InverseDct(coefficients);
		int stride;
		uint8_t* const place = BlockPlace(position, number, stride);
		WriteBlock(place, stride, coefficients, !isIntra);
	}

	uint8_t* VideoDecoder::BlockPlace(Position position, int number, int& stride) const
	{
		const bool isLuma = number < kLumaBlocks;
		stride = isLuma ? m_now->stride : m_now->stride / 2;
		std::vector<uint8_t>& plane = isLuma ? m_now->y : number == kLumaBlocks ? m_now->u : m_now->v;
		const int x = isLuma ? position.x * kMacroblock + (number & 1) * kBlock : position.x * kBlock;
		const int y = isLuma ? position.y * kMacroblock + (number >> 1) * kBlock : position.y * kBlock;
		return &plane[y * stride + x];
	}

	// The mean value of an intra block, written as the difference with that of the block of the same colour before it.
	int VideoDecoder::ReadMean(BitReader& bits, int number)
	{
		const bool isLuma = number < kLumaBlocks;
		int& mean = m_means[isLuma ? 0 : number - kLumaBlocks + 1];
		const int count = isLuma ? bits.Get(m_codes.lumaBits) : bits.Get(m_codes.chromaBits);
		if (count > 0)
		{
			int difference = bits.Get(count);
			const bool isNegative = !(difference >> (count - 1));
			if (isNegative)
			{
				difference -= (1 << count) - 1;
			}
			mean += difference;
		}
		return mean;
	}

	// A coefficient as it was before it was made coarser. An even one goes one step towards 0, as the standard says:
	// so that small differences between decoders don't add up.
	int VideoDecoder::Rescale(int size, int place, bool isIntra) const
	{
		int value;
		if (isIntra)
		{
			value = 2 * size * m_quantizer * m_intraQuantizers[place] / 16;
		}
		else
		{
			value = (2 * size + (size > 0 ? 1 : -1)) * m_quantizer * m_interQuantizers[place] / 16;
		}
		if (value % 2 == 0 && value != 0)
		{
			value -= value > 0 ? 1 : -1;
		}
		return value;
	}
} // namespace movie
