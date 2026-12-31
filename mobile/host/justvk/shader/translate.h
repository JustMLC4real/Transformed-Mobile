// Makes SPIR-V of one of the game's shaders, for Vulkan 1.1 without any feature that a phone may lack.
//
// What the two sides agree on:
//   set 0       the shader's own constants, as an array of four floats: binding 0 for vertices, 1 for pixels. Only
//   those
//               it uses, packed (Shader::constants)
//   set 1       the pixel shader's textures with their samplers, numbered in the order of Direct3D's (Shader::samplers)
//   push data   PixelNumbers, for the alpha test
//   locations   what goes from vertices to pixels has a place by its meaning, so that any two shaders fit (PlaceOf);
//   what
//               comes into a vertex shader is numbered as it was declared (Shader::inputs)
#pragma once
#include "bytecode.h"

namespace shader
{
	// What a shader has to be made for besides its own text: Direct3D has these outside of it.
	struct Variant
	{
		uint16_t compared = 0;    // samplers whose texture is a depth to compare with
		uint16_t fours = 0;       // samplers that give four texels at once
		uint16_t absent = 0;      // places that the vertex shader doesn't fill (PlaceOf)
		uint8_t alphaTest = 0;    // Direct3D's comparison; 0: none
		bool roundsAlpha = false; // before that, to steps as the picture has them
		bool blendsTwo = false;   // the second colour is not for a second picture but to blend with
		uint8_t rest = 0;         // (so that it can be compared as bytes)

		bool operator==(const Variant& other) const
		{
			return compared == other.compared && fours == other.fours && absent == other.absent &&
				   alphaTest == other.alphaTest && roundsAlpha == other.roundsAlpha && blendsTwo == other.blendsTwo;
		}
	};

	struct PixelNumbers
	{
		float alphaScale, alphaReference;
	};

	struct Settings
	{
		bool canDemote = false;  // the driver has VK_EXT_shader_demote_to_helper_invocation
		bool givesDepth = false; // a shader that leaves pixels out writes the depth that they have anyway
	};

	constexpr int kPlaces = 16;

	// Where a value lies between the vertex and the pixel shader; -1: nowhere.
	int PlaceOf(Semantic semantic);

	struct Shader
	{
		std::vector<uint32_t> code;
		std::vector<uint8_t> constants; // the numbers of the constants to give, in order
	};

	// The places that a shader fills or reads.
	uint16_t PlacesOf(const Program& program);

	// Gives no code when it can't be done; error: why not.
	Shader Translate(const Program& program, const Variant& variant, const Settings& settings, std::string& error);
} // namespace shader
