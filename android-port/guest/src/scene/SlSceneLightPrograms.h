// The graphics chip's programs for the light in one pass, and what they and the code that draws with them have to agree
// about. SlSceneLightShaders.h has their texts, and explains every texture and constant.
#pragma once
#include <d3d9.h>

namespace OnePass
{
	enum Stage
	{
		kHalfStage = 6,    // (the engine's own: put back after)
		kVolume2Stage = 7, // (the last of the engine's own)
		kDepthStage = 8,
		kShadowStage,
		kGlowStage,
		kColourStage,
		kNormalStage,
		kOcclusionStage,
		kVolume0Stage,
		kVolume1Stage,
		kStageCount
	};

	enum Constant
	{
		kDepthTint = 0,
		kSunDirection = 1,
		kSunColour = 2,
		kAmbient = 3,
		kFogRange = 4,
		kFogColour = 5,
		kCellMove = 6,
		kToWorld = 9,
		kDiffuseBlend = 12,
		kShineBlend = 13,
		kSpheres = 14,
		kFades = 17,
		kSplitScale = 18,
		kSplitMove = 21,
		kBias = 27,
		kShadowSize = 28,
		kWeights = 29,
		kTint = 30,
		kFogHeight = 31,
		kPitches = 32,
		kHalfMove = 33,
		kSteepest = 34,
		kConstantCount
	};

	const unsigned int kSplits = 3; // of the shadow: near, middle, far

	// How a wide shadow is filtered; by SART_SHADOWSHARED: 0, 2, or anything else.
	enum class ShadowFilter
	{
		EachPixel,  // every pixel looks for itself
		FourPixels, // four pixels look together
		HalfSize    // the shadow at half size first
	};

	ShadowFilter ChosenFilter();

	// The kinds of the program for the light.
	enum Kind
	{
		kVolumes = 1, // with the ambient light volumes
		kBroad = 2,   // with a wide shadow filter
		kGroundFog = 4,
		kUnshadowed = 8,
		kMatte = 16,     // without the shine of the sun and of the ambient light
		kWorldOnly = 32, // only the shadow of the world itself, from one split
		kKinds = 64
	};

	// Each is made at its first use; 0 when that can't be done.
	IDirect3DVertexShader9* CornerProgram(IDirect3DDevice9* device);
	IDirect3DPixelShader9* LightProgram(IDirect3DDevice9* device, unsigned int kind);
	IDirect3DPixelShader9* DampProgram(IDirect3DDevice9* device, bool hasGroundFog);
	IDirect3DPixelShader9* HalfShadowProgram(IDirect3DDevice9* device);

	// Two that are only for measuring (enum Way in SlSceneLightPass.h).
	IDirect3DPixelShader9* BothSplitsProgram(IDirect3DDevice9* device);
	IDirect3DPixelShader9* FourTogetherProgram(IDirect3DDevice9* device);
} // namespace OnePass
