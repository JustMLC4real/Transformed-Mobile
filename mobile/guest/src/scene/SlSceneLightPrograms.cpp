// Making the programs of SlSceneLightShaders.h. The phone has no compiler for them: scripts/shader_variants.py and
// scripts/make_shaders.py compile them beforehand, and D3DCompile finds them by a sum of the settings and the text.
#include "SlSceneLightPrograms.h"
#include "SlSceneLightShaders.h"
#include <d3dcompiler.h>
#include <stdlib.h>

namespace
{
	using OnePass::ShadowFilter;

	// A program that is made at most once, also when it fails.
	template <class Program>
	struct Once
	{
		Program* program = 0;
		bool isTried = false;

		template <class Make>
		Program* Get(Make make)
		{
			if (!isTried)
			{
				isTried = true;
				program = make();
			}
			return program;
		}
	};

	template <class Program, size_t kLength, class Create>
	Program* Compile(const char (&text)[kLength], const D3D_SHADER_MACRO* macros, const char* target, Create create)
	{
		ID3DBlob* code = 0;
		if (D3DCompile(text, kLength - 1, 0, macros, 0, "main", target, 0, 0, &code, 0) != S_OK)
		{
			return 0;
		}
		Program* program = 0;
		create(static_cast<const DWORD*>(code->GetBufferPointer()), &program);
		code->Release();
		return program;
	}

	IDirect3DPixelShader9* MakePixelProgram(IDirect3DDevice9* device, const D3D_SHADER_MACRO* macros)
	{
		return Compile<IDirect3DPixelShader9>(kPixel, macros, "ps_3_0",
			[=](const DWORD* code, IDirect3DPixelShader9** program) { device->CreatePixelShader(code, program); });
	}

	// The filter's number in the program: its setting BROAD.
	const char* NumberOf(ShadowFilter filter)
	{
		switch (filter)
		{
		case ShadowFilter::EachPixel:
			return "1";
		case ShadowFilter::FourPixels:
			return "2";
		default:
			return "3";
		}
	}
} // namespace

namespace OnePass
{
	ShadowFilter ChosenFilter()
	{
		static const char* const s_env = getenv("SART_SHADOWSHARED");
		const char asked = s_env != 0 ? s_env[0] : 0;
		return asked == '0'   ? ShadowFilter::EachPixel
			   : asked == '2' ? ShadowFilter::FourPixels
							  : ShadowFilter::HalfSize;
	}

	IDirect3DVertexShader9* CornerProgram(IDirect3DDevice9* device)
	{
		static Once<IDirect3DVertexShader9> s_program;
		return s_program.Get(
			[=]
			{
				return Compile<IDirect3DVertexShader9>(kVertex, 0, "vs_3_0",
					[=](const DWORD* code, IDirect3DVertexShader9** program)
					{ device->CreateVertexShader(code, program); });
			});
	}

	IDirect3DPixelShader9* LightProgram(IDirect3DDevice9* device, unsigned int kind)
	{
		static Once<IDirect3DPixelShader9> s_programs[kKinds];
		return s_programs[kind].Get(
			[=]
			{
				const char* const filter = (kind & kUnshadowed) != 0  ? "4"
										   : (kind & kWorldOnly) != 0 ? "5"
										   : (kind & kBroad) != 0     ? NumberOf(ChosenFilter())
																	  : "0";
				const D3D_SHADER_MACRO macros[] = {{"VOLUMES", (kind & kVolumes) != 0 ? "1" : "0"}, {"BROAD", filter},
					{"HEIGHT", (kind & kGroundFog) != 0 ? "1" : "0"}, {"MATTE", (kind & kMatte) != 0 ? "1" : "0"},
					{0, 0}};
				return MakePixelProgram(device, macros);
			});
	}

	IDirect3DPixelShader9* DampProgram(IDirect3DDevice9* device, bool hasGroundFog)
	{
		static Once<IDirect3DPixelShader9> s_programs[2];
		return s_programs[hasGroundFog].Get(
			[=]
			{
				const D3D_SHADER_MACRO macros[] = {{"VOLUMES", "0"}, {"BROAD", "0"},
					{"HEIGHT", hasGroundFog ? "1" : "0"}, {"DAMP", "1"}, {0, 0}};
				return MakePixelProgram(device, macros);
			});
	}

	IDirect3DPixelShader9* HalfShadowProgram(IDirect3DDevice9* device)
	{
		static Once<IDirect3DPixelShader9> s_program;
		return s_program.Get(
			[=]
			{
				const D3D_SHADER_MACRO macros[] = {
					{"VOLUMES", "0"}, {"BROAD", "3"}, {"HEIGHT", "0"}, {"HALF", "1"}, {0, 0}};
				return MakePixelProgram(device, macros);
			});
	}

	IDirect3DPixelShader9* BothSplitsProgram(IDirect3DDevice9* device)
	{
		static Once<IDirect3DPixelShader9> s_program;
		return s_program.Get(
			[=]
			{
				const D3D_SHADER_MACRO macros[] = {
					{"VOLUMES", "1"}, {"BROAD", NumberOf(ChosenFilter())}, {"HEIGHT", "0"}, {"TEST", "6"}, {0, 0}};
				return MakePixelProgram(device, macros);
			});
	}

	IDirect3DPixelShader9* FourTogetherProgram(IDirect3DDevice9* device)
	{
		static Once<IDirect3DPixelShader9> s_program;
		return s_program.Get(
			[=]
			{
				const D3D_SHADER_MACRO macros[] = {
					{"VOLUMES", "1"}, {"BROAD", "2"}, {"HEIGHT", "0"}, {"TEST", "0"}, {0, 0}};
				return MakePixelProgram(device, macros);
			});
	}
} // namespace OnePass
