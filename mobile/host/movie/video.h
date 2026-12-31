// MPEG-1 video, one coded picture at a time.
#pragma once
#include "bits.h"
#include <vector>

namespace movie
{
	const int kMacroblock = 16; // pixels

	inline int WholeMacroblocks(int pixels)
	{
		return (pixels + kMacroblock - 1) / kMacroblock;
	}

	// Brightness (y) for each pixel, colour (u and v) for every 2x2 of them. The planes hold whole macroblocks.
	struct Picture
	{
		int width = 0, height = 0;
		int stride = 0; // of the brightness; half of it for the colours
		std::vector<uint8_t> y, u, v;

		void SetSize(int newWidth, int newHeight);
	};

	class VideoDecoder
	{
	public:
		// Takes in a coded picture and gives the one that is to be shown next: often not the same, as a picture that
		// others are made from comes before them. nullptr: none yet. What is given stays good until the next call.
		const Picture* Decode(const uint8_t* data, size_t size);

		// The picture that is still to be shown when the movie is over; nullptr when there was none.
		const Picture* Last() const { return m_kept ? m_next : nullptr; }

		// 0 until the first picture.
		int Width() const { return m_width; }

		int Height() const { return m_height; }

	private:
		enum PictureType
		{
			kIntraPicture = 1,
			kForwardPicture = 2,
			kBothWaysPicture = 3
		};

		// Where pixels come from: the picture before or the one after.
		struct Source
		{
			bool hasWholeSteps; // else half pixels
			int extraBits;      // that a motion has after its code
			int motionX, motionY;
		};

		struct Position
		{
			int x, y; // in macroblocks
		};

		void ReadSequence(BitReader& bits);
		bool ReadPicture(BitReader& bits);
		static void ReadSource(BitReader& bits, Source& source);
		const Picture* StartPicture();

		void ReadSlice(BitReader& bits, int row);
		int ReadStep(BitReader& bits) const;
		bool SkipMacroblocks(int& at, int count);
		bool ReadMacroblock(BitReader& bits, Position position);
		void ReadMotions(BitReader& bits, int flags);
		int ReadMotion(BitReader& bits, int extraBits, int before) const;
		void ResetMotions();
		void ResetMeans();

		void Predict(Position position, int sources);
		void PredictFrom(const Picture& picture, const Source& source, Position position, bool mix);

		void ReadBlock(BitReader& bits, Position position, int number, bool isIntra);
		uint8_t* BlockPlace(Position position, int number, int& stride) const;
		int ReadMean(BitReader& bits, int number);
		int Rescale(int size, int place, bool isIntra) const;

		Position PositionOf(int macroblock) const;
		int CountMacroblocks() const;

		const Codes& m_codes = Codes::Get();
		int m_width = 0, m_height = 0;
		uint8_t m_intraQuantizers[64], m_interQuantizers[64];

		// Two pictures that others are made from, and one that is only shown.
		Picture m_store[3];
		Picture* m_past = &m_store[0];
		Picture* m_next = &m_store[1];
		Picture* m_now = nullptr; // the one being made
		int m_kept = 0;           // how many of the past and the next one there are

		int m_type = 0;
		Source m_fromPast = {}, m_fromNext = {};

		// What goes on from macroblock to macroblock.
		int m_quantizer = 1;
		int m_sources = 0;   // kUsesPast and kUsesNext, as the macroblock before
		int m_means[3] = {}; // of the last block of y, u and v
	};
} // namespace movie
