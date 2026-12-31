// The game's shaders as Direct3D 9 gets them: shader model 2 and 3, a list of 32-bit words. This takes one apart into
// its instructions, and tells what it declares and uses. translate.h makes SPIR-V of it.
#pragma once
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace shader
{
	enum class Stage : uint8_t
	{
		kVertex,
		kPixel
	};

	// (the numbers are Direct3D's)
	enum class Op : uint16_t
	{
		kNop = 0,
		kMov = 1,
		kAdd = 2,
		kSub = 3,
		kMad = 4,
		kMul = 5,
		kRcp = 6,
		kRsq = 7,
		kDp3 = 8,
		kDp4 = 9,
		kMin = 10,
		kMax = 11,
		kSlt = 12,
		kSge = 13,
		kExp = 14,
		kLog = 15,
		kLrp = 18,
		kFrc = 19,
		kDcl = 31,
		kPow = 32,
		kCrs = 33,
		kAbs = 35,
		kNrm = 36,
		kSinCos = 37,
		kRep = 38,
		kEndRep = 39,
		kIf = 40,
		kIfc = 41,
		kElse = 42,
		kEndIf = 43,
		kBreak = 44,
		kBreakC = 45,
		kMovA = 46,
		kDefB = 47,
		kDefI = 48,
		kTexKill = 65,
		kTexLd = 66,
		kDef = 81,
		kCmp = 88,
		kDp2Add = 90,
		kDsx = 91,
		kDsy = 92,
		kTexLdd = 93,
		kTexLdl = 95,
		kComment = 0xFFFE,
		kEnd = 0xFFFF
	};

	// (Direct3D's again; in a vertex shader the texture coordinates are its outputs)
	enum class File : uint8_t
	{
		kTemp = 0,
		kInput = 1,
		kConst = 2,
		kAddress = 3,
		kPositionOut = 4,
		kColourOut = 5,
		kOutput = 6,
		kConstInt = 7,
		kPixelOut = 8,
		kDepthOut = 9,
		kSampler = 10,
		kConstBool = 14,
		kMisc = 17
	};

	enum class Modifier : uint8_t
	{
		kNone = 0,
		kNegate = 1,
		kAbs = 11,
		kNegateAbs = 12
	};

	enum class Compare : uint8_t
	{
		kGreater = 1,
		kEqual = 2,
		kGreaterEqual = 3,
		kLess = 4,
		kNotEqual = 5,
		kLessEqual = 6
	};

	// How a texld reads its texture.
	enum class TexLd : uint8_t
	{
		kPlain = 0,
		kProjected = 1,
		kBiased = 2
	};

	struct Source
	{
		File file;
		uint16_t index;
		Modifier modifier;
		uint8_t swizzle; // 2 bits for each part
		bool isRelative; // the constant so many further as the address register says
		uint8_t addressPart;

		int Part(int part) const { return swizzle >> (2 * part) & 3; }
	};

	struct Target
	{
		File file;
		uint16_t index;
		uint8_t mask;
		bool isSaturated;
		bool isHalf; // half precision will do
	};

	struct Instruction
	{
		Op op;
		uint8_t control; // Compare or TexLd
		bool hasTarget;
		uint8_t sourceCount;
		Target target;
		std::array<Source, 4> sources;
	};

	enum class Usage : uint8_t
	{
		kPosition = 0,
		kBlendWeight = 1,
		kBlendIndices = 2,
		kNormal = 3,
		kPointSize = 4,
		kTexCoord = 5,
		kTangent = 6,
		kBinormal = 7,
		kColour = 10,
		kFog = 11,
		kDepth = 12
	};

	struct Semantic
	{
		Usage usage;
		uint8_t index;

		bool operator==(const Semantic& other) const { return usage == other.usage && index == other.index; }
	};

	struct Declaration
	{
		File file; // kInput or kOutput
		uint16_t index;
		uint8_t mask;
		Semantic semantic;
	};

	enum class TextureKind : uint8_t
	{
		kNone,
		k2D,
		kCube,
		kVolume
	};

	constexpr int kSamplers = 16, kFloatConstants = 256, kIntConstants = 16;

	struct Program
	{
		Stage stage;
		uint8_t model; // 2 or 3
		std::vector<Declaration> declarations;
		std::vector<Instruction> instructions;
		std::array<TextureKind, kSamplers> samplers{};

		// Constants that the shader brings itself
		std::bitset<kFloatConstants> hasFloat;
		std::array<std::array<float, 4>, kFloatConstants> floats;
		std::bitset<kIntConstants> hasInt;
		std::array<std::array<int32_t, 4>, kIntConstants> ints;

		std::bitset<kFloatConstants> usedFloats; // of those that the game sets, by their number
		bool usesAnyFloat = false;               // and others by way of the address register
		int tempCount = 0;
	};

	// The numbers of the constants that have to be given to it.
	std::vector<uint8_t> ConstantsOf(const Program& program);

	// Whether it could be read; error: why not.
	bool Parse(const uint32_t* words, size_t count, Program& program, std::string& error);

	// The number of words up to and with the last; 0 when there is no end within the most that a shader can have.
	size_t CountWords(const uint32_t* words);

	// Takes the mark for half precision off where it shows: a half ends at 65504 and has 11 bits.
	void KeepPreciseWhereItShows(Program& program);
} // namespace shader
