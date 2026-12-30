// The shaders that the game compiles while it runs. Android has no compiler for them, so every one that it can ask for
// is compiled beforehand on the PC (scripts/shader_variants.py and make_shaders.py) and found here by a sum of its
// text.
//
// What is summed up: the entry point, the target and the macros, one a line, an empty line, and the source.
#include "guest.h"
#include <atomic>
#include <cstdlib>
#include <d3d9.h>
#include <vector>

namespace
{
	const size_t kLargestShader = 1 << 18;

	// ---- an ID3DBlob, in which the game gets a shader or an error

	class Blob final
	{
	public:
		Blob(const char* data, size_t size) : m_data(data, data + size) {}

		// (the game calls these by their order)
		virtual HRESULT QueryInterface(const GUID&, void** out)
		{
			*out = nullptr;
			return E_NOINTERFACE;
		}

		virtual ULONG AddRef() { return ++m_references; }

		virtual ULONG Release()
		{
			const ULONG left = --m_references;
			if (!left)
			{
				delete this;
			}
			return left;
		}

		virtual void* GetBufferPointer() { return m_data.data(); }

		virtual size_t GetBufferSize() { return m_data.size(); }

	private:
		std::atomic<ULONG> m_references{1};
		std::vector<char> m_data;
	};

	// ---- finding a shader

	// D3D_SHADER_MACRO: the last one of a list has no name.
	struct Macro
	{
		const char *name, *value;
	};

	std::string DescribeShader(
		const char* source, size_t size, const Macro* macros, const char* entryPoint, const char* target)
	{
		std::string text = std::string(entryPoint) + "\n" + target + "\n";
		for (; macros && macros->name; ++macros)
		{
			text += std::string(macros->name) + "=" + (macros->value ? macros->value : "") + "\n";
		}
		text += "\n";
		text.append(source, size);
		return text;
	}

	// The file's name without its ending: the 64-bit FNV-1a sum of the text.
	std::string ShaderName(const std::string& text)
	{
		u64 sum = 14695981039346656037ull;
		for (const char c : text)
		{
			sum = (sum ^ u8(c)) * 1099511628211ull;
		}
		char name[64];
		snprintf(name, sizeof(name), "/shaders/%016llx", (unsigned long long)sum);
		return name;
	}

	FILE* OpenEither(const std::string& first, const std::string& second)
	{
		FILE* const file = fopen(first.c_str(), "rb");
		return file ? file : fopen(second.c_str(), "rb");
	}

	// Direct3D's D3DCompile. errors may be nullptr.
	i32 CompileShader(const char* source, size_t size, const char* name, const Macro* macros, void*,
		const char* entryPoint, const char* target, u32, u32, Blob** code, Blob** errors)
	{
		const std::string text = DescribeShader(source, size, macros, entryPoint, target);
		const std::string file = ShaderName(text);
		const std::string base = g_saveFolder + "/.." + file;
		if (errors)
		{
			*errors = nullptr;
		}
		*code = nullptr;
		if (FILE* const compiled = OpenEither(base + ".cso", g_gameFolder + file + ".cso"))
		{
			std::vector<char> data(kLargestShader);
			const size_t read = fread(data.data(), 1, data.size(), compiled);
			fclose(compiled);
			*code = new Blob(data.data(), read);
			return 0;
		}

		// Left there for make_shaders.py, which fetches and compiles it.
		Log("shader %s %s: not compiled beforehand (%s)", name ? name : "", target, file.c_str());
		if (FILE* const wanted = fopen((base + ".hlsl").c_str(), "wb"))
		{
			fwrite(text.data(), 1, text.size(), wanted);
			fclose(wanted);
		}
		if (errors)
		{
			static const char kMessage[] = "not available";
			*errors = new Blob(kMessage, sizeof(kMessage));
		}
		return i32(E_FAIL);
	}

	const Export shaders[] = {{"D3DCompile", (void*)&CompileShader}};
	EXPORTS(shaders);
} // namespace
