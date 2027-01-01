// Not in the original: the look that a mod gives the picture.
//
// Such a mod is a preset for ReShade, a program for Windows that draws effects over the finished picture: look.ini in
// the mod's folder, with the effects that are on ("Techniques") and their settings. These are here, with the settings'
// own names and meanings:
//   FakeHDR       another curve for the colours (radius1 and radius2 only set how strong it is: what else they do is
//                 less than one step of 255)
//   LumaSharpen   the difference with the pixels around made larger
//   MagicBloom    a glow round what is light: the picture blurred eight times, each time wider, and laid over it. How
//                 strong depends on how light the picture as a whole is, which it follows slowly.
//   Levels        what is black and what is white
// All others are passed over. The game has settings of its own for some of what they do.
#include "SlSceneLook.h"
#include "Mods.h"
#include "SeCore/Common/SeTickRate.h"
#include "SlRender/Common/SlRenderer.h"
#include "SlRender/Common/SlRenderTarget.h"
#include "SlRender/PcDx9/SlRenderContext.h"
#include "SlRender/PcDx9/SlTexture_Platform.h"
#include <d3d9.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>

namespace
{
	enum
	{
		kStage0 = 13, // (the game's own materials use the first ones)
		kStage1 = 14,
		kStage2 = 15,
		kLevels = 8,
		kLumaSize = 32,
		kMeanSize = 4
	};

	enum Program
	{
		kProgram_Luma,       // how light the picture is, small
		kProgram_Mean,       // the same, smaller
		kProgram_Adapt,      // ... as one number, that follows slowly
		kProgram_BlurFirst,  // to the sides, of the picture itself
		kProgram_BlurBright, // up and down, and only what is light
		kProgram_Blur,
		kProgram_Sum,
		kProgram_Look,
		kProgram_LookWithGlow,
		kProgram_Count
	};
	const char* const kProgramNumbers[kProgram_Count] = {"0", "1", "2", "3", "4", "5", "6", "7", "8"};

	const char kVertexSource[] =
		"struct Out { float4 pos : POSITION; float2 uv : TEXCOORD0; float4 a : TEXCOORD1; float4 b : TEXCOORD2; float4 c : TEXCOORD3; };\n"
		"Out main(float4 pos : POSITION, float2 uv : TEXCOORD0, float4 a : TEXCOORD1, float4 b : TEXCOORD2, float4 c : TEXCOORD3)\n"
		"{\n"
		"	Out o; o.pos = pos; o.uv = uv; o.a = a; o.b = b; o.c = c; return o;\n"
		"}\n";

	// a: a step between samples (x, y), the exposure to keep, how far to follow the light in this frame
	// b: HDRPower, the difference of the two radii, fBloom_Threshold, fBloom_Intensity
	// c: sharp_strength, sharp_clamp, the black point, one over the way from black to white
	const char kPixelSource[] =
		"sampler2D map0 : register(s13);\n"
		"sampler2D map1 : register(s14);\n"
		"sampler2D map2 : register(s15);\n"
		"static const float3 kLuma = float3(0.2126, 0.7152, 0.0722);\n"
		"static const float kWeights[5] = { 0.201803, 0.178091, 0.122399, 0.065516, 0.027311 };\n"
		"float3 Curve(float3 colour, float4 b)\n"
		"{\n"
		"	float3 more = colour * 1.04 * b.y;\n"
		"	return saturate(pow(abs(colour + more), b.x) + more);\n"
		"}\n"
		"float3 Hable(float3 x) { return ((x * (0.15 * x + 0.05) + 0.004) / (x * (0.15 * x + 0.5) + 0.06)) - 0.02 / 0.3; }\n"
		"float4 main(float2 uv : TEXCOORD0, float4 a : TEXCOORD1, float4 b : TEXCOORD2, float4 c : TEXCOORD3) : COLOR\n"
		"{\n"
		"#if PROGRAM <= 1\n"
		"	float sum = 0;\n"
		"	[unroll] for (int i = 0; i < 16; ++i)\n"
		"	{\n"
		"		float3 colour = tex2D(map0, uv + (float2(i % 4, i / 4) - 1.5) * a.xy).rgb;\n"
		"#if PROGRAM == 0\n"
		"		colour = dot(Curve(colour, b), kLuma);\n"
		"#endif\n"
		"		sum += colour.r;\n"
		"	}\n"
		"	return sum / 16;\n"
		"#elif PROGRAM == 2\n"
		"	float now = (tex2D(map0, float2(0.25, 0.25)).r + tex2D(map0, float2(0.75, 0.25)).r\n"
		"		+ tex2D(map0, float2(0.25, 0.75)).r + tex2D(map0, float2(0.75, 0.75)).r) / 4;\n"
		"	return lerp(tex2D(map1, float2(0.5, 0.5)).r, now, a.w);\n"
		"#elif PROGRAM <= 5\n"
		"	float3 sum = 0;\n"
		"	[unroll] for (int i = -4; i <= 4; ++i)\n"
		"	{\n"
		"		float3 colour = tex2D(map0, uv + i * a.xy).rgb;\n"
		"#if PROGRAM == 3\n"
		"		colour = Curve(colour, b);\n"
		"#endif\n"
		"		sum += colour * kWeights[abs(i)];\n"
		"	}\n"
		"#if PROGRAM == 4\n"
		"	sum = pow(abs(sum), b.z) * b.w;\n"
		"#endif\n"
		"	return float4(sum, 1);\n"
		"#elif PROGRAM == 6\n"
		"	return tex2D(map0, uv) + tex2D(map1, uv);\n"
		"#else\n"
		"	float4 picture = tex2D(map0, uv);\n"
		"	float3 colour = Curve(picture.rgb, b);\n"
		"	float3 around = Curve(tex2D(map0, uv + a.xy).rgb, b) + Curve(tex2D(map0, uv - a.xy).rgb, b)\n"
		"		+ Curve(tex2D(map0, uv + float2(a.x, -a.y)).rgb, b) + Curve(tex2D(map0, uv + float2(-a.x, a.y)).rgb, b);\n"
		"	colour = saturate(colour + clamp(dot(colour - around / 4, kLuma) * c.x, -c.y, c.y));\n"
		"#if PROGRAM == 8\n"
		"	float exposure = a.z / max(tex2D(map2, float2(0.5, 0.5)).r, 0.00001);\n"
		"	colour = 1 - (1 - colour) * (1 - Hable(tex2D(map1, uv).rgb / 8 * exposure) / Hable(11.2).r);\n"
		"#endif\n"
		"	return float4((colour - c.z) * c.w, picture.a);\n"
		"#endif\n"
		"}\n";

	struct Settings
	{
		bool isOn, hasGlow;
		float curvePower, curveRadii;
		float sharpStrength, sharpClamp, sharpOffset;
		float glowThreshold, glowIntensity, exposure, adaptSpeed;
		float black, white; // from 0 to 1
	};

	typedef std::map<std::string, std::string> Values; // "effect.fx/setting": what it says

	std::string Trimmed(const std::string& text)
	{
		const char* const kSpace = " \t\r\n";
		const size_t start = text.find_first_not_of(kSpace);
		return start == std::string::npos ? "" : text.substr(start, text.find_last_not_of(kSpace) + 1 - start);
	}

	Values ReadPreset(const char* path)
	{
		Values values;
		FILE* const file = fopen(path, "rb");
		if (file == 0)
		{
			return values;
		}
		std::string text;
		char block[4096];
		for (size_t count; (count = fread(block, 1, sizeof(block), file)) > 0;)
		{
			text.append(block, count);
		}
		fclose(file);
		std::string effect;
		for (size_t start = 0; start < text.size();)
		{
			const size_t end = text.find('\n', start) == std::string::npos ? text.size() : text.find('\n', start);
			const std::string line = Trimmed(text.substr(start, end - start));
			const size_t middle = line.find('=');
			start = end + 1;
			if (line.size() > 2 && line[0] == '[')
			{
				effect = line.substr(1, line.find(']') - 1);
			}
			else if (middle != std::string::npos)
			{
				values[effect + "/" + Trimmed(line.substr(0, middle))] = Trimmed(line.substr(middle + 1));
			}
		}
		return values;
	}

	Settings ReadSettings()
	{
		Settings settings = {};
		const std::string path = PathOfModFile("look.ini");
		const Values values = path.empty() ? Values() : ReadPreset(path.c_str());
		const Values::const_iterator techniques = values.find("/Techniques");
		if (techniques == values.end())
		{
			return settings;
		}
		const std::string all = "," + techniques->second + ",";
		const auto isOn = [&](const char* technique) { return all.find(std::string(",") + technique + "@") != std::string::npos; };
		const auto get = [&](const char* name, float otherwise)
		{
			const Values::const_iterator found = values.find(name);
			return found == values.end() ? otherwise : static_cast<float>(atof(found->second.c_str()));
		};
		const bool hasCurve = isOn("HDR"), isSharp = isOn("LumaSharpen"), hasLevels = isOn("Levels");
		settings.hasGlow = isOn("MagicBloom");
		settings.isOn = hasCurve || isSharp || hasLevels || settings.hasGlow;
		settings.curvePower = hasCurve ? get("FakeHDR.fx/HDRPower", 1.3f) : 1.0f;
		settings.curveRadii = hasCurve ? get("FakeHDR.fx/radius2", 0.87f) - get("FakeHDR.fx/radius1", 0.793f) : 0.0f;
		settings.sharpStrength = isSharp ? get("LumaSharpen.fx/sharp_strength", 0.65f) : 0.0f;
		settings.sharpClamp = get("LumaSharpen.fx/sharp_clamp", 0.035f);
		settings.sharpOffset = get("LumaSharpen.fx/offset_bias", 1.0f);
		settings.glowThreshold = get("MagicBloom.fx/fBloom_Threshold", 2.0f);
		settings.glowIntensity = get("MagicBloom.fx/fBloom_Intensity", 1.0f);
		settings.exposure = get("MagicBloom.fx/fExposure", 0.5f);
		settings.adaptSpeed = get("MagicBloom.fx/fAdapt_Speed", 0.1f);
		settings.black = hasLevels ? get("Levels.fx/BlackPoint", 16.0f) / 255.0f : 0.0f;
		settings.white = hasLevels ? get("Levels.fx/WhitePoint", 235.0f) / 255.0f : 1.0f;
		printf("look: curve %.3f, sharp %.3f, glow %d, levels %.3f to %.3f\n", settings.curvePower, settings.sharpStrength,
			settings.hasGlow, settings.black, settings.white);
		return settings;
	}

	template <typename T> void Release(T*& object)
	{
		if (object != 0)
		{
			object->Release();
			object = 0;
		}
	}

	IDirect3DVertexShader9* g_vertexShader = 0;
	IDirect3DPixelShader9* g_programs[kProgram_Count];
	bool g_isBroken = false; // can't be made: not tried again

	struct Target
	{
		IDirect3DTexture9* m_pTexture;
		unsigned int m_width, m_height;
	};

	// for one size of picture
	unsigned int g_width = 0, g_height = 0;
	Target g_result, g_luma, g_mean, g_adapted[2];
	Target g_levels[kLevels], g_work[kLevels];
	unsigned int g_adapt = 0; // the one that was drawn last
	bool g_isAdapted = false;

	bool MakePrograms(IDirect3DDevice9* device)
	{
		if (g_vertexShader != 0 || g_isBroken)
		{
			return !g_isBroken;
		}
		ID3DBlob* code = 0;
		if (D3DCompile(kVertexSource, sizeof(kVertexSource) - 1, 0, 0, 0, "main", "vs_3_0", 0, 0, &code, 0) == S_OK)
		{
			device->CreateVertexShader(static_cast<const DWORD*>(code->GetBufferPointer()), &g_vertexShader);
		}
		Release(code);
		g_isBroken = g_vertexShader == 0;
		for (unsigned int i = 0; i < kProgram_Count && !g_isBroken; ++i)
		{
			const D3D_SHADER_MACRO macros[] = {{"PROGRAM", kProgramNumbers[i]}, {0, 0}};
			if (D3DCompile(kPixelSource, sizeof(kPixelSource) - 1, "Look", macros, 0, "main", "ps_3_0", 0, 0, &code, 0) == S_OK)
			{
				device->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()), &g_programs[i]);
			}
			Release(code);
			g_isBroken = g_programs[i] == 0;
		}
		if (g_isBroken)
		{
			printf("look: its programs can't be made\n");
		}
		return !g_isBroken;
	}

	bool MakeTarget(IDirect3DDevice9* device, Target& target, unsigned int width, unsigned int height, D3DFORMAT format)
	{
		target.m_width = width > 0 ? width : 1;
		target.m_height = height > 0 ? height : 1;
		return device->CreateTexture(target.m_width, target.m_height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT,
				   &target.m_pTexture, 0) == D3D_OK;
	}

	bool MakeTargets(IDirect3DDevice9* device, unsigned int width, unsigned int height, bool hasGlow)
	{
		if (g_width == width && g_height == height)
		{
			return true;
		}
		SlSceneLook_ReleaseTargets();
		const D3DFORMAT kFine = D3DFMT_A16B16G16R16F;
		bool isMade = MakeTarget(device, g_result, width, height, D3DFMT_A8R8G8B8);
		if (hasGlow)
		{
			isMade = isMade && MakeTarget(device, g_luma, kLumaSize, kLumaSize, kFine) &&
					 MakeTarget(device, g_mean, kMeanSize, kMeanSize, kFine) && MakeTarget(device, g_adapted[0], 1, 1, kFine) &&
					 MakeTarget(device, g_adapted[1], 1, 1, kFine);
			for (unsigned int i = 0; i < kLevels && isMade; ++i)
			{
				isMade = MakeTarget(device, g_levels[i], width >> (i + 1), height >> (i + 1), kFine) &&
						 MakeTarget(device, g_work[i], width >> (i + 1), height >> (i + 1), kFine);
			}
		}
		if (!isMade)
		{
			SlSceneLook_ReleaseTargets();
			return false;
		}
		g_width = width;
		g_height = height;
		g_isAdapted = false;
		return true;
	}

	const D3DRENDERSTATETYPE kStates[] = {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE, D3DRS_ALPHATESTENABLE,
		D3DRS_ALPHABLENDENABLE, D3DRS_CULLMODE, D3DRS_FILLMODE, D3DRS_COLORWRITEENABLE, D3DRS_SRGBWRITEENABLE};
	const DWORD kValues[] = {D3DZB_FALSE, FALSE, FALSE, FALSE, FALSE, D3DCULL_NONE, D3DFILL_SOLID, 0xF, FALSE};
	const unsigned int kStateCount = sizeof(kStates) / sizeof(kStates[0]);

	// The states and programs of its passes; the engine's are put back when it goes.
	class Passes
	{
	public:
		Passes(SlRenderContext& context, const SlResPtr<SlTexture>& picture, const Settings& settings)
			: m_context(context), m_device(context.m_pDevice), m_picture(picture), m_settings(settings)
		{
			SetPictureAsTarget(); // (no depth, and the history target of the motion blur let go)
			for (unsigned int i = 0; i < kStateCount; ++i)
			{
				m_device->SetRenderState(kStates[i], kValues[i]);
			}
			m_device->SetVertexShader(g_vertexShader);
			m_device->SetFVF(D3DFVF_XYZW | D3DFVF_TEX4 | D3DFVF_TEXCOORDSIZE4(1) | D3DFVF_TEXCOORDSIZE4(2) | D3DFVF_TEXCOORDSIZE4(3));
		}

		~Passes()
		{
			m_device->SetTexture(kStage0, 0);
			m_device->SetTexture(kStage1, 0);
			m_device->SetTexture(kStage2, 0);
			m_device->SetVertexShader(m_context.m_pVertexShader);
			m_device->SetPixelShader(m_context.m_pPixelShader);
			for (unsigned int i = 0; i < kStateCount; ++i)
			{
				m_device->SetRenderState(kStates[i], m_context.m_renderStates[kStates[i]]);
			}
			SetPictureAsTarget();
		}

		// stepX, stepY: between two samples, in parts of what is read
		void Draw(Program program, const Target& target, IDirect3DBaseTexture9* from, float stepX, float stepY,
			IDirect3DBaseTexture9* second = 0, IDirect3DBaseTexture9* third = 0, float exposure = 0, float adaptation = 0)
		{
			struct Vertex
			{
				float x, y, z, w, u, v, a[4], b[4], c[4];
			};
			IDirect3DSurface9* surface = 0;
			target.m_pTexture->GetSurfaceLevel(0, &surface);
			m_device->SetRenderTarget(0, surface); // (its whole size becomes the viewport and the scissor)
			surface->Release();
			m_device->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0); // (so what was there isn't fetched)
			SetTexture(kStage0, from);
			SetTexture(kStage1, second);
			SetTexture(kStage2, third);
			// the corners moved by half a pixel, so each pixel reads its own texel (Direct3D 9's pixel centres)
			const float halfX = 1.0f / static_cast<float>(target.m_width);
			const float halfY = 1.0f / static_cast<float>(target.m_height);
			Vertex quad[4];
			for (int i = 0; i < 4; ++i)
			{
				const float u = static_cast<float>(i & 1);
				const float v = static_cast<float>(i >> 1);
				const Vertex corner = {u * 2.0f - 1.0f - halfX, 1.0f - v * 2.0f + halfY, 0.0f, 1.0f, u, v,
					{stepX, stepY, exposure, adaptation},
					{m_settings.curvePower, m_settings.curveRadii, m_settings.glowThreshold, m_settings.glowIntensity},
					{m_settings.sharpStrength, m_settings.sharpClamp, m_settings.black,
						1.0f / (m_settings.white > m_settings.black ? m_settings.white - m_settings.black : 0.00025f)}};
				quad[i] = corner;
			}
			m_device->SetPixelShader(g_programs[program]);
			m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
		}

	private:
		void SetPictureAsTarget()
		{
			SlRenderTarget target;
			target.m_colour[0].m_texture = m_picture;
			SlRenderer::SetRenderTarget(m_context, target, 0, 1);
		}

		void SetTexture(DWORD stage, IDirect3DBaseTexture9* texture)
		{
			m_device->SetTexture(stage, texture);
			m_device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
			m_device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			m_device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
			m_device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			m_device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			m_device->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, 0);
		}

		SlRenderContext& m_context;
		IDirect3DDevice9* m_device;
		const SlResPtr<SlTexture> m_picture;
		const Settings& m_settings;
	};

	// The glow: all its widths together.
	const Target& DrawGlow(Passes& passes, IDirect3DBaseTexture9* picture, const Settings& settings)
	{
		// how light the picture is
		const float kSamples = 4.0f;
		passes.Draw(kProgram_Luma, g_luma, picture, 1.0f / (kLumaSize * kSamples), 1.0f / (kLumaSize * kSamples));
		passes.Draw(kProgram_Mean, g_mean, g_luma.m_pTexture, 1.0f / (kMeanSize * kSamples), 1.0f / (kMeanSize * kSamples));
		const float frames = SeTickRate::g_renderFrameDt * 60.0f; // (its speed is that at 60 pictures a second)
		const unsigned int next = g_adapt ^ 1;
		passes.Draw(kProgram_Adapt, g_adapted[next], g_mean.m_pTexture, 0, 0, g_adapted[g_adapt].m_pTexture, 0, 0,
			g_isAdapted ? 1.0f - powf(1.0f - settings.adaptSpeed, frames) : 1.0f);
		g_adapt = next;
		g_isAdapted = true;

		const float kSteps[kLevels] = {2, 4, 8, 8, 16, 32, 64, 128}; // in pixels of the picture
		IDirect3DBaseTexture9* from = picture;
		for (unsigned int i = 0; i < kLevels; ++i)
		{
			const float x = kSteps[i] / static_cast<float>(g_width);
			const float y = kSteps[i] / static_cast<float>(g_height);
			passes.Draw(i == 0 ? kProgram_BlurFirst : kProgram_Blur, g_work[i], from, x, 0);
			passes.Draw(i == 0 ? kProgram_BlurBright : kProgram_Blur, g_levels[i], g_work[i].m_pTexture, 0, y);
			from = g_levels[i].m_pTexture;
		}
		for (unsigned int i = kLevels - 1; i-- > 0;)
		{
			const Target& wider = i == kLevels - 2 ? g_levels[i + 1] : g_work[i + 1];
			passes.Draw(kProgram_Sum, g_work[i], g_levels[i].m_pTexture, 0, 0, wider.m_pTexture);
		}
		return g_work[0];
	}
} // namespace

void SlSceneLook_Draw(SlRenderContext& context, const SlResPtr<SlTexture>& picture)
{
	static const Settings s_settings = ReadSettings();
	SlTexture* const texture = picture.Get();
	if (!s_settings.isOn || texture == 0 || !MakePrograms(context.m_pDevice) ||
		!MakeTargets(context.m_pDevice, texture->m_width, texture->m_height, s_settings.hasGlow))
	{
		return;
	}
	IDirect3DBaseTexture9* const from = texture->m_platform.m_pTexture;
	{
		Passes passes(context, picture, s_settings);
		IDirect3DBaseTexture9* const glow = s_settings.hasGlow ? DrawGlow(passes, from, s_settings).m_pTexture : 0;
		const float offset = 0.5f * s_settings.sharpOffset;
		passes.Draw(s_settings.hasGlow ? kProgram_LookWithGlow : kProgram_Look, g_result, from,
			offset / static_cast<float>(g_width), offset / static_cast<float>(g_height), glow,
			g_adapted[g_adapt].m_pTexture, s_settings.exposure);
	}
	IDirect3DSurface9* result = 0;
	g_result.m_pTexture->GetSurfaceLevel(0, &result);
	IDirect3DSurface9* const to = texture->m_platform.GetSurfaceLevel(context, 0, 0);
	context.m_pDevice->StretchRect(result, 0, to, 0, D3DTEXF_POINT);
	result->Release();
	to->Release();
}

void SlSceneLook_ReleaseTargets()
{
	Target* const single[] = {&g_result, &g_luma, &g_mean, &g_adapted[0], &g_adapted[1]};
	for (Target* const target : single)
	{
		Release(target->m_pTexture);
	}
	for (unsigned int i = 0; i < kLevels; ++i)
	{
		Release(g_levels[i].m_pTexture);
		Release(g_work[i].m_pTexture);
	}
	g_width = 0;
	g_height = 0;
}
