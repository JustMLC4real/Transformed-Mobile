#include "bytecode.h"
#include <cstring>

namespace shader
{
	namespace
	{
		constexpr uint32_t kVertexVersion = 0xFFFE, kPixelVersion = 0xFFFF;
		constexpr size_t kMostWords = 1 << 18;

		Op OpOf(uint32_t word)
		{
			return Op(word & 0xFFFF);
		}

		// How many words follow the one with the instruction itself.
		size_t LengthOf(uint32_t word)
		{
			return OpOf(word) == Op::kComment ? word >> 16 & 0x7FFF : word >> 24 & 15;
		}

		File FileOf(uint32_t word)
		{
			return File((word >> 28 & 7) | (word >> 8 & 0x18));
		}

		uint16_t IndexOf(uint32_t word)
		{
			return word & 0x7FF;
		}

		bool IsRelative(uint32_t word)
		{
			return word >> 13 & 1;
		}

		Target TargetOf(uint32_t word)
		{
			const uint32_t modifiers = word >> 20 & 15;
			return {FileOf(word), IndexOf(word), uint8_t(word >> 16 & 15), bool(modifiers & 1), bool(modifiers & 2)};
		}

		Source SourceOf(uint32_t word)
		{
			return {FileOf(word), IndexOf(word), Modifier(word >> 24 & 15), uint8_t(word >> 16), IsRelative(word), 0};
		}

		bool HasTarget(Op op)
		{
			switch (op)
			{
			case Op::kRep:
			case Op::kEndRep:
			case Op::kIf:
			case Op::kIfc:
			case Op::kElse:
			case Op::kEndIf:
			case Op::kBreak:
			case Op::kBreakC:
			case Op::kNop:
				return false;
			default:
				return true;
			}
		}

		bool IsKnown(Op op)
		{
			switch (op)
			{
			case Op::kNop:
			case Op::kMov:
			case Op::kMovA:
			case Op::kAdd:
			case Op::kSub:
			case Op::kMad:
			case Op::kMul:
			case Op::kRcp:
			case Op::kRsq:
			case Op::kDp3:
			case Op::kDp4:
			case Op::kMin:
			case Op::kMax:
			case Op::kSlt:
			case Op::kSge:
			case Op::kExp:
			case Op::kLog:
			case Op::kLrp:
			case Op::kFrc:
			case Op::kPow:
			case Op::kCrs:
			case Op::kAbs:
			case Op::kNrm:
			case Op::kSinCos:
			case Op::kRep:
			case Op::kEndRep:
			case Op::kIfc:
			case Op::kElse:
			case Op::kEndIf:
			case Op::kBreak:
			case Op::kBreakC:
			case Op::kTexKill:
			case Op::kTexLd:
			case Op::kCmp:
			case Op::kDp2Add:
			case Op::kDsx:
			case Op::kDsy:
			case Op::kTexLdd:
			case Op::kTexLdl:
				return true;
			default:
				return false;
			}
		}

		// Reads the instructions one by one.
		class Parser
		{
		public:
			Parser(const uint32_t* words, size_t count, Program& program, std::string& error)
				: m_words(words), m_count(count), m_program(program), m_error(error)
			{
			}

			bool Run()
			{
				if (!m_count || !ReadVersion(m_words[0]))
				{
					return Fail("no shader of model 2 or 3");
				}
				for (size_t at = 1; at < m_count; at += 1 + LengthOf(m_words[at]))
				{
					const Op op = OpOf(m_words[at]);
					if (op == Op::kEnd)
					{
						return true;
					}
					if (at + LengthOf(m_words[at]) >= m_count)
					{
						break;
					}
					if (op != Op::kComment && !Read(m_words[at], m_words + at + 1, LengthOf(m_words[at])))
					{
						return false;
					}
				}
				return Fail("it has no end");
			}

		private:
			bool Fail(const std::string& why)
			{
				m_error = why;
				return false;
			}

			bool ReadVersion(uint32_t word)
			{
				m_program.stage = word >> 16 == kVertexVersion ? Stage::kVertex : Stage::kPixel;
				m_program.model = word >> 8 & 0xFF;
				return (word >> 16 == kVertexVersion || word >> 16 == kPixelVersion) &&
					   (m_program.model == 2 || m_program.model == 3);
			}

			bool Read(uint32_t word, const uint32_t* rest, size_t length)
			{
				switch (OpOf(word))
				{
				case Op::kDcl:
					return ReadDeclaration(rest);
				case Op::kDef:
					m_program.hasFloat.set(IndexOf(rest[0]) % kFloatConstants);
					memcpy(m_program.floats[IndexOf(rest[0]) % kFloatConstants].data(), rest + 1, 16);
					return true;
				case Op::kDefI:
					m_program.hasInt.set(IndexOf(rest[0]) % kIntConstants);
					memcpy(m_program.ints[IndexOf(rest[0]) % kIntConstants].data(), rest + 1, 16);
					return true;
				default:
					return ReadInstruction(word, rest, length);
				}
			}

			bool ReadDeclaration(const uint32_t* rest)
			{
				const File file = FileOf(rest[1]);
				const uint16_t index = IndexOf(rest[1]);
				if (file == File::kSampler)
				{
					static const TextureKind kKinds[] = {
						TextureKind::k2D, TextureKind::kCube, TextureKind::kVolume}; // from 2 on
					const uint32_t kind = rest[0] >> 27 & 15;
					if (kind < 2 || kind > 4 || index >= kSamplers)
					{
						return Fail("a sampler of kind " + std::to_string(kind));
					}
					m_program.samplers[index] = kKinds[kind - 2];
				}
				else if (file != File::kMisc)
				{
					m_program.declarations.push_back(
						{file, index, uint8_t(rest[1] >> 16 & 15), {Usage(rest[0] & 31), uint8_t(rest[0] >> 16 & 15)}});
				}
				return true;
			}

			bool ReadInstruction(uint32_t word, const uint32_t* rest, size_t length)
			{
				Instruction instruction{};
				instruction.op = OpOf(word);
				instruction.control = word >> 16 & 7;
				if (!IsKnown(instruction.op) || word >> 28 & 1)
				{
					return Fail("instruction " + std::to_string(int(instruction.op)) +
								(word >> 28 & 1 ? " with a condition" : ""));
				}
				size_t at = 0;
				instruction.hasTarget = HasTarget(instruction.op);
				if (instruction.hasTarget)
				{
					instruction.target = TargetOf(rest[at++]);
					if (instruction.target.file == File::kTemp)
					{
						m_program.tempCount = std::max(m_program.tempCount, instruction.target.index + 1);
					}
				}
				for (; at < length && instruction.sourceCount < instruction.sources.size(); ++at)
				{
					Source source = SourceOf(rest[at]);
					if (source.isRelative)
					{
						if (source.file != File::kConst || ++at >= length || FileOf(rest[at]) != File::kAddress)
						{
							return Fail("a register by way of another");
						}
						source.addressPart = rest[at] >> 16 & 3;
						m_program.usesAnyFloat = true;
					}
					if (source.file == File::kConst && source.index >= kFloatConstants)
					{
						return Fail("constant " + std::to_string(source.index));
					}
					if (source.file == File::kConstInt &&
						(source.index >= kIntConstants || !m_program.hasInt[source.index]))
					{
						return Fail("a whole number that the game sets");
					}
					if (source.file == File::kConst && !source.isRelative && !m_program.hasFloat[source.index])
					{
						m_program.usedFloats.set(source.index);
					}
					if (source.file == File::kTemp)
					{
						m_program.tempCount = std::max(m_program.tempCount, source.index + 1);
					}
					instruction.sources[instruction.sourceCount++] = source;
				}
				m_program.instructions.push_back(instruction);
				return true;
			}

			const uint32_t* m_words;
			size_t m_count;
			Program& m_program;
			std::string& m_error;
		};
	} // namespace

	size_t CountWords(const uint32_t* words)
	{
		for (size_t at = 1; at < kMostWords; at += 1 + LengthOf(words[at]))
		{
			if (OpOf(words[at]) == Op::kEnd)
			{
				return at + 1;
			}
		}
		return 0;
	}

	std::vector<uint8_t> ConstantsOf(const Program& program)
	{
		std::vector<uint8_t> numbers;
		for (int i = 0; i < kFloatConstants; ++i)
		{
			if (program.usesAnyFloat || program.usedFloats[i])
			{
				numbers.push_back(uint8_t(i));
			}
		}
		return numbers;
	}

	bool Parse(const uint32_t* words, size_t count, Program& program, std::string& error)
	{
		program = {};
		return Parser(words, count, program, error).Run();
	}
} // namespace shader
