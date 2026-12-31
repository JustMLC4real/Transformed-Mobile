// How it goes: every part of every register is known by the value that it has at that moment, so the module has no
// variables but what comes in and goes out. Where two ways come together, such as after an "else", what differs between
// them becomes one value again by a phi.
#include "translate.h"
#include "module.h"
#include <algorithm>
#include <cfloat>
#include <deque>
#include <spirv/unified1/GLSL.std.450.h>

namespace shader
{
	namespace
	{
		constexpr float kLargest = FLT_MAX, kLargestHalf = 65504;
		constexpr int kTemps = 32, kOutputs = 16;
		constexpr int kDepth = kTemps + kOutputs, kIsKilled = kDepth + 1, kAddress = kIsKilled + 1,
					  kRegisters = kAddress + 1;
		constexpr int kAll = 15; // the mask of all four parts

		// One part of a register: which part of which value it is.
		struct Part
		{
			Id value;
			uint8_t size; // of that value
			uint8_t at;
			bool isHalf;

			bool operator==(const Part& other) const { return value == other.value && at == other.at; }
		};

		typedef std::array<Part, 4> Register;
		typedef std::array<Register, kRegisters> State;

		struct Block
		{
			Id label;
			Code code;
			Code end; // the jump that it ends with
			std::map<std::pair<Id, int>, Id> extracted;
		};

		// A way that leads to a place, with what the registers hold there.
		struct Way
		{
			Block* block;
			State state;
		};

		struct Condition
		{
			Way before; // the "if"
			Way then;
			Id label; // of the "else", or of what comes after
			Id after;
			bool hasElse;
		};

		struct Phi
		{
			int index; // of the register
			int mask;
			size_t at; // where its value from the loop's end goes, in the code of the loop's head
		};

		struct Loop
		{
			Block* head;
			State state; // in the head
			std::vector<Phi> phis;
			Id counter;
			size_t counterAt;
			Id next, after;
		};

		int CountParts(int mask)
		{
			return __builtin_popcount(mask);
		}

		class Translator
		{
		public:
			Translator(const Program& program, const Variant& variant, const Settings& settings, std::string& error)
				: m_program(program), m_variant(variant), m_settings(settings), m_error(error)
			{
			}

			Shader Run()
			{
				Start(m_module.NewId());
				m_first = m_block;
				for (Register& parts : m_state)
				{
					parts.fill({m_module.Constant(0.f), 1, 0, false});
				}
				DeclareConstants();
				DeclareInputs();
				DeclareSamplers();
				for (size_t i = 0; i < m_program.instructions.size(); ++i)
				{
					if (!Translate(i))
					{
						return {};
					}
				}
				if (!m_conditions.empty() || !m_loops.empty())
				{
					Fail("a way without an end");
					return {};
				}
				GiveOutputs();
				Append(m_block->end, spv::OpReturn, {});
				return {Finish(), m_constants};
			}

		private:
			bool Fail(const std::string& why)
			{
				m_error = why;
				return false;
			}

			bool IsPixel() const { return m_program.stage == Stage::kPixel; }

			// ---- writing code

			void Start(Id label)
			{
				m_blocks.push_back({label, {}, {}, {}});
				m_block = &m_blocks.back();
			}

			Id Emit(spv::Op op, Id type, std::initializer_list<uint32_t> operands, bool isHalf = false)
			{
				return Emit(op, type, std::vector<uint32_t>(operands), isHalf);
			}

			Id Emit(spv::Op op, Id type, const std::vector<uint32_t>& operands, bool isHalf = false)
			{
				const Id id = m_module.NewId();
				std::vector<uint32_t> words = {type, id};
				words.insert(words.end(), operands.begin(), operands.end());
				Append(m_block->code, op, words);
				if (isHalf)
				{
					m_module.Decorate(id, spv::DecorationRelaxedPrecision);
				}
				return id;
			}

			// A function of GLSL's.
			Id Call(GLSLstd450 function, int size, std::initializer_list<uint32_t> operands, bool isHalf = false)
			{
				std::vector<uint32_t> words = {m_module.Library(), uint32_t(function)};
				words.insert(words.end(), operands.begin(), operands.end());
				return Emit(spv::OpExtInst, m_module.Float(size), words, isHalf);
			}

			void Jump(Block* from, Id to) { Append(from->end, spv::OpBranch, {to}); }

			// ---- values

			Id Extract(const Part& part)
			{
				if (part.size == 1)
				{
					return part.value;
				}
				if (const Id constant = m_module.PartOf(part.value, part.at))
				{
					return constant;
				}
				Id& id = m_block->extracted[{part.value, part.at}];
				if (!id)
				{
					id = Emit(spv::OpCompositeExtract, m_module.Float(1), {part.value, part.at}, part.isHalf);
				}
				return id;
			}

			// One value of so many parts.
			Id Gather(const Part* parts, int count)
			{
				if (count == 1)
				{
					return Extract(parts[0]);
				}
				const auto all = [&](auto holds)
				{
					return std::all_of(parts, parts + count, holds);
				};
				const bool isHalf = all([](const Part& part) { return part.isHalf; });
				const Part& first = parts[0];
				const Part* const other =
					std::find_if(parts, parts + count, [&](const Part& part) { return part.value != first.value; });
				if (first.size == count && other == parts + count)
				{
					bool isInOrder = true;
					for (int i = 0; i < count; ++i)
					{
						isInOrder &= parts[i].at == i;
					}
					if (isInOrder)
					{
						return first.value;
					}
				}
				const Part& second = other == parts + count ? first : *other;
				if (first.size > 1 && second.size > 1 &&
					all([&](const Part& part) { return part.value == first.value || part.value == second.value; }))
				{
					std::vector<uint32_t> operands = {first.value, second.value};
					for (int i = 0; i < count; ++i)
					{
						operands.push_back(parts[i].at + (parts[i].value == first.value ? 0 : first.size));
					}
					return Emit(spv::OpVectorShuffle, m_module.Float(count), operands, isHalf);
				}
				std::vector<uint32_t> numbers;
				for (int i = 0; i < count; ++i)
				{
					numbers.push_back(Extract(parts[i]));
				}
				if (all([&](const Part& part) { return m_module.IsConstant(part.value); }))
				{
					return m_module.Composite(numbers);
				}
				return Emit(spv::OpCompositeConstruct, m_module.Float(count), numbers, isHalf);
			}

			// The parts of a register that a mask names.
			Id Gather(const Register& parts, int mask)
			{
				Part chosen[4];
				int count = 0;
				for (int part = 0; part < 4; ++part)
				{
					if (mask >> part & 1)
					{
						chosen[count++] = parts[part];
					}
				}
				return Gather(chosen, count);
			}

			const Register* Find(const Source& source)
			{
				switch (source.file)
				{
				case File::kTemp:
					return source.index < kTemps ? &m_state[source.index] : nullptr;
				case File::kInput:
					return source.index < m_inputs.size() ? &m_inputs[source.index] : nullptr;
				case File::kConst:
					return &m_floats[source.index];
				case File::kMisc:
					return source.index == 0 ? &ScreenPlace() : &Side();
				default:
					return nullptr;
				}
			}

			Id Modify(Id value, int size, Modifier modifier, bool isHalf)
			{
				if (modifier == Modifier::kAbs || modifier == Modifier::kNegateAbs)
				{
					value = Call(GLSLstd450FAbs, size, {value}, isHalf);
				}
				if (modifier == Modifier::kNegate || modifier == Modifier::kNegateAbs)
				{
					value = Emit(spv::OpFNegate, m_module.Float(size), {value}, isHalf);
				}
				return value;
			}

			// A constant by way of the address register.
			Id LoadFurther(const Source& source)
			{
				const Id by =
					Emit(spv::OpConvertFToS, m_module.Int(), {Extract(m_state[kAddress][source.addressPart])});
				const Id number = Emit(spv::OpIAdd, m_module.Int(), {by, m_module.Constant(int32_t(source.index))});
				const Id inside = Emit(spv::OpExtInst, m_module.Int(),
					{m_module.Library(), uint32_t(GLSLstd450SClamp), number, m_module.Constant(0),
						m_module.Constant(kFloatConstants - 1)});
				return LoadConstant(inside);
			}

			Id LoadConstant(Id number)
			{
				const Id place = Emit(spv::OpAccessChain, m_module.Pointer(spv::StorageClassUniform, m_module.Float(4)),
					{m_constantsBlock, m_module.Constant(0), number});
				return Emit(spv::OpLoad, m_module.Float(4), {place});
			}

			// The parts of a source that go with those in the mask.
			Id Load(const Source& source, int mask, bool isHalf)
			{
				Register further;
				if (source.isRelative)
				{
					SetParts(further, LoadFurther(source));
				}
				const Register* const parts = source.isRelative ? &further : Find(source);
				if (!parts)
				{
					Fail("register " + std::to_string(int(source.file)) + "." + std::to_string(source.index));
					return m_module.Constant(0.f, CountParts(mask));
				}
				Part chosen[4];
				int count = 0;
				for (int part = 0; part < 4; ++part)
				{
					if (mask >> part & 1)
					{
						chosen[count++] = (*parts)[source.Part(part)];
					}
				}
				return Modify(Gather(chosen, count), count, source.modifier, isHalf);
			}

			int RegisterOf(const Target& target)
			{
				switch (target.file)
				{
				case File::kTemp:
					return target.index < kTemps ? target.index : -1;
				case File::kOutput:
				case File::kPixelOut:
					return target.index < kOutputs ? kTemps + target.index : -1;
				case File::kDepthOut:
					return kDepth;
				case File::kAddress:
					return kAddress;
				default:
					return -1;
				}
			}

			// value: as many parts as the mask names, or one for all of them.
			bool Store(const Target& target, Id value, int size)
			{
				const int index = RegisterOf(target);
				if (index < 0)
				{
					return Fail(
						"writing to register " + std::to_string(int(target.file)) + "." + std::to_string(target.index));
				}
				if (target.isSaturated)
				{
					value = Call(GLSLstd450NClamp, size,
						{value, m_module.Constant(0.f, size), m_module.Constant(1.f, size)}, target.isHalf);
				}
				uint8_t at = 0;
				for (int part = 0; part < 4; ++part)
				{
					if (target.mask >> part & 1)
					{
						m_state[index][part] = {value, uint8_t(size), uint8_t(size == 1 ? 0 : at++), target.isHalf};
					}
				}
				return m_error.empty();
			}

			// ---- what comes in

			void DeclareConstants()
			{
				for (int i = 0; i < kFloatConstants; ++i)
				{
					for (int part = 0; m_program.hasFloat[i] && part < 4; ++part)
					{
						m_floats[i][part] = {m_module.Constant(m_program.floats[i][part]), 1, 0, false};
					}
				}
				m_constants = ConstantsOf(m_program);
				if (m_constants.empty())
				{
					return;
				}
				const Id block = m_module.ArrayBlock(int(m_constants.size()));
				m_constantsBlock = m_module.Variable(spv::StorageClassUniform, block);
				m_module.Decorate(m_constantsBlock, spv::DecorationDescriptorSet, {0});
				m_module.Decorate(m_constantsBlock, spv::DecorationBinding, {IsPixel() ? 1u : 0u});
				for (size_t i = 0; i < m_constants.size(); ++i)
				{
					if (m_program.usedFloats[m_constants[i]])
					{
						SetParts(m_floats[m_constants[i]], LoadConstant(m_module.Constant(int32_t(i))));
					}
				}
			}

			static void SetParts(Register& parts, Id value)
			{
				for (uint8_t part = 0; part < 4; ++part)
				{
					parts[part] = {value, 4, part, false};
				}
			}

			Id ReadInput(Id type, spv::BuiltIn builtIn)
			{
				const Id variable = m_module.Variable(spv::StorageClassInput, type);
				m_module.Decorate(variable, spv::DecorationBuiltIn, {uint32_t(builtIn)});
				m_interface.push_back(variable);
				return AtFirst(spv::OpLoad, type, {variable});
			}

			// In the first block, so that it can be used everywhere.
			Id AtFirst(spv::Op op, Id type, std::initializer_list<uint32_t> operands)
			{
				Block* const block = std::exchange(m_block, m_first);
				const Id id = Emit(op, type, operands);
				m_block = block;
				return id;
			}

			void DeclareInputs()
			{
				uint32_t number = 0;
				for (const Declaration& declaration : m_program.declarations)
				{
					if (declaration.file != File::kInput)
					{
						continue;
					}
					if (declaration.index >= m_inputs.size())
					{
						m_inputs.resize(declaration.index + 1, NoRegister());
					}
					const int place = IsPixel() ? PlaceOf(declaration.semantic) : int(number++);
					if (place < 0)
					{
						Fail("no place for usage " + std::to_string(int(declaration.semantic.usage)));
						continue;
					}
					if (IsPixel() && m_variant.absent >> place & 1)
					{
						continue;
					}
					const Id variable = m_module.Variable(spv::StorageClassInput, m_module.Float(4));
					m_module.Decorate(variable, spv::DecorationLocation, {uint32_t(place)});
					m_interface.push_back(variable);
					SetParts(m_inputs[declaration.index], Emit(spv::OpLoad, m_module.Float(4), {variable}));
				}
			}

			Register NoRegister()
			{
				Register parts;
				parts.fill({m_module.Constant(0.f), 1, 0, false});
				return parts;
			}

			// Direct3D 9 counts pixels by their corner, Vulkan by their middle.
			const Register& ScreenPlace()
			{
				if (!m_screenPlace[0].value)
				{
					const Id place = ReadInput(m_module.Float(4), spv::BuiltInFragCoord);
					const Id half = m_module.Constant(-.5f), none = m_module.Constant(0.f);
					SetParts(m_screenPlace,
						AtFirst(spv::OpFAdd, m_module.Float(4), {place, m_module.Composite({half, half, none, none})}));
				}
				return m_screenPlace;
			}

			// Which side of a triangle is seen: 1 or -1.
			const Register& Side()
			{
				if (!m_side[0].value)
				{
					const Id isFront = ReadInput(m_module.Bool(), spv::BuiltInFrontFacing);
					m_side.fill({AtFirst(spv::OpSelect, m_module.Float(1),
									 {isFront, m_module.Constant(1.f), m_module.Constant(-1.f)}),
						1, 0, false});
				}
				return m_side;
			}

			void DeclareSamplers()
			{
				uint32_t binding = 0;
				for (int i = 0; i < kSamplers; ++i)
				{
					const TextureKind kind = m_program.samplers[i];
					if (kind == TextureKind::kNone)
					{
						continue;
					}
					if (!IsPixel())
					{
						Fail("a texture in a vertex shader");
						return;
					}
					const spv::Dim dimension = kind == TextureKind::k2D     ? spv::Dim2D
											   : kind == TextureKind::kCube ? spv::DimCube
																			: spv::Dim3D;
					m_samplerTypes[i] = m_module.SampledImage(dimension, IsCompared(i));
					m_samplers[i] = m_module.Variable(spv::StorageClassUniformConstant, m_samplerTypes[i]);
					m_module.Decorate(m_samplers[i], spv::DecorationDescriptorSet, {1});
					m_module.Decorate(m_samplers[i], spv::DecorationBinding, {binding++});
				}
			}

			bool IsCompared(int sampler) const { return m_variant.compared >> sampler & 1; }

			// ---- the instructions

			bool Translate(size_t number)
			{
				const Instruction& instruction = m_program.instructions[number];
				switch (instruction.op)
				{
				case Op::kNop:
					return true;
				case Op::kIfc:
					return If(instruction);
				case Op::kElse:
					return Else();
				case Op::kEndIf:
					return EndIf();
				case Op::kRep:
					return Repeat(number);
				case Op::kEndRep:
					return EndRepeat();
				case Op::kTexKill:
					return Kill(instruction);
				case Op::kTexLd:
				case Op::kTexLdl:
				case Op::kTexLdd:
					return Sample(instruction);
				case Op::kSinCos:
					return SineAndCosine(instruction);
				case Op::kRcp:
				case Op::kRsq:
				case Op::kExp:
				case Op::kLog:
				case Op::kPow:
				case Op::kDp3:
				case Op::kDp4:
				case Op::kDp2Add:
					return Single(instruction);
				case Op::kBreak:
				case Op::kBreakC:
					return Fail("a way out of a loop");
				default:
					return PartByPart(instruction);
				}
			}

			// Those that give the same number to all parts.
			bool Single(const Instruction& instruction)
			{
				const bool isHalf =
					instruction.target.isHalf && instruction.op != Op::kExp && instruction.op != Op::kLog;
				const Id number = m_module.Float(1);
				const Id largest = m_module.Constant(isHalf ? kLargestHalf : kLargest);
				const auto load = [&](int source, int mask)
				{
					return Load(instruction.sources[source], mask, isHalf);
				};
				const auto dot = [&](int mask)
				{
					return Emit(spv::OpDot, number, {load(0, mask), load(1, mask)}, isHalf);
				};
				Id value = 0;
				switch (instruction.op)
				{
				case Op::kRcp:
					value = Emit(spv::OpFDiv, number, {m_module.Constant(1.f), load(0, 1)}, isHalf);
					value = Call(GLSLstd450NMin, 1, {value, largest}, isHalf);
					break;
				case Op::kRsq:
					value = Call(GLSLstd450FAbs, 1, {load(0, 1)}, isHalf);
					value = Call(GLSLstd450InverseSqrt, 1, {value}, isHalf);
					value = Call(GLSLstd450NMin, 1, {value, largest}, isHalf);
					break;
				case Op::kExp:
					value = Call(GLSLstd450NMin, 1, {Call(GLSLstd450Exp2, 1, {load(0, 1)}), largest});
					break;
				case Op::kLog:
					value = Call(GLSLstd450Log2, 1, {Call(GLSLstd450FAbs, 1, {load(0, 1)})});
					value = Call(GLSLstd450NMax, 1, {value, m_module.Constant(-kLargest)});
					break;
				case Op::kPow:
					value = Power(load(0, 1), load(1, 1), isHalf);
					break;
				case Op::kDp3:
					value = dot(7);
					break;
				case Op::kDp4:
					value = dot(15);
					break;
				default: // kDp2Add
					value = Emit(spv::OpFAdd, number, {dot(3), load(2, 1)}, isHalf);
					break;
				}
				return Store(instruction.target, value, 1);
			}

			// Anything to the power of 0 is 1, also 0.
			Id Power(Id base, Id exponent, bool isHalf)
			{
				const Id number = m_module.Float(1), one = m_module.Constant(1.f);
				const Id value = Call(GLSLstd450Pow, 1, {Call(GLSLstd450FAbs, 1, {base}, isHalf), exponent}, isHalf);
				if (m_module.IsConstant(exponent) && exponent != m_module.Constant(0.f))
				{
					return value;
				}
				const Id isSome = Emit(spv::OpFUnordNotEqual, m_module.Bool(), {exponent, m_module.Constant(0.f)});
				return Emit(spv::OpSelect, number, {isSome, value, one}, isHalf);
			}

			// x: the cosine, y: the sine.
			bool SineAndCosine(const Instruction& instruction)
			{
				Target target = instruction.target;
				const Id angle = Load(instruction.sources[0], 1, false);
				for (int part = 0; part < 2; ++part)
				{
					target.mask = instruction.target.mask & 1 << part;
					if (target.mask && !Store(target, Call(part ? GLSLstd450Sin : GLSLstd450Cos, 1, {angle}), 1))
					{
						return false;
					}
				}
				return true;
			}

			// Those that do the same for each part.
			bool PartByPart(const Instruction& instruction)
			{
				const Target& target = instruction.target;
				const bool isHalf = target.isHalf;
				const int size = CountParts(target.mask);
				const Id type = m_module.Float(size);
				const auto load = [&](int source)
				{
					return Load(instruction.sources[source], target.mask, isHalf);
				};
				const auto emit = [&](spv::Op op, std::initializer_list<uint32_t> operands)
				{
					return Emit(op, type, operands, isHalf);
				};
				const auto choose = [&](spv::Op compare, Id a, Id b, Id yes, Id no)
				{
					return emit(spv::OpSelect, {Emit(compare, m_module.Bools(size), {a, b}), yes, no});
				};
				const Id none = m_module.Constant(0.f, size), one = m_module.Constant(1.f, size);
				Id value = 0;
				switch (instruction.op)
				{
				case Op::kMov:
					value = load(0);
					break;
				case Op::kMovA:
					value = Call(GLSLstd450RoundEven, size, {load(0)});
					break;
				case Op::kAdd:
					value = emit(spv::OpFAdd, {load(0), load(1)});
					break;
				case Op::kSub:
					value = emit(spv::OpFSub, {load(0), load(1)});
					break;
				case Op::kMul:
					value = emit(spv::OpFMul, {load(0), load(1)});
					break;
				case Op::kMad:
					value = emit(spv::OpFAdd, {emit(spv::OpFMul, {load(0), load(1)}), load(2)});
					break;
				case Op::kLrp:
				{
					const Id last = load(2);
					value = emit(spv::OpFAdd, {emit(spv::OpFMul, {load(0), emit(spv::OpFSub, {load(1), last})}), last});
					break;
				}
				case Op::kMin:
					value = Call(GLSLstd450NMin, size, {load(0), load(1)}, isHalf);
					break;
				case Op::kMax:
					value = Call(GLSLstd450NMax, size, {load(0), load(1)}, isHalf);
					break;
				case Op::kFrc:
					value = Call(GLSLstd450Fract, size, {load(0)}, isHalf);
					break;
				case Op::kAbs:
					value = Call(GLSLstd450FAbs, size, {load(0)}, isHalf);
					break;
				case Op::kSlt:
					value = choose(spv::OpFOrdLessThan, load(0), load(1), one, none);
					break;
				case Op::kSge:
					value = choose(spv::OpFOrdGreaterThanEqual, load(0), load(1), one, none);
					break;
				case Op::kCmp:
					value = choose(spv::OpFOrdGreaterThanEqual, load(0), none, load(1), load(2));
					break;
				case Op::kDsx:
				case Op::kDsy:
					m_module.Need(spv::CapabilityDerivativeControl);
					value = emit(instruction.op == Op::kDsx ? spv::OpDPdxFine : spv::OpDPdyFine, {load(0)});
					break;
				case Op::kNrm:
					value = Normalise(instruction, size);
					break;
				case Op::kCrs:
					value = Cross(instruction);
					break;
				default:
					return Fail("instruction " + std::to_string(int(instruction.op)));
				}
				return Store(target, value, size);
			}

			// The length is that of x, y and z, whatever is written.
			Id Normalise(const Instruction& instruction, int size)
			{
				const bool isHalf = instruction.target.isHalf;
				const Id place = Load(instruction.sources[0], 7, isHalf);
				const Id most = m_module.Constant(isHalf ? kLargestHalf : kLargest);
				Id scale = Emit(spv::OpDot, m_module.Float(1), {place, place}, isHalf);
				scale = Call(GLSLstd450InverseSqrt, 1, {scale}, isHalf);
				scale = Call(GLSLstd450NMin, 1, {scale, most}, isHalf);
				const int mask = instruction.target.mask;
				const Id value = mask == 7 ? place : Load(instruction.sources[0], mask, isHalf);
				return size == 1 ? Emit(spv::OpFMul, m_module.Float(1), {value, scale}, isHalf)
								 : Emit(spv::OpVectorTimesScalar, m_module.Float(size), {value, scale}, isHalf);
			}

			Id Cross(const Instruction& instruction)
			{
				const bool isHalf = instruction.target.isHalf;
				const Id value = Call(GLSLstd450Cross, 3,
					{Load(instruction.sources[0], 7, isHalf), Load(instruction.sources[1], 7, isHalf)}, isHalf);
				Register parts;
				for (uint8_t part = 0; part < 4; ++part)
				{
					parts[part] = {value, 3, uint8_t(std::min<int>(part, 2)), isHalf};
				}
				return Gather(parts, instruction.target.mask);
			}

			// ---- textures

			bool Sample(const Instruction& instruction)
			{
				const Source& texture = instruction.sources[1];
				if (texture.file != File::kSampler || texture.index >= kSamplers || !m_samplers[texture.index])
				{
					return Fail("a texture that isn't declared");
				}
				const bool isHalf = instruction.target.isHalf;
				const Id sampler = Emit(spv::OpLoad, m_samplerTypes[texture.index], {m_samplers[texture.index]});
				const Id result = m_variant.fours >> texture.index & 1 ? SampleFour(instruction, sampler)
																	   : SampleOne(instruction, sampler);
				Register parts, chosen;
				for (uint8_t part = 0; part < 4; ++part)
				{
					const bool isNumber = IsCompared(texture.index); // (then all four are the same)
					parts[part] = {result, uint8_t(isNumber ? 1 : 4), uint8_t(isNumber ? 0 : part), isHalf};
				}
				for (int part = 0; part < 4; ++part)
				{
					chosen[part] = parts[texture.Part(part)];
				}
				Target target = instruction.target;
				if (!target.isSaturated)
				{
					// (as it is, so that what isn't changed isn't made anew)
					const int index = RegisterOf(target);
					for (int part = 0; index >= 0 && part < 4; ++part)
					{
						if (target.mask >> part & 1)
						{
							m_state[index][part] = chosen[part];
						}
					}
					return index >= 0 ? m_error.empty() : Fail("a texture to no register");
				}
				return Store(target, Gather(chosen, target.mask), CountParts(target.mask));
			}

			int PlaceMask(int sampler) const { return m_program.samplers[sampler] == TextureKind::k2D ? 3 : 7; }

			Id SampleOne(const Instruction& instruction, Id sampler)
			{
				const Source& place = instruction.sources[0];
				const int index = instruction.sources[1].index;
				const int mask = PlaceMask(index);
				const bool isHalf = instruction.target.isHalf, isPlain = instruction.op == Op::kTexLd;
				const bool isProjected = isPlain && TexLd(instruction.control) == TexLd::kProjected;

				Id at = Load(place, mask, false);
				Id reference = IsCompared(index) ? Load(place, mask == 3 ? 4 : 8, false) : 0;
				if (isProjected)
				{
					const Id by = Emit(spv::OpFDiv, m_module.Float(1), {m_module.Constant(1.f), Load(place, 8, false)});
					at = Emit(spv::OpVectorTimesScalar, m_module.Float(CountParts(mask)), {at, by});
					reference = reference ? Emit(spv::OpFMul, m_module.Float(1), {reference, by}) : 0;
				}

				std::vector<uint32_t> operands = {sampler, at};
				if (reference)
				{
					operands.push_back(
						Call(GLSLstd450NClamp, 1, {reference, m_module.Constant(0.f), m_module.Constant(1.f)}));
				}
				bool isExplicit = true;
				if (instruction.op == Op::kTexLdl)
				{
					operands.push_back(spv::ImageOperandsLodMask);
					operands.push_back(Load(place, 8, false));
				}
				else if (instruction.op == Op::kTexLdd)
				{
					operands.push_back(spv::ImageOperandsGradMask);
					operands.push_back(Load(instruction.sources[2], mask, false));
					operands.push_back(Load(instruction.sources[3], mask, false));
				}
				else
				{
					isExplicit = false;
					if (TexLd(instruction.control) == TexLd::kBiased)
					{
						operands.push_back(spv::ImageOperandsBiasMask);
						operands.push_back(Load(place, 8, false));
					}
				}
				if (reference)
				{
					return Emit(isExplicit ? spv::OpImageSampleDrefExplicitLod : spv::OpImageSampleDrefImplicitLod,
						m_module.Float(1), operands, isHalf);
				}
				return Emit(isExplicit ? spv::OpImageSampleExplicitLod : spv::OpImageSampleImplicitLod,
					m_module.Float(4), operands, isHalf);
			}

			// The four texels around a place, as Direct3D 9's drivers have them with "GET4": half a texel further, and
			// in an order of their own.
			Id SampleFour(const Instruction& instruction, Id sampler)
			{
				const int index = instruction.sources[1].index;
				const int mask = PlaceMask(index);
				Id at = Load(instruction.sources[0], mask, false);
				if (mask == 3)
				{
					m_module.Need(spv::CapabilityImageQuery);
					const Id image = Emit(spv::OpImage, m_module.ImageOf(m_samplerTypes[index]), {sampler});
					const Id size = Emit(spv::OpConvertSToF, m_module.Float(2),
						{Emit(spv::OpImageQuerySizeLod, m_module.Ints(2), {image, m_module.Constant(0)})});
					at = Emit(spv::OpFAdd, m_module.Float(2),
						{at, Emit(spv::OpFDiv, m_module.Float(2), {m_module.Constant(.5f, 2), size})});
				}
				const Id four = Emit(spv::OpImageGather, m_module.Float(4), {sampler, at, m_module.Constant(0)},
					instruction.target.isHalf);
				return Emit(
					spv::OpVectorShuffle, m_module.Float(4), {four, four, 2, 0, 1, 3}, instruction.target.isHalf);
			}

			// ---- pixels that are left out

			// A pixel is left out when any part is below 0.
			bool Kill(const Instruction& instruction)
			{
				const Target& target = instruction.target;
				const Source source = {target.file, target.index, Modifier::kNone, 0xE4};
				const int size = CountParts(target.mask);
				const Id value = Load(source, target.mask, false);
				Id isOut = Emit(spv::OpFOrdLessThan, m_module.Bools(size), {value, m_module.Constant(0.f, size)});
				if (size > 1)
				{
					isOut = Emit(spv::OpAny, m_module.Bool(), {isOut});
				}
				if (!m_settings.canDemote && NeedsNeighbours())
				{
					// Its neighbours still need its values, to see how fast these change: it goes at the end.
					const Id was = Extract(m_state[kIsKilled][0]);
					m_state[kIsKilled][0] = {
						Emit(spv::OpSelect, m_module.Float(1), {isOut, m_module.Constant(1.f), was}), 1, 0, false};
					return m_error.empty();
				}
				LeaveOut(isOut, NeedsNeighbours());
				return m_error.empty();
			}

			// Whether anything in the shader looks at how a value changes from pixel to pixel.
			bool NeedsNeighbours() const
			{
				return std::any_of(m_program.instructions.begin(), m_program.instructions.end(),
					[](const Instruction& i) { return i.op == Op::kTexLd || i.op == Op::kDsx || i.op == Op::kDsy; });
			}

			void LeaveOut(Id condition, bool isHelping)
			{
				m_leavesOut = true;
				const Id out = m_module.NewId(), on = m_module.NewId();
				Append(m_block->end, spv::OpSelectionMerge, {on, uint32_t(spv::SelectionControlMaskNone)});
				Append(m_block->end, spv::OpBranchConditional, {condition, out, on});
				Start(out);
				if (isHelping)
				{
					if (!m_isDemoting)
					{
						m_module.Need(spv::CapabilityDemoteToHelperInvocationEXT);
						m_module.NeedExtension("SPV_EXT_demote_to_helper_invocation");
						m_isDemoting = true;
					}
					Append(m_block->code, spv::OpDemoteToHelperInvocationEXT, {});
					Jump(m_block, on);
				}
				else
				{
					Append(m_block->end, spv::OpKill, {});
				}
				Start(on);
			}

			// ---- ways through the shader

			bool If(const Instruction& instruction)
			{
				static const spv::Op kCompares[] = {spv::OpNop, spv::OpFOrdGreaterThan, spv::OpFOrdEqual,
					spv::OpFOrdGreaterThanEqual, spv::OpFOrdLessThan, spv::OpFUnordNotEqual, spv::OpFOrdLessThanEqual,
					spv::OpNop};
				const spv::Op compare = kCompares[instruction.control & 7];
				if (compare == spv::OpNop)
				{
					return Fail("a comparison");
				}
				const Id condition = Emit(compare, m_module.Bool(),
					{Load(instruction.sources[0], 1, false), Load(instruction.sources[1], 1, false)});
				const Id then = m_module.NewId();
				Condition way = {{m_block, m_state}, {}, m_module.NewId(), m_module.NewId(), false};
				Append(m_block->end, spv::OpSelectionMerge, {way.after, uint32_t(spv::SelectionControlMaskNone)});
				Append(m_block->end, spv::OpBranchConditional, {condition, then, way.label});
				m_conditions.push_back(way);
				Start(then);
				return m_error.empty();
			}

			bool Else()
			{
				if (m_conditions.empty())
				{
					return Fail("else without if");
				}
				Condition& way = m_conditions.back();
				way.then = {m_block, m_state};
				way.hasElse = true;
				Jump(m_block, way.after);
				m_state = way.before.state;
				Start(way.label);
				return true;
			}

			bool EndIf()
			{
				if (m_conditions.empty())
				{
					return Fail("endif without if");
				}
				if (!m_conditions.back().hasElse)
				{
					Else(); // (with nothing in it)
				}
				const Condition way = m_conditions.back();
				m_conditions.pop_back();
				Jump(m_block, way.after);
				const Way other = {m_block, m_state};
				Start(way.after);
				Join(way.then, other);
				return true;
			}

			// Makes one value of what differs between two ways, at the start of the block where they come together.
			void Join(const Way& a, const Way& b)
			{
				Block* const here = m_block;
				for (int index = 0; index < kRegisters; ++index)
				{
					int mask = 0;
					for (int part = 0; part < 4; ++part)
					{
						mask |= !(a.state[index][part] == b.state[index][part]) << part;
					}
					if (!mask)
					{
						continue;
					}
					m_block = a.block;
					const Id fromA = Gather(a.state[index], mask);
					m_block = b.block;
					const Id fromB = Gather(b.state[index], mask);
					m_block = here;
					const int size = CountParts(mask);
					const Id value =
						Emit(spv::OpPhi, m_module.Float(size), {fromA, a.block->label, fromB, b.block->label});
					Replace(m_state[index], mask, value);
				}
			}

			static void Replace(Register& parts, int mask, Id value)
			{
				const uint8_t size = uint8_t(CountParts(mask));
				uint8_t at = 0;
				for (int part = 0; part < 4; ++part)
				{
					if (mask >> part & 1)
					{
						parts[part] = {value, size, at++, false};
					}
				}
			}

			// The parts of each register that are written between a "rep" and its end.
			std::array<int, kRegisters> WrittenFrom(size_t number)
			{
				std::array<int, kRegisters> masks{};
				int depth = 0;
				do
				{
					const Instruction& instruction = m_program.instructions[number++];
					depth += instruction.op == Op::kRep;
					depth -= instruction.op == Op::kEndRep;
					if (instruction.op == Op::kTexKill)
					{
						masks[kIsKilled] = 1;
					}
					else if (instruction.hasTarget && RegisterOf(instruction.target) >= 0)
					{
						masks[RegisterOf(instruction.target)] |= instruction.target.mask;
					}
				} while (depth && number < m_program.instructions.size());
				return masks;
			}

			bool Repeat(size_t number)
			{
				const Source& source = m_program.instructions[number].sources[0];
				if (source.file != File::kConstInt)
				{
					return Fail("a loop by another number");
				}
				const int32_t count = m_program.ints[source.index][source.Part(0)];
				const std::array<int, kRegisters> written = WrittenFrom(number);

				Loop loop{};
				loop.next = m_module.NewId();
				loop.after = m_module.NewId();
				const Id head = m_module.NewId(), body = m_module.NewId();

				Block* const before = m_block;
				std::array<Id, kRegisters> values{};
				for (int index = 0; index < kRegisters; ++index)
				{
					values[index] = written[index] ? Gather(m_state[index], written[index]) : 0;
				}
				Jump(before, head);
				Start(head);
				loop.head = m_block;

				// (each phi's last two words: the value at the end of the loop, not known yet, and where that is)
				loop.counter =
					Emit(spv::OpPhi, m_module.Int(), {m_module.Constant(count), before->label, 0, loop.next});
				loop.counterAt = m_block->code.size() - 2;
				for (int index = 0; index < kRegisters; ++index)
				{
					if (written[index])
					{
						const Id value = Emit(spv::OpPhi, m_module.Float(CountParts(written[index])),
							{values[index], before->label, 0, loop.next});
						loop.phis.push_back({index, written[index], m_block->code.size() - 2});
						Replace(m_state[index], written[index], value);
					}
				}
				loop.state = m_state;
				const Id isOn = Emit(spv::OpSGreaterThan, m_module.Bool(), {loop.counter, m_module.Constant(0)});
				Append(m_block->end, spv::OpLoopMerge, {loop.after, loop.next, uint32_t(spv::LoopControlMaskNone)});
				Append(m_block->end, spv::OpBranchConditional, {isOn, body, loop.after});
				m_loops.push_back(loop);
				Start(body);
				return m_error.empty();
			}

			bool EndRepeat()
			{
				if (m_loops.empty())
				{
					return Fail("endrep without rep");
				}
				const Loop loop = m_loops.back();
				m_loops.pop_back();
				Jump(m_block, loop.next);
				Start(loop.next);
				loop.head->code[loop.counterAt] =
					Emit(spv::OpIAdd, m_module.Int(), {loop.counter, m_module.Constant(-1)});
				for (const Phi& phi : loop.phis)
				{
					loop.head->code[phi.at] = Gather(m_state[phi.index], phi.mask);
				}
				Jump(m_block, loop.head->label);
				m_state = loop.state; // (the only way out is in the head)
				Start(loop.after);
				return true;
			}

			// ---- what goes out

			void GiveOutputs() { IsPixel() ? GivePixel() : GiveVertex(); }

			Id Output(Id type)
			{
				const Id variable = m_module.Variable(spv::StorageClassOutput, type);
				m_interface.push_back(variable);
				return variable;
			}

			void GiveVertex()
			{
				for (const Declaration& declaration : m_program.declarations)
				{
					if (declaration.file != File::kOutput)
					{
						continue;
					}
					const bool isPosition = declaration.semantic == Semantic{Usage::kPosition, 0};
					const int place = PlaceOf(declaration.semantic);
					if (!isPosition && place < 0)
					{
						Fail("no place for usage " + std::to_string(int(declaration.semantic.usage)));
						return;
					}
					const Id variable = Output(m_module.Float(4));
					if (isPosition)
					{
						// (other shaders draw the same things again, at the very same depth)
						m_module.Decorate(variable, spv::DecorationBuiltIn, {uint32_t(spv::BuiltInPosition)});
						m_module.Decorate(variable, spv::DecorationInvariant);
					}
					else
					{
						m_module.Decorate(variable, spv::DecorationLocation, {uint32_t(place)});
					}
					Append(m_block->code, spv::OpStore, {variable, Gather(m_state[kTemps + declaration.index], kAll)});
				}
			}

			void GivePixel()
			{
				if (!m_settings.canDemote && Extract(m_state[kIsKilled][0]) != m_module.Constant(0.f))
				{
					LeaveOut(Emit(spv::OpFOrdGreaterThan, m_module.Bool(),
								 {Extract(m_state[kIsKilled][0]), m_module.Constant(0.f)}),
						false);
				}
				TestAlpha();
				int written = 0;
				for (const Instruction& instruction : m_program.instructions)
				{
					if (instruction.hasTarget && instruction.target.file == File::kPixelOut)
					{
						written |= 1 << instruction.target.index;
					}
					m_writesDepth |= instruction.hasTarget && instruction.target.file == File::kDepthOut;
				}
				for (uint32_t i = 0; i < 4; ++i)
				{
					if (!(written >> i & 1) || (m_variant.blendsTwo && i > 1))
					{
						continue;
					}
					const Id variable = Output(m_module.Float(4));
					m_module.Decorate(variable, spv::DecorationLocation, {m_variant.blendsTwo ? 0 : i});
					if (m_variant.blendsTwo)
					{
						m_module.Decorate(variable, spv::DecorationIndex, {i});
					}
					Append(m_block->code, spv::OpStore, {variable, Gather(m_state[kTemps + i], kAll)});
				}
				if (m_writesDepth)
				{
					GiveDepth(Call(GLSLstd450NClamp, 1,
						{Extract(m_state[kDepth][0]), m_module.Constant(0.f), m_module.Constant(1.f)}));
				}
				else if (m_leavesOut && m_settings.givesDepth)
				{
					m_writesDepth = true;
					GiveDepth(Extract(ScreenPlace()[2]));
				}
			}

			void GiveDepth(Id depth)
			{
				const Id variable = Output(m_module.Float(1));
				m_module.Decorate(variable, spv::DecorationBuiltIn, {uint32_t(spv::BuiltInFragDepth)});
				Append(m_block->code, spv::OpStore, {variable, depth});
			}

			// Leaves out the pixels whose alpha doesn't pass.
			void TestAlpha()
			{
				enum
				{
					kNever = 1,
					kLess,
					kEqual,
					kLessEqual,
					kGreater,
					kNotEqual,
					kGreaterEqual,
					kAlways
				};

				if (!m_variant.alphaTest || m_variant.alphaTest >= kAlways)
				{
					return;
				}
				// (each the other way round: when to leave it out)
				static const spv::Op kFails[] = {spv::OpNop, spv::OpNop, spv::OpFUnordGreaterThanEqual,
					spv::OpFUnordNotEqual, spv::OpFUnordGreaterThan, spv::OpFUnordLessThanEqual, spv::OpFOrdEqual,
					spv::OpFUnordLessThan};
				if (m_variant.alphaTest == kNever)
				{
					m_leavesOut = true;
					Append(m_block->end, spv::OpKill, {});
					Start(m_module.NewId());
					return;
				}
				const Id number = m_module.Float(1);
				const Id numbers = m_module.Variable(spv::StorageClassPushConstant, m_module.FloatsBlock(2));
				const auto read = [&](int32_t at)
				{
					const Id place = Emit(spv::OpAccessChain, m_module.Pointer(spv::StorageClassPushConstant, number),
						{numbers, m_module.Constant(at)});
					return Emit(spv::OpLoad, number, {place});
				};
				Id alpha = Emit(spv::OpFMul, number, {Extract(m_state[kTemps][3]), read(0)});
				if (m_variant.roundsAlpha)
				{
					alpha = Call(GLSLstd450RoundEven, 1, {alpha});
				}
				LeaveOut(Emit(kFails[m_variant.alphaTest], m_module.Bool(), {alpha, read(1)}), false);
			}

			Code Finish()
			{
				Code body;
				for (const Block& block : m_blocks)
				{
					Append(body, spv::OpLabel, {block.label});
					body.insert(body.end(), block.code.begin(), block.code.end());
					body.insert(body.end(), block.end.begin(), block.end.end());
				}
				return m_module.Finish(IsPixel() ? spv::ExecutionModelFragment : spv::ExecutionModelVertex, m_interface,
					m_writesDepth, body);
			}

			const Program& m_program;
			const Variant& m_variant;
			const Settings& m_settings;
			std::string& m_error;

			Module m_module;
			std::deque<Block> m_blocks; // (their places stay when there come more)
			Block* m_block = nullptr;
			Block* m_first = nullptr;
			State m_state;
			std::vector<Condition> m_conditions;
			std::vector<Loop> m_loops;

			std::array<Register, kFloatConstants> m_floats{};
			Id m_constantsBlock = 0;
			std::vector<uint8_t> m_constants;
			std::vector<Register> m_inputs;
			Register m_screenPlace{}, m_side{};
			std::array<Id, kSamplers> m_samplers{}, m_samplerTypes{};
			std::vector<Id> m_interface;
			bool m_isDemoting = false, m_leavesOut = false, m_writesDepth = false;
		};
	} // namespace

	int PlaceOf(Semantic semantic)
	{
		constexpr int kTexCoords = 10, kColours = 2;
		switch (semantic.usage)
		{
		case Usage::kTexCoord:
			return semantic.index < kTexCoords ? semantic.index : -1;
		case Usage::kColour:
			return semantic.index < kColours ? kTexCoords + semantic.index : -1;
		case Usage::kNormal:
			return semantic.index ? -1 : 12;
		case Usage::kTangent:
			return semantic.index ? -1 : 13;
		case Usage::kBinormal:
			return semantic.index ? -1 : 14;
		case Usage::kFog:
			return semantic.index ? -1 : 15;
		default:
			return -1;
		}
	}

	uint16_t PlacesOf(const Program& program)
	{
		const File file = program.stage == Stage::kVertex ? File::kOutput : File::kInput;
		uint16_t places = 0;
		for (const Declaration& declaration : program.declarations)
		{
			const int place = declaration.file == file ? PlaceOf(declaration.semantic) : -1;
			places |= place >= 0 ? 1 << place : 0;
		}
		return places;
	}

	Shader Translate(const Program& program, const Variant& variant, const Settings& settings, std::string& error)
	{
		error.clear();
		Shader shader = Translator(program, variant, settings, error).Run();
		return error.empty() ? shader : Shader{};
	}
} // namespace shader
