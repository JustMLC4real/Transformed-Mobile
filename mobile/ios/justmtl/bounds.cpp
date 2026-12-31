#include "bounds.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace justmtl
{
	namespace
	{
		using namespace shader;
		typedef Formula::Kind Kind;
		typedef Formula::Step Step;

		// ---- from a shader to formulas

		// Goes through a shader once, and notes for each part of each register how it came about.
		class Reader
		{
		public:
			explicit Reader(const Program& program) : m_program(program)
			{
				m_steps.push_back({}); // kAnything is step 0
				for (size_t i = 0; i < program.instructions.size(); ++i)
				{
					if (program.instructions[i].op == Op::kRep)
					{
						ForgetWhatChanges(i);
					}
					Take(program.instructions[i]);
				}
			}

			bool CanTell() const { return m_canTell; }

			const std::vector<uint16_t>& LeftOut() const { return m_leftOut; }

			uint16_t Output(int index, int part) const { return Find(File::kOutput, index, part); }

			// Only what the step needs, in the same order.
			Formula FormulaOf(uint16_t wanted) const
			{
				std::vector<bool> isNeeded(m_steps.size());
				isNeeded[wanted] = true;
				for (size_t i = wanted + 1u; i-- > 0;)
				{
					const Step& step = m_steps[i];
					if (isNeeded[i] && step.kind >= Kind::kAdd)
					{
						isNeeded[step.a] = isNeeded[step.b] = isNeeded[step.c] = true;
					}
				}
				Formula formula;
				std::vector<uint16_t> places(m_steps.size());
				for (size_t i = 0; i <= wanted; ++i)
				{
					if (isNeeded[i])
					{
						Step step = m_steps[i];
						step.a = places[step.a];
						step.b = places[step.b];
						step.c = places[step.c];
						places[i] = uint16_t(formula.steps.size());
						formula.steps.push_back(step);
					}
				}
				return formula;
			}

		private:
			struct Part
			{
				File file;
				int index, part;

				bool operator<(const Part& other) const
				{
					return std::tie(file, index, part) < std::tie(other.file, other.index, other.part);
				}
			};

			uint16_t Find(File file, int index, int part) const
			{
				const auto found = m_values.find({file, index, part});
				return found != m_values.end() ? found->second : 0;
			}

			uint16_t Add(const Step& step)
			{
				// (the four parts of a register are mostly the same thing)
				for (size_t i = 0; i < m_steps.size(); ++i)
				{
					if (IsSame(m_steps[i], step))
					{
						return uint16_t(i);
					}
				}
				m_steps.push_back(step);
				return uint16_t(m_steps.size() - 1);
			}

			static bool IsSame(const Step& a, const Step& b)
			{
				return a.kind == b.kind && a.part == b.part && a.index == b.index && a.a == b.a && a.b == b.b && a.c == b.c &&
					   a.range.low == b.range.low && a.range.high == b.range.high;
			}

			uint16_t Add(Kind kind, uint16_t a, uint16_t b = 0, uint16_t c = 0) { return Add(Step{kind, 0, 0, a, b, c, {}}); }

			uint16_t Between(float low, float high) { return Add(Step{Kind::kNumber, 0, 0, 0, 0, 0, {low, high}}); }

			uint16_t Load(const Source& source, int part)
			{
				const int from = source.Part(part);
				uint16_t value = 0;
				if (source.file == File::kInput)
				{
					value = Add(Step{Kind::kInput, uint8_t(from), source.index, 0, 0, 0, {}});
				}
				else if (source.file == File::kConst && !source.isRelative)
				{
					const float number = m_program.floats[source.index][size_t(from)];
					value = m_program.hasFloat[source.index]
								? Between(number, number)
								: Add(Step{Kind::kConstant, uint8_t(from), source.index, 0, 0, 0, {}});
				}
				else if (source.file == File::kTemp)
				{
					value = Find(File::kTemp, source.index, from);
				}
				if (source.modifier == Modifier::kAbs || source.modifier == Modifier::kNegateAbs)
				{
					value = Add(Kind::kSize, value);
				}
				if (source.modifier == Modifier::kNegate || source.modifier == Modifier::kNegateAbs)
				{
					value = Add(Kind::kNegate, value);
				}
				return value;
			}

			uint16_t Dot(const Instruction& instruction, int parts)
			{
				uint16_t sum = 0;
				for (int part = 0; part < parts; ++part)
				{
					const uint16_t product =
						Add(Kind::kMultiply, Load(instruction.sources[0], part), Load(instruction.sources[1], part));
					sum = part ? Add(Kind::kAdd, sum, product) : product;
				}
				return sum;
			}

			uint16_t Work(const Instruction& instruction, int part)
			{
				constexpr float kMost = std::numeric_limits<float>::infinity();
				const auto source = [&](size_t number) { return Load(instruction.sources[number], part); };
				switch (instruction.op)
				{
				case Op::kMov:
					return source(0);
				case Op::kAdd:
					return Add(Kind::kAdd, source(0), source(1));
				case Op::kSub:
					return Add(Kind::kAdd, source(0), Add(Kind::kNegate, source(1)));
				case Op::kMul:
					return Add(Kind::kMultiply, source(0), source(1));
				case Op::kMad:
					return Add(Kind::kAdd, Add(Kind::kMultiply, source(0), source(1)), source(2));
				case Op::kMin:
					return Add(Kind::kLeast, source(0), source(1));
				case Op::kMax:
					return Add(Kind::kMost, source(0), source(1));
				case Op::kAbs:
					return Add(Kind::kSize, source(0));
				case Op::kCmp:
					return Add(Kind::kEither, source(1), source(2));
				case Op::kLrp:
					return Add(Kind::kMix, source(1), source(2), source(0));
				case Op::kDp3:
					return Dot(instruction, 3);
				case Op::kDp4:
					return Dot(instruction, 4);
				case Op::kFrc:
				case Op::kSlt:
				case Op::kSge:
					return Between(0, 1);
				case Op::kRsq:
				case Op::kExp:
				case Op::kPow:
					return Between(0, kMost);
				case Op::kTexLd:
				case Op::kTexLdl:
				case Op::kTexLdd:
				{
					const Source& texture = instruction.sources[1];
					return Add(Step{Kind::kTexture, uint8_t(texture.Part(part)), texture.index, 0, 0, 0, {}});
				}
				default:
					return 0;
				}
			}

			// What a loop writes may be from the time before when the loop reads it.
			void ForgetWhatChanges(size_t loop)
			{
				int depth = 0; // (there can be loops within it)
				for (size_t i = loop; i < m_program.instructions.size(); ++i)
				{
					const Instruction& instruction = m_program.instructions[i];
					depth += instruction.op == Op::kRep;
					depth -= instruction.op == Op::kEndRep;
					if (!depth)
					{
						return;
					}
					for (int part = 0; part < 4 && instruction.hasTarget; ++part)
					{
						m_values.erase({instruction.target.file, instruction.target.index, part});
					}
				}
			}

			void Take(const Instruction& instruction)
			{
				switch (instruction.op)
				{
				case Op::kRep:
				case Op::kIf:
				case Op::kIfc:
					++m_branches;
					return;
				case Op::kEndIf:
				case Op::kEndRep:
					--m_branches;
					return;
				case Op::kTexKill:
					LeaveOut(instruction.target);
					return;
				default:
					break;
				}
				if (!instruction.hasTarget)
				{
					return;
				}
				const Target& target = instruction.target;
				m_canTell &= target.file != File::kDepthOut;
				std::array<uint16_t, 4> results{};
				for (int part = 0; part < 4 && !m_branches; ++part)
				{
					if (target.mask >> part & 1)
					{
						const uint16_t result = Work(instruction, part);
						results[size_t(part)] = target.isSaturated ? Add(Kind::kSaturate, result) : result;
					}
				}
				for (int part = 0; part < 4; ++part)
				{
					if (target.mask >> part & 1)
					{
						m_values[{target.file, target.index, part}] = results[size_t(part)];
					}
				}
			}

			void LeaveOut(const Target& target)
			{
				for (int part = 0; part < 4; ++part)
				{
					if (target.mask >> part & 1)
					{
						const uint16_t value = target.file == File::kTemp ? Find(File::kTemp, target.index, part) : uint16_t(0);
						if (std::find(m_leftOut.begin(), m_leftOut.end(), value) == m_leftOut.end())
						{
							m_leftOut.push_back(value);
						}
					}
				}
			}

			const Program& m_program;
			std::vector<Step> m_steps;
			std::map<Part, uint16_t> m_values;
			std::vector<uint16_t> m_leftOut;
			int m_branches = 0;
			bool m_canTell = true;
		};

		// ---- from a formula to a range

		Range Whole(float a, float b)
		{
			return std::isnan(a) || std::isnan(b) ? Range{} : Range{std::min(a, b), std::max(a, b)};
		}

		Range Both(const Range& a, const Range& b)
		{
			return {std::min(a.low, b.low), std::max(a.high, b.high)};
		}

		Range Sum(const Range& a, const Range& b)
		{
			return Whole(a.low + b.low, a.high + b.high);
		}

		Range Product(const Range& a, const Range& b)
		{
			return Both(Whole(a.low * b.low, a.high * b.high), Whole(a.low * b.high, a.high * b.low));
		}

		Range Saturated(const Range& value)
		{
			return {std::clamp(value.low, 0.f, 1.f), std::clamp(value.high, 0.f, 1.f)};
		}

		Range Size(const Range& value)
		{
			const float most = std::max(std::fabs(value.low), std::fabs(value.high));
			return value.low >= 0 ? value : value.high <= 0 ? Range{-value.high, -value.low} : Range{0, most};
		}
	} // namespace

	Range Formula::Of(const Surroundings& surroundings) const
	{
		constexpr size_t kMostSteps = 32; // (what the game's shaders do with the alpha takes less than ten)
		if (steps.empty() || steps.size() > kMostSteps)
		{
			return {};
		}
		std::array<Range, kMostSteps> values;
		for (size_t i = 0; i < steps.size(); ++i)
		{
			const Step& step = steps[i];
			const Range &a = values[step.a], &b = values[step.b], &c = values[step.c];
			switch (step.kind)
			{
			case Kind::kAnything:
				values[i] = {};
				break;
			case Kind::kNumber:
				values[i] = step.range;
				break;
			case Kind::kConstant:
			{
				const float number = surroundings.ConstantOf(step.index, step.part);
				values[i] = Whole(number, number);
				break;
			}
			case Kind::kInput:
				values[i] = surroundings.InputOf(step.index, step.part);
				break;
			case Kind::kTexture:
				values[i] = surroundings.TextureOf(step.index, step.part);
				break;
			case Kind::kAdd:
				values[i] = Sum(a, b);
				break;
			case Kind::kMultiply:
				values[i] = Product(a, b);
				break;
			case Kind::kLeast:
				values[i] = {std::min(a.low, b.low), std::min(a.high, b.high)};
				break;
			case Kind::kMost:
				values[i] = {std::max(a.low, b.low), std::max(a.high, b.high)};
				break;
			case Kind::kNegate:
				values[i] = {-a.high, -a.low};
				break;
			case Kind::kSize:
				values[i] = Size(a);
				break;
			case Kind::kSaturate:
				values[i] = Saturated(a);
				break;
			case Kind::kEither:
				values[i] = Both(a, b);
				break;
			case Kind::kMix:
				values[i] = c.low >= 0 && c.high <= 1 ? Both(a, b) : Range{};
				break;
			}
		}
		return values[steps.size() - 1];
	}

	std::vector<Formula> LeavingOut(const shader::Program& program, bool& canTell)
	{
		const Reader reader(program);
		canTell = reader.CanTell();
		std::vector<Formula> formulas;
		for (const uint16_t wanted : reader.LeftOut())
		{
			formulas.push_back(reader.FormulaOf(wanted));
		}
		return formulas;
	}

	Formula Giving(const shader::Program& program, int output, int part)
	{
		const Reader reader(program);
		return reader.CanTell() ? reader.FormulaOf(reader.Output(output, part)) : Formula{};
	}
} // namespace justmtl
