// Makes Metal's language of one of the game's shaders: a text, which the device compiles.
//
// The shaders are read by the same part as JustVK's (host/justvk/shader/bytecode.h), and what comes out does the same as its
// SPIR-V (translate.cpp there): where Direct3D and Metal differ, look for the reason there. Metal compiles a text with
// variables well, so each of Direct3D's registers simply becomes one.
//
// What the two sides agree on:
//   buffer 0      the shader's own constants, as an array of four floats: only those it uses, packed (constants)
//   buffer 1      of a pixel shader: PixelNumbers, for the alpha test; of a vertex shader: how far to move its depth
//   attribute n   what comes into a vertex shader, numbered as it was declared
//   texture n, sampler n   Direct3D's sampler n of the pixel shader
//   user(p<n>)    what goes from vertices to pixels, by its meaning (shader::PlaceOf)
#pragma once
#include "justvk/shader/translate.h"

namespace justmtl
{
	// What a shader has to be made for besides its own text.
	struct Variant : shader::Variant
	{
		uint16_t depths = 0; // samplers whose texture is a depth that is read as a number: Metal has a type of its own for it
		bool isWhole = false; // it is sure that the shader itself leaves no pixel out
		uint8_t rest = 0;     // (so that it can be compared as bytes)
	};

	struct Settings
	{
		bool usesHalves = true; // half precision where the game's shader asks for it
	};

	struct Shader
	{
		std::string text;
		std::vector<uint8_t> constants; // the numbers of the constants to give, in order
	};

	extern const char* const kFunctionName; // in the text, of either kind of shader

	// Gives no text when it can't be done; error: why not.
	Shader Translate(
		const shader::Program& program, const Variant& variant, const Settings& settings, std::string& error);
} // namespace justmtl
