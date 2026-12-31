// The tables of codes, as the MPEG-1 video standard (ISO/IEC 11172-2, annex B) gives them.
#include "codes.h"

namespace movie
{
	namespace
	{
		const Code kSteps[] = {{"1", 1}, {"011", 2}, {"010", 3}, {"0011", 4}, {"0010", 5}, {"00011", 6}, {"00010", 7},
			{"0000111", 8}, {"0000110", 9}, {"00001011", 10}, {"00001010", 11}, {"00001001", 12}, {"00001000", 13},
			{"00000111", 14}, {"00000110", 15}, {"0000010111", 16}, {"0000010110", 17}, {"0000010101", 18},
			{"0000010100", 19}, {"0000010011", 20}, {"0000010010", 21}, {"00000100011", 22}, {"00000100010", 23},
			{"00000100001", 24}, {"00000100000", 25}, {"00000011111", 26}, {"00000011110", 27}, {"00000011101", 28},
			{"00000011100", 29}, {"00000011011", 30}, {"00000011010", 31}, {"00000011001", 32}, {"00000011000", 33},
			{"00000001111", kStuffing}, {"00000001000", kFurther}};

		const Code kIntraPictureMacroblocks[] = {{"1", kIntra}, {"01", kIntra | kNewQuantizer}};

		const Code kForwardPictureMacroblocks[] = {{"1", kUsesPast | kHasPattern}, {"01", kHasPattern},
			{"001", kUsesPast}, {"00011", kIntra}, {"00010", kUsesPast | kHasPattern | kNewQuantizer},
			{"00001", kHasPattern | kNewQuantizer}, {"000001", kIntra | kNewQuantizer}};

		const Code kBothWaysPictureMacroblocks[] = {{"10", kUsesPast | kUsesNext},
			{"11", kUsesPast | kUsesNext | kHasPattern}, {"010", kUsesNext}, {"011", kUsesNext | kHasPattern},
			{"0010", kUsesPast}, {"0011", kUsesPast | kHasPattern}, {"00011", kIntra},
			{"00010", kUsesPast | kUsesNext | kHasPattern | kNewQuantizer},
			{"000011", kUsesPast | kHasPattern | kNewQuantizer}, {"000010", kUsesNext | kHasPattern | kNewQuantizer},
			{"000001", kIntra | kNewQuantizer}};

		const Code kPatterns[] = {{"111", 60}, {"1101", 4}, {"1100", 8}, {"1011", 16}, {"1010", 32}, {"10011", 12},
			{"10010", 48}, {"10001", 20}, {"10000", 40}, {"01111", 28}, {"01110", 44}, {"01101", 52}, {"01100", 56},
			{"01011", 1}, {"01010", 61}, {"01001", 2}, {"01000", 62}, {"001111", 24}, {"001110", 36}, {"001101", 3},
			{"001100", 63}, {"0010111", 5}, {"0010110", 9}, {"0010101", 17}, {"0010100", 33}, {"0010011", 6},
			{"0010010", 10}, {"0010001", 18}, {"0010000", 34}, {"00011111", 7}, {"00011110", 11}, {"00011101", 19},
			{"00011100", 35}, {"00011011", 13}, {"00011010", 49}, {"00011001", 21}, {"00011000", 41}, {"00010111", 14},
			{"00010110", 50}, {"00010101", 22}, {"00010100", 42}, {"00010011", 15}, {"00010010", 51}, {"00010001", 23},
			{"00010000", 43}, {"00001111", 25}, {"00001110", 37}, {"00001101", 26}, {"00001100", 38}, {"00001011", 29},
			{"00001010", 45}, {"00001001", 53}, {"00001000", 57}, {"00000111", 30}, {"00000110", 46}, {"00000101", 54},
			{"00000100", 58}, {"000000111", 31}, {"000000110", 47}, {"000000101", 55}, {"000000100", 59},
			{"000000011", 27}, {"000000010", 39}};

		const Code kMotions[] = {{"1", 0}, {"01", 1}, {"001", 2}, {"0001", 3}, {"000011", 4}, {"0000101", 5},
			{"0000100", 6}, {"0000011", 7}, {"000001011", 8}, {"000001010", 9}, {"000001001", 10}, {"0000010001", 11},
			{"0000010000", 12}, {"0000001111", 13}, {"0000001110", 14}, {"0000001101", 15}, {"0000001100", 16}};

		const Code kLumaBits[] = {{"100", 0}, {"00", 1}, {"01", 2}, {"101", 3}, {"110", 4}, {"1110", 5}, {"11110", 6},
			{"111110", 7}, {"1111110", 8}, {"11111110", 9}, {"111111110", 10}, {"111111111", 11}};

		const Code kChromaBits[] = {{"00", 0}, {"01", 1}, {"10", 2}, {"110", 3}, {"1110", 4}, {"11110", 5},
			{"111110", 6}, {"1111110", 7}, {"11111110", 8}, {"111111110", 9}, {"1111111110", 10}, {"1111111111", 11}};

		const Code kCoefficients[] = {{"10", kEndOfBlock}, {"000001", kRawCoefficient}, {"11", ZeroesAndSize(0, 1)},
			{"011", ZeroesAndSize(1, 1)}, {"0100", ZeroesAndSize(0, 2)}, {"0101", ZeroesAndSize(2, 1)},
			{"00101", ZeroesAndSize(0, 3)}, {"00111", ZeroesAndSize(3, 1)}, {"00110", ZeroesAndSize(4, 1)},
			{"000110", ZeroesAndSize(1, 2)}, {"000111", ZeroesAndSize(5, 1)}, {"000101", ZeroesAndSize(6, 1)},
			{"000100", ZeroesAndSize(7, 1)}, {"0000110", ZeroesAndSize(0, 4)}, {"0000100", ZeroesAndSize(2, 2)},
			{"0000111", ZeroesAndSize(8, 1)}, {"0000101", ZeroesAndSize(9, 1)}, {"00100110", ZeroesAndSize(0, 5)},
			{"00100001", ZeroesAndSize(0, 6)}, {"00100101", ZeroesAndSize(1, 3)}, {"00100100", ZeroesAndSize(3, 2)},
			{"00100111", ZeroesAndSize(10, 1)}, {"00100011", ZeroesAndSize(11, 1)}, {"00100010", ZeroesAndSize(12, 1)},
			{"00100000", ZeroesAndSize(13, 1)}, {"0000001010", ZeroesAndSize(0, 7)},
			{"0000001100", ZeroesAndSize(1, 4)}, {"0000001011", ZeroesAndSize(2, 3)},
			{"0000001111", ZeroesAndSize(4, 2)}, {"0000001001", ZeroesAndSize(5, 2)},
			{"0000001110", ZeroesAndSize(14, 1)}, {"0000001101", ZeroesAndSize(15, 1)},
			{"0000001000", ZeroesAndSize(16, 1)}, {"000000011101", ZeroesAndSize(0, 8)},
			{"000000011000", ZeroesAndSize(0, 9)}, {"000000010011", ZeroesAndSize(0, 10)},
			{"000000010000", ZeroesAndSize(0, 11)}, {"000000011011", ZeroesAndSize(1, 5)},
			{"000000010100", ZeroesAndSize(2, 4)}, {"000000011100", ZeroesAndSize(3, 3)},
			{"000000010010", ZeroesAndSize(4, 3)}, {"000000011110", ZeroesAndSize(6, 2)},
			{"000000010101", ZeroesAndSize(7, 2)}, {"000000010001", ZeroesAndSize(8, 2)},
			{"000000011111", ZeroesAndSize(17, 1)}, {"000000011010", ZeroesAndSize(18, 1)},
			{"000000011001", ZeroesAndSize(19, 1)}, {"000000010111", ZeroesAndSize(20, 1)},
			{"000000010110", ZeroesAndSize(21, 1)}, {"0000000011010", ZeroesAndSize(0, 12)},
			{"0000000011001", ZeroesAndSize(0, 13)}, {"0000000011000", ZeroesAndSize(0, 14)},
			{"0000000010111", ZeroesAndSize(0, 15)}, {"0000000010110", ZeroesAndSize(1, 6)},
			{"0000000010101", ZeroesAndSize(1, 7)}, {"0000000010100", ZeroesAndSize(2, 5)},
			{"0000000010011", ZeroesAndSize(3, 4)}, {"0000000010010", ZeroesAndSize(5, 3)},
			{"0000000010001", ZeroesAndSize(9, 2)}, {"0000000010000", ZeroesAndSize(10, 2)},
			{"0000000011111", ZeroesAndSize(22, 1)}, {"0000000011110", ZeroesAndSize(23, 1)},
			{"0000000011101", ZeroesAndSize(24, 1)}, {"0000000011100", ZeroesAndSize(25, 1)},
			{"0000000011011", ZeroesAndSize(26, 1)}, {"00000000011111", ZeroesAndSize(0, 16)},
			{"00000000011110", ZeroesAndSize(0, 17)}, {"00000000011101", ZeroesAndSize(0, 18)},
			{"00000000011100", ZeroesAndSize(0, 19)}, {"00000000011011", ZeroesAndSize(0, 20)},
			{"00000000011010", ZeroesAndSize(0, 21)}, {"00000000011001", ZeroesAndSize(0, 22)},
			{"00000000011000", ZeroesAndSize(0, 23)}, {"00000000010111", ZeroesAndSize(0, 24)},
			{"00000000010110", ZeroesAndSize(0, 25)}, {"00000000010101", ZeroesAndSize(0, 26)},
			{"00000000010100", ZeroesAndSize(0, 27)}, {"00000000010011", ZeroesAndSize(0, 28)},
			{"00000000010010", ZeroesAndSize(0, 29)}, {"00000000010001", ZeroesAndSize(0, 30)},
			{"00000000010000", ZeroesAndSize(0, 31)}, {"000000000011000", ZeroesAndSize(0, 32)},
			{"000000000010111", ZeroesAndSize(0, 33)}, {"000000000010110", ZeroesAndSize(0, 34)},
			{"000000000010101", ZeroesAndSize(0, 35)}, {"000000000010100", ZeroesAndSize(0, 36)},
			{"000000000010011", ZeroesAndSize(0, 37)}, {"000000000010010", ZeroesAndSize(0, 38)},
			{"000000000010001", ZeroesAndSize(0, 39)}, {"000000000010000", ZeroesAndSize(0, 40)},
			{"000000000011111", ZeroesAndSize(1, 8)}, {"000000000011110", ZeroesAndSize(1, 9)},
			{"000000000011101", ZeroesAndSize(1, 10)}, {"000000000011100", ZeroesAndSize(1, 11)},
			{"000000000011011", ZeroesAndSize(1, 12)}, {"000000000011010", ZeroesAndSize(1, 13)},
			{"000000000011001", ZeroesAndSize(1, 14)}, {"0000000000010011", ZeroesAndSize(1, 15)},
			{"0000000000010010", ZeroesAndSize(1, 16)}, {"0000000000010001", ZeroesAndSize(1, 17)},
			{"0000000000010000", ZeroesAndSize(1, 18)}, {"0000000000010100", ZeroesAndSize(6, 3)},
			{"0000000000011010", ZeroesAndSize(11, 2)}, {"0000000000011001", ZeroesAndSize(12, 2)},
			{"0000000000011000", ZeroesAndSize(13, 2)}, {"0000000000010111", ZeroesAndSize(14, 2)},
			{"0000000000010110", ZeroesAndSize(15, 2)}, {"0000000000010101", ZeroesAndSize(16, 2)},
			{"0000000000011111", ZeroesAndSize(27, 1)}, {"0000000000011110", ZeroesAndSize(28, 1)},
			{"0000000000011101", ZeroesAndSize(29, 1)}, {"0000000000011100", ZeroesAndSize(30, 1)},
			{"0000000000011011", ZeroesAndSize(31, 1)}};
	} // namespace

	Codes::Codes()
		: step(kSteps), macroblock{kIntraPictureMacroblocks, kForwardPictureMacroblocks, kBothWaysPictureMacroblocks},
		  pattern(kPatterns), motion(kMotions), lumaBits(kLumaBits), chromaBits(kChromaBits), coefficient(kCoefficients)
	{
	}

	const Codes& Codes::Get()
	{
		static const Codes codes;
		return codes;
	}
} // namespace movie
