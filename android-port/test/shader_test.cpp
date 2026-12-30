// Translates every shader in a folder (*.sm3_dxbc) as the game's Vulkan part does, and writes the SPIR-V beside it for
// shader_test.py to check.
#include "shader/translate.h"
#include <cstdio>
#include <dirent.h>
#include <string>
#include <chrono>

static std::vector<uint32_t> ReadWords(const std::string& path)
{
	std::vector<uint32_t> words;
	if (FILE* const file = fopen(path.c_str(), "rb"))
	{
		uint32_t word;
		while (fread(&word, sizeof(word), 1, file) == 1)
		{
			words.push_back(word);
		}
		fclose(file);
	}
	return words;
}

static void Write(const std::string& path, const std::vector<uint32_t>& words)
{
	if (FILE* const file = fopen(path.c_str(), "wb"))
	{
		fwrite(words.data(), sizeof(words[0]), words.size(), file);
		fclose(file);
	}
}

// The ways to make a pixel shader that are tried. A vertex shader has only the first.
enum Way
{
	kPlain,
	kAlphaTest,
	kCompared, // with textures that are compared with or give four texels, for a driver that can't demote
	kDepthOfHoles,
	kBlendsTwo,
	kWays
};

static bool IsTried(int way, const shader::Program& program)
{
	bool hasTwo = false;
	for (const shader::Instruction& instruction : program.instructions)
	{
		hasTwo |= instruction.hasTarget && instruction.target.file == shader::File::kPixelOut &&
				  instruction.target.index == 1;
	}
	return way == kPlain || (program.stage == shader::Stage::kPixel && (way != kBlendsTwo || hasTwo));
}

static shader::Variant VariantOf(int way, const shader::Program& program)
{
	shader::Variant variant;
	const int kGreaterEqual = 7;
	variant.alphaTest = way == kPlain || way == kBlendsTwo ? 0 : kGreaterEqual;
	variant.roundsAlpha = way == kAlphaTest;
	variant.blendsTwo = way == kBlendsTwo;
	for (int i = 0; way == kCompared && i < shader::kSamplers; ++i)
	{
		variant.compared |= (program.samplers[i] == shader::TextureKind::k2D && i % 2) << i;
		variant.fours |= (program.samplers[i] == shader::TextureKind::k2D && !(i % 2)) << i;
	}
	variant.absent = way == kCompared ? 2 : 0;
	return variant;
}

int main(int, char** arguments)
{
	const std::string folder = arguments[1], out = arguments[2];
	DIR* const directory = opendir(folder.c_str());
	int shaders = 0, wrong = 0;
	size_t made = 0;
	double milliseconds = 0;
	size_t words = 0;
	while (const dirent* const entry = readdir(directory))
	{
		const std::string name = entry->d_name;
		if (name.size() < 9 || name.substr(name.size() - 9) != ".sm3_dxbc")
		{
			continue;
		}
		const std::vector<uint32_t> source = ReadWords(folder + "/" + name);
		++shaders;
		for (int way = 0; way < kWays; ++way)
		{
			const auto start = std::chrono::steady_clock::now();
			shader::Program program;
			std::string error;
			shader::Shader result;
			if (shader::Parse(source.data(), source.size(), program, error))
			{
				if (!IsTried(way, program))
				{
					continue;
				}
				shader::KeepPreciseWhereItShows(program);
				const shader::Settings settings = {way != kCompared, way == kDepthOfHoles};
				result = shader::Translate(program, VariantOf(way, program), settings, error);
			}
			milliseconds += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			if (result.code.empty())
			{
				printf("%s: %s\n", name.c_str(), error.c_str());
				++wrong;
				break;
			}
			++made;
			words += result.code.size();
			const char* const kind = program.stage == shader::Stage::kPixel ? "frag" : "vert";
			Write(out + "/" + name.substr(0, name.size() - 9) + "-" + std::to_string(way) + "." + kind + ".spv",
				result.code);
		}
	}
	printf("%d shaders, %d not translated, %.3f ms and %zu words each\n", shaders, wrong, milliseconds / made,
		words / made);
	return wrong != 0;
}
