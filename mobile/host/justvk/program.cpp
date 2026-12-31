#include "program.h"
#include "sum.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <unordered_map>

namespace justvk
{
	namespace
	{
		std::vector<std::unique_ptr<Program>> s_programs;
		std::unordered_map<u64, Program*> s_bySum;
	} // namespace

	// For testing: adds each of the game's shaders to the file SASRT_KEEPSHADERS, as the number of its words and those
	// (test/ios/metal_shader_test.py).
	static void KeepWords(const u32* words, size_t count)
	{
		static const char* const s_path = getenv("SASRT_KEEPSHADERS");
		if (FILE* const file = s_path ? fopen(s_path, "ab") : nullptr)
		{
			const u32 size = u32(count);
			fwrite(&size, sizeof(size), 1, file);
			fwrite(words, sizeof(u32), count, file);
			fclose(file);
		}
	}

	Program::Program(const u32* words, size_t count, u64 sum)
		: number(u32(s_programs.size())), m_words(words, words + count), m_sum(sum)
	{
		KeepWords(words, count);
		shader::Program program;
		std::string error;
		m_isGood = shader::Parse(words, count, program, error);
		if (!m_isGood)
		{
			Log("NOT AVAILABLE: shader %016llx: %s", (unsigned long long)sum, error.c_str());
			return;
		}
		m_kinds = program.samplers;
		m_places = shader::PlacesOf(program);
		for (int i = 0; i < shader::kSamplers; ++i)
		{
			m_samplers |= u16(program.samplers[i] != shader::TextureKind::kNone) << i;
		}
		m_constants = shader::ConstantsOf(program);
		m_isEmpty = program.instructions.empty();
		for (const shader::Instruction& instruction : program.instructions)
		{
			if (instruction.hasTarget && instruction.target.file == shader::File::kPixelOut)
			{
				m_outputs |= 1 << instruction.target.index;
			}
			m_changesShape |= instruction.op == shader::Op::kTexKill ||
							  (instruction.hasTarget && instruction.target.file == shader::File::kDepthOut);
		}
		for (const shader::Declaration& declaration : program.declarations)
		{
			if (program.stage == shader::Stage::kVertex && declaration.file == shader::File::kInput)
			{
				m_inputs.push_back(declaration.semantic);
			}
		}
	}

	shader::Program Program::Parsed() const
	{
		shader::Program program;
		std::string error;
		shader::Parse(m_words.data(), m_words.size(), program, error);
		return program;
	}

	Program* FindProgram(const u32* words)
	{
		const size_t count = shader::CountWords(words);
		const u64 sum = SumOf(words, count * sizeof(u32));
		Program*& program = s_bySum[sum];
		if (!program)
		{
			s_programs.push_back(std::make_unique<Program>(words, count, sum));
			program = s_programs.back().get();
			if (program->IsGood())
			{
				MakeAwaited(*program);
			}
		}
		return program->IsGood() ? program : nullptr;
	}

	Program* KnownProgram(u64 sum)
	{
		const auto found = s_bySum.find(sum);
		return found != s_bySum.end() && found->second && found->second->IsGood() ? found->second : nullptr;
	}

	const Program& NoPixels()
	{
		static const u32 kWords[] = {0xFFFF0300, 0x0000FFFF}; // (a pixel shader of model 3 that ends at once)
		static const Program* const s_program = FindProgram(kWords);
		return *s_program;
	}

	// ---- vertices

	static std::vector<VertexLayout> s_layouts;

	u16 NumberOf(const VertexLayout& layout)
	{
		const auto found = std::find(s_layouts.begin(), s_layouts.end(), layout);
		const u16 number = u16(found - s_layouts.begin());
		if (found == s_layouts.end())
		{
			s_layouts.push_back(layout);
		}
		return number;
	}

	const VertexLayout& LayoutOf(u16 number)
	{
		return s_layouts[number];
	}
} // namespace justvk
