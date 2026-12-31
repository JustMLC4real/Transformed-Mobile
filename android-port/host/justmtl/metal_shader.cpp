#include "metal_shader.h"
#include <cstring>

namespace justmtl
{
	const char* const kFunctionName = "run";

	namespace
	{
		using namespace shader;

		constexpr int kColours = 4;
		const char* const kParts = "xyzw";

		int CountParts(int mask)
		{
			return __builtin_popcount(mask);
		}

		std::string Number(int value)
		{
			return std::to_string(value);
		}

		std::string TypeOf(int size, bool isHalf)
		{
			return std::string(isHalf ? "half" : "float") + (size == 1 ? "" : Number(size));
		}

		class Translator
		{
		public:
			Translator(const Program& program, const justmtl::Variant& variant, const justmtl::Settings& settings,
				std::string& error)
				: m_program(program), m_variant(variant), m_settings(settings), m_error(error)
			{
			}

			justmtl::Shader Run()
			{
				DeclareConstants();
				DeclareRegisters();
				for (const Instruction& instruction : m_program.instructions)
				{
					if (!Translate(instruction))
					{
						return {};
					}
				}
				if (m_depth != 1)
				{
					Fail("a way without an end");
					return {};
				}
				const std::string result = IsPixel() ? GivePixel() : GiveVertex();
				if (!m_error.empty())
				{
					return {};
				}
				return {"#include <metal_stdlib>\nusing namespace metal;\n\n" + m_types + Head(result) + "{\n" + m_body +
							"}\n",
					m_constants};
			}

		private:
			bool Fail(const std::string& why)
			{
				m_error = why;
				return false;
			}

			bool IsPixel() const { return m_program.stage == Stage::kPixel; }

			// ---- writing the text

			void Line(const std::string& text) { m_body += std::string(size_t(m_depth), '\t') + text + "\n"; }

			void Begin(const std::string& text)
			{
				if (!text.empty())
				{
					Line(text);
				}
				Line("{");
				++m_depth;
			}

			void End()
			{
				--m_depth;
				Line("}");
			}

			void AddParameter(const std::string& text) { m_parameters += (m_parameters.empty() ? "" : ",\n\t") + text; }

			std::string Head(const std::string& result) const
			{
				return std::string(IsPixel() ? "fragment " : "vertex ") + result + " " + kFunctionName + "(" + m_parameters +
					   ")\n";
			}

			// ---- what comes in

			void DeclareConstants()
			{
				for (int i = 0; i < kFloatConstants; ++i)
				{
					if (m_program.hasFloat[i])
					{
						// (by its bits, so that it is the very same number)
						uint32_t bits[4];
						memcpy(bits, m_program.floats[i].data(), sizeof(bits));
						Line("const float4 k" + Number(i) + " = as_type<float4>(uint4(" + std::to_string(bits[0]) + "u, " +
							 std::to_string(bits[1]) + "u, " + std::to_string(bits[2]) + "u, " + std::to_string(bits[3]) +
							 "u));");
						m_floats[i] = "k" + Number(i);
					}
				}
				m_constants = ConstantsOf(m_program);
				for (size_t i = 0; i < m_constants.size(); ++i)
				{
					if (m_program.usedFloats[m_constants[i]])
					{
						m_floats[m_constants[i]] = "c[" + std::to_string(i) + "]";
					}
				}
				if (!m_constants.empty())
				{
					// (with how many there are: only then can the chip have them ready before it starts on a pixel)
					AddParameter("constant float4 (&c [[buffer(0)]])[" + std::to_string(m_constants.size()) + "]");
				}
			}

			void DeclareRegisters()
			{
				DeclareInputs();
				for (int i = 0; i < kSamplers; ++i)
				{
					DeclareTexture(i);
				}
				// (a register that was never written is 0)
				uint32_t temps = 0;
				bool hasAddress = false, hasDepth = false;
				for (const Instruction& instruction : m_program.instructions)
				{
					if (instruction.hasTarget)
					{
						const Target& target = instruction.target;
						temps |= target.file == File::kTemp && target.index < 32 ? 1u << target.index : 0;
						hasAddress |= target.file == File::kAddress;
						hasDepth |= target.file == File::kDepthOut;
						m_coloursOut |= target.file == File::kPixelOut ? 1 << target.index : 0;
					}
					for (int i = 0; i < instruction.sourceCount; ++i)
					{
						const Source& source = instruction.sources[i];
						temps |= source.file == File::kTemp && source.index < 32 ? 1u << source.index : 0;
						hasAddress |= source.isRelative;
						m_usesPlace |= source.file == File::kMisc && source.index == 0;
						m_usesSide |= source.file == File::kMisc && source.index != 0;
					}
				}
				for (int i = 0; i < 32; ++i)
				{
					if (temps >> i & 1)
					{
						Line("float4 r" + Number(i) + " = 0;");
					}
				}
				if (hasAddress)
				{
					Line("float4 a = 0;");
				}
				if (IsPixel())
				{
					DeclarePixelRegisters(hasDepth);
				}
			}

			void DeclarePixelRegisters(bool hasDepth)
			{
				m_writesDepth = hasDepth;
				for (int i = 0; i < kColours; ++i)
				{
					if (m_coloursOut >> i & 1 || (i == 0 && TestsAlpha()))
					{
						Line("float4 o" + Number(i) + " = 0;");
					}
				}
				if (hasDepth)
				{
					Line("float4 depth = 0;");
				}
				if (m_usesPlace)
				{
					// Direct3D 9 counts pixels by their corner, Metal by their middle.
					AddParameter("float4 position [[position]]");
					Line("const float4 place = position - float4(0.5, 0.5, 0, 0);");
				}
				if (m_usesSide)
				{
					AddParameter("bool isFront [[front_facing]]");
					Line("const float4 side = float4(isFront ? 1 : -1);");
				}
			}

			void DeclareInputs()
			{
				std::string members;
				int number = 0;
				for (const Declaration& declaration : m_program.declarations)
				{
					if (declaration.file != File::kInput)
					{
						continue;
					}
					const int place = IsPixel() ? PlaceOf(declaration.semantic) : number++;
					if (place < 0)
					{
						Fail("no place for usage " + Number(int(declaration.semantic.usage)));
						continue;
					}
					const std::string name = "v" + Number(declaration.index);
					if (IsPixel() && m_variant.absent >> place & 1)
					{
						Line("const float4 " + name + " = 0;");
						continue;
					}
					members += "\tfloat4 " + name + (IsPixel() ? " [[user(p" : " [[attribute(") + Number(place) + ")]];\n";
					Line("const float4 " + name + " = in." + name + ";");
				}
				if (!members.empty())
				{
					m_types += "struct In\n{\n" + members + "};\n\n";
					AddParameter("In in [[stage_in]]");
				}
			}

			bool IsCompared(int sampler) const { return m_variant.compared >> sampler & 1; }

			bool IsDepth(int sampler) const { return IsCompared(sampler) || m_variant.depths >> sampler & 1; }

			void DeclareTexture(int sampler)
			{
				const TextureKind kind = m_program.samplers[sampler];
				if (kind == TextureKind::kNone)
				{
					return;
				}
				if (!IsPixel())
				{
					Fail("a texture in a vertex shader");
					return;
				}
				const std::string number = Number(sampler);
				const char* const type = kind == TextureKind::k2D     ? IsDepth(sampler) ? "depth2d" : "texture2d"
										 : kind == TextureKind::kCube ? IsDepth(sampler) ? "depthcube" : "texturecube"
																	  : "texture3d";
				AddParameter(std::string(type) + "<float> t" + number + " [[texture(" + number + ")]]");
				AddParameter("sampler s" + number + " [[sampler(" + number + ")]]");
				if (kind == TextureKind::k2D && m_variant.fours >> sampler & 1)
				{
					Line("const float2 h" + number + " = 0.5f / float2(t" + number + ".get_width(), t" + number +
						 ".get_height()); // half a texel");
				}
			}

			// ---- reading and writing registers

			std::string NameOf(const Source& source)
			{
				if (source.isRelative)
				{
					return std::string("c[clamp(int(a.") + kParts[source.addressPart] + ") + " + Number(source.index) + ", 0, " +
						   Number(kFloatConstants - 1) + ")]";
				}
				switch (source.file)
				{
				case File::kTemp:
					return "r" + Number(source.index);
				case File::kInput:
					return "v" + Number(source.index);
				case File::kConst:
					return m_floats[source.index].empty() ? "float4(0)" : m_floats[source.index];
				case File::kMisc:
					return source.index == 0 ? "place" : "side";
				default:
					Fail("register " + Number(int(source.file)) + "." + Number(source.index));
					return "float4(0)";
				}
			}

			// Registers are always of full precision; what is computed out of them in half is made half first.
			bool IsHalf(const Instruction& instruction) const
			{
				return instruction.target.isHalf && m_settings.usesHalves && instruction.op != Op::kExp &&
					   instruction.op != Op::kLog && instruction.op != Op::kMovA;
			}

			// The parts of a source that go with those in the mask.
			std::string Load(const Source& source, int mask, bool isHalf = false)
			{
				std::string parts;
				for (int part = 0; part < 4; ++part)
				{
					if (mask >> part & 1)
					{
						parts += kParts[source.Part(part)];
					}
				}
				std::string value = NameOf(source) + (parts == kParts ? "" : "." + parts);
				if (isHalf)
				{
					value = TypeOf(CountParts(mask), true) + "(" + value + ")";
				}
				switch (source.modifier)
				{
				case Modifier::kNegate:
					return "(-" + value + ")";
				case Modifier::kAbs:
					return "abs(" + value + ")";
				case Modifier::kNegateAbs:
					return "(-abs(" + value + "))";
				default:
					return value;
				}
			}

			std::string NameOf(const Target& target)
			{
				switch (target.file)
				{
				case File::kTemp:
					return "r" + Number(target.index);
				case File::kOutput:
				case File::kPixelOut:
					return "o" + Number(target.index);
				case File::kDepthOut:
					return "depth";
				case File::kAddress:
					return "a";
				default:
					Fail("writing to register " + Number(int(target.file)) + "." + Number(target.index));
					return "";
				}
			}

			// value: as many parts as the mask names, or one for all of them.
			bool Store(const Target& target, std::string value, bool isOne, bool isHalf = false)
			{
				const int size = CountParts(target.mask);
				std::string parts;
				for (int part = 0; part < 4; ++part)
				{
					if (target.mask >> part & 1)
					{
						parts += kParts[part];
					}
				}
				if (target.isSaturated)
				{
					value = "saturate(" + value + ")";
				}
				if ((isOne && size > 1) || isHalf)
				{
					value = TypeOf(size, false) + "(" + value + ")";
				}
				Line(NameOf(target) + (parts == kParts ? "" : "." + parts) + " = " + value + ";");
				return m_error.empty();
			}

			// ---- the instructions

			bool Translate(const Instruction& instruction)
			{
				switch (instruction.op)
				{
				case Op::kNop:
					return true;
				case Op::kIfc:
					return If(instruction);
				case Op::kElse:
					End();
					Begin("else");
					return m_depth > 1;
				case Op::kEndIf:
				case Op::kEndRep:
					End();
					return m_depth > 0;
				case Op::kRep:
					return Repeat(instruction);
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
				const bool isHalf = IsHalf(instruction);
				const std::string one = isHalf ? "1.0h" : "1.0f", most = isHalf ? "HALF_MAX" : "FLT_MAX";
				const auto load = [&](int source, int mask)
				{
					return Load(instruction.sources[source], mask, isHalf);
				};
				const auto dot = [&](int mask)
				{
					return "dot(" + load(0, mask) + ", " + load(1, mask) + ")";
				};
				std::string value;
				switch (instruction.op)
				{
				case Op::kRcp:
					value = "min(" + one + " / " + load(0, 1) + ", " + most + ")";
					break;
				case Op::kRsq:
					value = "min(rsqrt(abs(" + load(0, 1) + ")), " + most + ")";
					break;
				case Op::kExp:
					value = "min(exp2(" + load(0, 1) + "), FLT_MAX)";
					break;
				case Op::kLog:
					value = "max(log2(abs(" + load(0, 1) + ")), -FLT_MAX)";
					break;
				case Op::kPow: // (anything to the power of 0 is 1, also 0)
					value = "(" + load(1, 1) + " != 0 ? pow(abs(" + load(0, 1) + "), " + load(1, 1) + ") : " + one + ")";
					break;
				case Op::kDp3:
					value = dot(7);
					break;
				case Op::kDp4:
					value = dot(15);
					break;
				default: // kDp2Add
					value = dot(3) + " + " + load(2, 1);
					break;
				}
				return Store(instruction.target, value, true, isHalf);
			}

			// x: the cosine, y: the sine.
			bool SineAndCosine(const Instruction& instruction)
			{
				Begin("");
				Line("const float angle = " + Load(instruction.sources[0], 1) + ";");
				bool isRight = true;
				for (int part = 0; part < 2; ++part)
				{
					Target target = instruction.target;
					target.mask = target.mask & 1 << part;
					isRight &= !target.mask || Store(target, part ? "sin(angle)" : "cos(angle)", true);
				}
				End();
				return isRight;
			}

			// Those that do the same for each part.
			bool PartByPart(const Instruction& instruction)
			{
				const Target& target = instruction.target;
				const int size = CountParts(target.mask);
				const bool isHalf = IsHalf(instruction);
				const auto load = [&](int source)
				{
					return Load(instruction.sources[source], target.mask, isHalf);
				};
				const auto call = [&](const char* function, int count)
				{
					std::string text = std::string(function) + "(" + load(0);
					for (int i = 1; i < count; ++i)
					{
						text += ", " + load(i);
					}
					return text + ")";
				};
				const auto choose = [&](const std::string& condition, const std::string& yes, const std::string& no)
				{
					return "select(" + no + ", " + yes + ", " + condition + ")";
				};
				const std::string none = TypeOf(size, isHalf) + "(0)", one = TypeOf(size, isHalf) + "(1)";
				std::string value;
				switch (instruction.op)
				{
				case Op::kMov:
					value = load(0);
					break;
				case Op::kMovA:
					value = call("rint", 1);
					break;
				case Op::kAdd:
					value = load(0) + " + " + load(1);
					break;
				case Op::kSub:
					value = load(0) + " - " + load(1);
					break;
				case Op::kMul:
					value = load(0) + " * " + load(1);
					break;
				case Op::kMad:
					value = load(0) + " * " + load(1) + " + " + load(2);
					break;
				case Op::kLrp:
					value = load(0) + " * (" + load(1) + " - " + load(2) + ") + " + load(2);
					break;
				case Op::kMin:
					value = call("min", 2);
					break;
				case Op::kMax:
					value = call("max", 2);
					break;
				case Op::kFrc:
					value = call("fract", 1);
					break;
				case Op::kAbs:
					value = call("abs", 1);
					break;
				case Op::kSlt:
					value = choose(load(0) + " < " + load(1), one, none);
					break;
				case Op::kSge:
					value = choose(load(0) + " >= " + load(1), one, none);
					break;
				case Op::kCmp:
					value = choose(load(0) + " >= 0", load(1), load(2));
					break;
				case Op::kDsx:
					value = call("dfdx", 1);
					break;
				case Op::kDsy:
					value = call("dfdy", 1);
					break;
				case Op::kNrm:
				{
					// (the length is that of x, y and z, whatever is written)
					const std::string whole = Load(instruction.sources[0], 7, isHalf);
					value = load(0) + " * min(rsqrt(dot(" + whole + ", " + whole + ")), " + (isHalf ? "HALF_MAX" : "FLT_MAX") +
							")";
					break;
				}
				case Op::kCrs:
					value = Cross(instruction);
					break;
				default:
					return Fail("instruction " + Number(int(instruction.op)));
				}
				return Store(target, value, false, isHalf);
			}

			std::string Cross(const Instruction& instruction)
			{
				std::string parts;
				for (int part = 0; part < 3; ++part)
				{
					if (instruction.target.mask >> part & 1)
					{
						parts += kParts[part];
					}
				}
				if (CountParts(instruction.target.mask) != int(parts.size()))
				{
					Fail("a cross product of four parts");
				}
				return "cross(" + Load(instruction.sources[0], 7, IsHalf(instruction)) + ", " +
					   Load(instruction.sources[1], 7, IsHalf(instruction)) + ")." + parts;
			}

			// ---- textures

			bool Sample(const Instruction& instruction)
			{
				const Source& texture = instruction.sources[1];
				if (texture.file != File::kSampler || texture.index >= kSamplers ||
					m_program.samplers[texture.index] == TextureKind::kNone)
				{
					return Fail("a texture that isn't declared");
				}
				std::string parts;
				for (int part = 0; part < 4; ++part)
				{
					if (instruction.target.mask >> part & 1)
					{
						parts += kParts[texture.Part(part)];
					}
				}
				const bool isFour = m_variant.fours >> texture.index & 1;
				const std::string value = isFour ? SampleFour(instruction) : SampleOne(instruction);
				if (IsDepth(texture.index) && !isFour) // (then all four are the same)
				{
					return Store(instruction.target, value, true);
				}
				return Store(instruction.target, value + (parts == kParts ? "" : "." + parts), false);
			}

			int PlaceMask(int sampler) const { return m_program.samplers[sampler] == TextureKind::k2D ? 3 : 7; }

			std::string SampleOne(const Instruction& instruction)
			{
				const Source& place = instruction.sources[0];
				const int index = instruction.sources[1].index;
				const int mask = PlaceMask(index);
				const TexLd kind = instruction.op == Op::kTexLd ? TexLd(instruction.control) : TexLd::kPlain;
				const std::string number = Number(index), last = Load(place, 8);

				std::string at = Load(place, mask), reference = Load(place, mask == 3 ? 4 : 8);
				if (kind == TexLd::kProjected)
				{
					at = at + " / " + last;
					reference = reference + " / " + last;
				}
				std::string text = "t" + number + (IsCompared(index) ? ".sample_compare(s" : ".sample(s") + number + ", " + at;
				if (IsCompared(index))
				{
					// (a depth of 24 bits ends at 1 by itself; that of 32 bits, which Apple's chips have, does not)
					text += ", saturate(" + reference + ")";
				}
				if (instruction.op == Op::kTexLdl)
				{
					text += ", level(" + last + ")";
				}
				else if (instruction.op == Op::kTexLdd)
				{
					const TextureKind texture = m_program.samplers[index];
					text += texture == TextureKind::k2D     ? ", gradient2d("
							: texture == TextureKind::kCube ? ", gradientcube("
															: ", gradient3d(";
					text += Load(instruction.sources[2], mask) + ", " + Load(instruction.sources[3], mask) + ")";
				}
				else if (kind == TexLd::kBiased)
				{
					text += ", bias(" + last + ")";
				}
				return text + ")";
			}

			// The four texels around a place, as Direct3D 9's drivers have them with "GET4": half a texel further, and in an
			// order of their own.
			std::string SampleFour(const Instruction& instruction)
			{
				const int index = instruction.sources[1].index;
				if (m_program.samplers[index] != TextureKind::k2D)
				{
					Fail("four texels of what isn't flat");
				}
				const std::string number = Number(index);
				return "t" + number + ".gather(s" + number + ", " + Load(instruction.sources[0], 3) + " + h" + number + ").zxyw";
			}

			// A pixel is left out when any part is below 0. (The neighbours that still need its values keep them.)
			bool Kill(const Instruction& instruction)
			{
				if (m_variant.isWhole)
				{
					return true;
				}
				const Target& target = instruction.target;
				const Source source = {target.file, target.index, Modifier::kNone, 0xE4};
				const std::string value = Load(source, target.mask) + " < 0";
				Begin("if (" + (CountParts(target.mask) > 1 ? "any(" + value + ")" : value) + ")");
				Line("discard_fragment();");
				End();
				return m_error.empty();
			}

			// ---- ways through the shader

			bool If(const Instruction& instruction)
			{
				static const char* const kCompares[] = {"", " > ", " == ", " >= ", " < ", " != ", " <= ", ""};
				const char* const compare = kCompares[instruction.control & 7];
				if (!*compare)
				{
					return Fail("a comparison");
				}
				Begin("if (" + Load(instruction.sources[0], 1) + compare + Load(instruction.sources[1], 1) + ")");
				return m_error.empty();
			}

			bool Repeat(const Instruction& instruction)
			{
				const Source& source = instruction.sources[0];
				if (source.file != File::kConstInt)
				{
					return Fail("a loop by another number");
				}
				const std::string name = "i" + Number(m_loops++);
				Begin("for (int " + name + " = " + std::to_string(m_program.ints[source.index][source.Part(0)]) + "; " + name +
					  " > 0; --" + name + ")");
				return true;
			}

			// ---- what goes out. Each gives the type of the function's result.

			std::string GiveVertex()
			{
				std::string members, values;
				for (const Declaration& declaration : m_program.declarations)
				{
					if (declaration.file != File::kOutput)
					{
						continue;
					}
					const std::string name = "o" + Number(declaration.index);
					const int place = PlaceOf(declaration.semantic);
					if (declaration.semantic == Semantic{Usage::kPosition, 0})
					{
						// (other shaders draw the same things again, at the very same depth)
						members += "\tfloat4 " + name + " [[position, invariant]];\n";
						// Direct3D's depth bias. Metal's own counts in the steps that a float has at that depth, which are
						// smaller up close; Direct3D's is the same everywhere.
						AddParameter("constant float& depthBias [[buffer(1)]]");
						Line(name + ".z += depthBias * " + name + ".w;");
					}
					else if (place >= 0)
					{
						members += "\tfloat4 " + name + " [[user(p" + Number(place) + ")]];\n";
					}
					else
					{
						Fail("no place for usage " + Number(int(declaration.semantic.usage)));
						return "";
					}
					m_body = "\tfloat4 " + name + " = 0;\n" + m_body;
					values += (values.empty() ? "" : ", ") + name;
				}
				m_types += "struct Out\n{\n" + members + "};\n\n";
				Line("return {" + values + "};");
				return "Out";
			}

			std::string GivePixel()
			{
				TestAlpha();
				std::string members, values;
				for (int i = 0; i < kColours; ++i)
				{
					if (!(m_coloursOut >> i & 1) || (m_variant.blendsTwo && i > 1))
					{
						continue;
					}
					const std::string name = "o" + Number(i);
					members += "\tfloat4 " + name + " [[color(" +
							   (m_variant.blendsTwo ? "0), index(" + Number(i) : Number(i)) + ")]];\n";
					values += (values.empty() ? "" : ", ") + name;
				}
				if (m_writesDepth)
				{
					members += "\tfloat depth [[depth(any)]];\n";
					values += std::string(values.empty() ? "" : ", ") + "saturate(depth.x)";
				}
				if (members.empty())
				{
					return "void";
				}
				m_types += "struct Out\n{\n" + members + "};\n\n";
				Line("return {" + values + "};");
				return "Out";
			}

			// Direct3D's numbers
			enum AlphaTest
			{
				kNever = 1,
				kAlways = 8
			};

			bool TestsAlpha() const { return m_variant.alphaTest && m_variant.alphaTest < kAlways; }

			// Leaves out the pixels whose alpha doesn't pass.
			void TestAlpha()
			{
				static const char* const kPasses[] = {"", "", " < ", " == ", " <= ", " > ", " != ", " >= "};
				if (!TestsAlpha())
				{
					return;
				}
				if (m_variant.alphaTest == kNever)
				{
					Line("discard_fragment();");
					return;
				}
				AddParameter("constant float2& numbers [[buffer(1)]]");
				const std::string alpha = m_variant.roundsAlpha ? "rint(o0.w * numbers.x)" : "o0.w * numbers.x";
				Begin("if (!(" + alpha + kPasses[m_variant.alphaTest] + "numbers.y))");
				Line("discard_fragment();");
				End();
			}

			const Program& m_program;
			const justmtl::Variant& m_variant;
			const justmtl::Settings& m_settings;
			std::string& m_error;

			std::string m_types, m_parameters, m_body;
			int m_depth = 1; // of the blocks
			int m_loops = 0;
			std::array<std::string, kFloatConstants> m_floats; // what each constant is called
			std::vector<uint8_t> m_constants;
			int m_coloursOut = 0; // a bit for each that is written
			bool m_writesDepth = false, m_usesPlace = false, m_usesSide = false;
		};
	} // namespace

	Shader Translate(
		const shader::Program& program, const Variant& variant, const Settings& settings, std::string& error)
	{
		error.clear();
		Shader result = Translator(program, variant, settings, error).Run();
		return error.empty() ? result : Shader{};
	}
} // namespace justmtl
