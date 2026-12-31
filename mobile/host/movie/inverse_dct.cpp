// The inverse cosine transform in whole numbers: the Chen-Wang method with 11 multiplications for 8 values, first over
// the rows and then over the columns. Every device gives exactly the same points this way.
#include "inverse_dct.h"

namespace movie
{
	namespace
	{
		// 2048 * sqrt(2) * cos(number * pi / 16)
		const int kCos1 = 2841, kCos2 = 2676, kCos3 = 2408, kCos5 = 1609, kCos6 = 1108, kCos7 = 565;

		struct Rows
		{
			enum
			{
				kDistance = 1,
				kScaleBits = 11,
				kHalf = 128,
				kExtraHalf = 0,
				kExtraBits = 0,
				kResultBits = 8
			};
		};

		// The columns drop three bits along the way, or 32 would not be enough.
		struct Columns
		{
			enum
			{
				kDistance = 8,
				kScaleBits = 8,
				kHalf = 8192,
				kExtraHalf = 4,
				kExtraBits = 3,
				kResultBits = 14
			};
		};

		int TimesHalfRoot(int value) // times sqrt(1/2)
		{
			return (181 * value + 128) >> 8;
		}

		template <class Pass>
		void Transform(int* line)
		{
			const auto in = [line](int number)
			{
				return line[number * Pass::kDistance];
			};
			const auto drop = [](int value)
			{
				return value >> Pass::kExtraBits;
			};

			const int with1And7 = kCos7 * (in(1) + in(7)) + Pass::kExtraHalf;
			const int turned1 = drop(with1And7 + (kCos1 - kCos7) * in(1));
			const int turned7 = drop(with1And7 - (kCos1 + kCos7) * in(7));
			const int with5And3 = kCos3 * (in(5) + in(3)) + Pass::kExtraHalf;
			const int turned5 = drop(with5And3 - (kCos3 - kCos5) * in(5));
			const int turned3 = drop(with5And3 - (kCos3 + kCos5) * in(3));
			const int with2And6 = kCos6 * (in(2) + in(6)) + Pass::kExtraHalf;
			const int turned6 = drop(with2And6 - (kCos2 + kCos6) * in(6));
			const int turned2 = drop(with2And6 + (kCos2 - kCos6) * in(2));

			const int first = (in(0) << Pass::kScaleBits) + Pass::kHalf;
			const int middle = in(4) << Pass::kScaleBits;
			const int even[4] = {
				first + middle + turned2, first - middle + turned6, first - middle - turned6, first + middle - turned2};

			const int difference15 = turned1 - turned5, difference73 = turned7 - turned3;
			const int odd[4] = {turned1 + turned5, TimesHalfRoot(difference15 + difference73),
				TimesHalfRoot(difference15 - difference73), turned7 + turned3};

			for (int i = 0; i < 4; ++i)
			{
				line[i * Pass::kDistance] = (even[i] + odd[i]) >> Pass::kResultBits;
				line[(7 - i) * Pass::kDistance] = (even[i] - odd[i]) >> Pass::kResultBits;
			}
		}

		// Many rows have only their first value: the outcome is the same everywhere then.
		bool FillFlatRow(int* row)
		{
			for (int i = 1; i < 8; ++i)
			{
				if (row[i])
				{
					return false;
				}
			}
			const int value = row[0] << 3;
			for (int i = 0; i < 8; ++i)
			{
				row[i] = value;
			}
			return true;
		}
	} // namespace

	void InverseDct(int* block)
	{
		for (int y = 0; y < 8; ++y)
		{
			int* const row = block + y * 8;
			if (!FillFlatRow(row))
			{
				Transform<Rows>(row);
			}
		}
		for (int x = 0; x < 8; ++x)
		{
			Transform<Columns>(block + x);
		}
	}
} // namespace movie
