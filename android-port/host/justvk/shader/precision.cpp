// Where the game's half precision shows, and where not. Its shaders say of many results that a half will do, which
// saves a phone's chip much work; the PC's chips never listened to that. Two things then go wrong, and are kept precise
// here.
#include "bytecode.h"

namespace shader
{
	namespace
	{
		bool IsTemp(const Source& source)
		{
			return source.file == File::kTemp;
		}

		bool WritesTemp(const Instruction& instruction)
		{
			return instruction.hasTarget && instruction.op != Op::kTexKill && instruction.target.file == File::kTemp;
		}

		bool IsSame(const Source& a, const Source& b)
		{
			return a.file == b.file && a.index == b.index && a.swizzle == b.swizzle && a.modifier == b.modifier;
		}

		// The square of a length over 255 doesn't fit in a half: a direction made out of two places became 0. So the
		// length of what isn't a half itself is worked out in full.
		void KeepLengthsPrecise(Program& program)
		{
			std::vector<uint8_t> halves(
				program.tempCount); // of each register the parts that a half was written to last
			for (Instruction& instruction : program.instructions)
			{
				const Source& source = instruction.sources[0];
				const bool isLength = instruction.op == Op::kRcp || instruction.op == Op::kRsq ||
									  instruction.op == Op::kNrm ||
									  (instruction.op == Op::kDp3 && IsSame(source, instruction.sources[1]));
				if (isLength && !(IsTemp(source) && halves[source.index] >> source.Part(0) & 1))
				{
					instruction.target.isHalf = false;
				}
				if (WritesTemp(instruction))
				{
					uint8_t& parts = halves[instruction.target.index];
					parts =
						instruction.target.isHalf ? parts | instruction.target.mask : parts & ~instruction.target.mask;
				}
			}
		}

		// All that a place in a texture or a derivative is made from: chrome came out as grain otherwise. From the last
		// instruction back to the first.
		void KeepPlacesPrecise(Program& program)
		{
			std::vector<uint8_t> isNeeded(program.tempCount); // the parts of each register that must be precise
			bool hasLoop = false;
			for (const Instruction& instruction : program.instructions)
			{
				hasLoop |= instruction.op == Op::kRep;
			}

			// (what is needed at a loop's start is needed at its end too)
			const int rounds = hasLoop ? 3 : 1;
			for (int round = 0; round < rounds; ++round)
			{
				int depth = 0;
				for (size_t i = program.instructions.size(); i-- > 0;)
				{
					Instruction& instruction = program.instructions[i];
					depth += instruction.op == Op::kEndIf;
					depth -= instruction.op == Op::kIfc;
					if (!instruction.hasTarget || instruction.op == Op::kTexKill)
					{
						continue;
					}
					const Target& target = instruction.target;
					const bool isPrecise = WritesTemp(instruction) && isNeeded[target.index] & target.mask;
					if (isPrecise)
					{
						instruction.target.isHalf = false;
						if (!depth && !hasLoop)
						{
							isNeeded[target.index] &= ~target.mask;
						}
					}
					const bool isPlace = instruction.op == Op::kTexLd || instruction.op == Op::kTexLdl ||
										 instruction.op == Op::kTexLdd || instruction.op == Op::kDsx ||
										 instruction.op == Op::kDsy;
					for (int s = 0; (isPrecise || isPlace) && s < instruction.sourceCount; ++s)
					{
						const Source& source = instruction.sources[s];
						for (int part = 0; IsTemp(source) && part < 4; ++part)
						{
							isNeeded[source.index] |= 1 << source.Part(part);
						}
					}
				}
			}
		}
	} // namespace

	void KeepPreciseWhereItShows(Program& program)
	{
		if (program.stage == Stage::kPixel)
		{
			KeepLengthsPrecise(program);
			KeepPlacesPrecise(program);
		}
	}
} // namespace shader
