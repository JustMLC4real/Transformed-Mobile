#include "own_pixel.h"
#include <map>
#include <utility>

namespace justmtl
{
	namespace
	{
		using namespace shader;

		// What is known of one part of a register.
		struct Value
		{
			enum Kind
			{
				kUnknown,
				kNumber,
				kInput // part `part` of what comes from the vertices in register `index`
			};

			Kind kind = kUnknown;
			float number = 0;
			int index = 0, part = 0;

			bool IsNumber(float wanted) const { return kind == kNumber && number == wanted; }
		};

		class Reader
		{
		public:
			explicit Reader(const Program& program) : m_program(program) {}

			uint16_t StraightSamplers()
			{
				uint16_t read = 0, bent = 0;
				int depth = 0; // of the branches
				for (const Instruction& instruction : m_program.instructions)
				{
					switch (instruction.op)
					{
					case Op::kRep: // (what is read may have been changed the time before)
						return 0;
					case Op::kIf:
					case Op::kIfc:
						++depth;
						break;
					case Op::kEndIf:
						--depth;
						break;
					case Op::kTexLd:
					case Op::kTexLdl:
					case Op::kTexLdd:
					{
						const uint16_t bit = uint16_t(1 << instruction.sources[1].index);
						read |= bit;
						bent |= IsStraight(instruction) ? 0 : bit;
						break;
					}
					default:
						break;
					}
					if (instruction.hasTarget && instruction.target.file == File::kTemp)
					{
						Write(instruction, depth > 0);
					}
				}
				return read & ~bent;
			}

		private:
			Value Read(const Source& source, int part) const
			{
				if (source.isRelative || source.modifier != Modifier::kNone)
				{
					return {};
				}
				const int from = source.Part(part);
				switch (source.file)
				{
				case File::kTemp:
				{
					const auto found = m_temps.find({source.index, from});
					return found != m_temps.end() ? found->second : Value{};
				}
				case File::kInput:
					return {Value::kInput, 0, source.index, from};
				case File::kConst:
					return m_program.hasFloat[source.index]
							   ? Value{Value::kNumber, m_program.floats[source.index][size_t(from)], 0, 0}
							   : Value{};
				default:
					return {};
				}
			}

			Value Result(const Instruction& instruction, int part) const
			{
				if (instruction.op == Op::kMov)
				{
					return Read(instruction.sources[0], part);
				}
				if (instruction.op == Op::kMul) // (the compiler makes `float4(at.xy, 0, 0)` of it, with ones and zeroes)
				{
					const Value a = Read(instruction.sources[0], part), b = Read(instruction.sources[1], part);
					return a.IsNumber(1) || b.IsNumber(0) ? b : b.IsNumber(1) || a.IsNumber(0) ? a : Value{};
				}
				return {};
			}

			void Write(const Instruction& instruction, bool isBranch)
			{
				std::array<Value, 4> results;
				for (int part = 0; part < 4 && !isBranch && !instruction.target.isSaturated; ++part)
				{
					results[size_t(part)] = Result(instruction, part);
				}
				for (int part = 0; part < 4; ++part)
				{
					if (instruction.target.mask >> part & 1)
					{
						m_temps[{instruction.target.index, part}] = results[size_t(part)];
					}
				}
			}

			bool IsStraight(const Instruction& instruction) const
			{
				const Value x = Read(instruction.sources[0], 0), y = Read(instruction.sources[0], 1);
				const bool isPlain = instruction.op == Op::kTexLdl ||
									 (instruction.op == Op::kTexLd && TexLd(instruction.control) == TexLd::kPlain);
				return isPlain && x.kind == Value::kInput && y.kind == Value::kInput && x.index == y.index && x.part == 0 &&
					   y.part == 1;
			}

			const Program& m_program;
			std::map<std::pair<int, int>, Value> m_temps; // by register and part
		};
	} // namespace

	uint16_t StraightSamplers(const shader::Program& program)
	{
		return program.stage == shader::Stage::kPixel ? Reader(program).StraightSamplers() : 0;
	}
} // namespace justmtl
