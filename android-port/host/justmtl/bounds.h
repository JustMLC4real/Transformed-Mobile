// Between which numbers a value in one of the game's shaders can be, whatever pixel or vertex it is for. It tells of a shader
// that leaves pixels out whether it ever will, with the constants of the moment (holes.h).
#pragma once
#include "justvk/shader/bytecode.h"
#include <limits>

namespace justmtl
{
	struct Range
	{
		float low = -std::numeric_limits<float>::infinity();
		float high = std::numeric_limits<float>::infinity();
	};

	// What the ranges depend on besides the shader.
	class Surroundings
	{
	public:
		virtual float ConstantOf(int number, int part) const = 0;
		virtual Range InputOf(int number, int part) const = 0; // of a register that comes in
		virtual Range TextureOf(int sampler, int part) const = 0;

	protected:
		~Surroundings() = default;
	};

	// How one number is worked out: only the steps that matter to it.
	class Formula
	{
	public:
		enum class Kind : uint8_t
		{
			kAnything,
			kNumber,   // low to high
			kConstant, // index, part
			kInput,    // index, part
			kTexture,  // index, part
			kAdd,      // from here on: of the steps a, b (and c)
			kMultiply,
			kLeast,
			kMost,
			kNegate,
			kSize,     // without its sign
			kSaturate,
			kEither,   // one of the two
			kMix       // c: how much of a, the rest is b
		};

		struct Step
		{
			Kind kind = Kind::kAnything;
			uint8_t part = 0;
			uint16_t index = 0;
			uint16_t a = 0, b = 0, c = 0;
			Range range;
		};

		Range Of(const Surroundings& surroundings) const;

		std::vector<Step> steps; // each after those that it needs; the last is the number itself
	};

	// Of a pixel shader: the numbers that leave the pixel out when they are below 0. canTell: whether there is nothing in the
	// shader that this can't follow.
	std::vector<Formula> LeavingOut(const shader::Program& program, bool& canTell);

	// Of a vertex shader: a part of what it gives to the pixels in this register.
	Formula Giving(const shader::Program& program, int output, int part);
} // namespace justmtl
