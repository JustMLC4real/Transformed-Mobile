#include "holes.h"
#include "bounds.h"
#include <algorithm>
#include <unordered_map>

namespace justmtl
{
	namespace
	{
		constexpr Range kFraction = {0, 1};
		constexpr int kAlpha = 3; // the fourth part

		Range NotBelow(int least)
		{
			return {float(least) / 255, 1};
		}

		bool IsAnything(const Range& range)
		{
			return range.low < 0;
		}

		// Of one part of a texture that the game has in this format.
		Range RangeOf(D3DFORMAT format)
		{
			switch (format)
			{
			case D3DFMT_V8U8:
			case D3DFMT_Q8W8V8U8:
			case D3DFMT_V16U16:
			case D3DFMT_Q16W16V16U16:
				return {-1, 1};
			case D3DFMT_R16F:
			case D3DFMT_G16R16F:
			case D3DFMT_A16B16G16R16F:
			case D3DFMT_R32F:
			case D3DFMT_G32R32F:
			case D3DFMT_A32B32G32R32F:
				return {};
			default:
				return kFraction;
			}
		}

		Range RangeOf(D3DDECLTYPE type)
		{
			switch (type)
			{
			case D3DDECLTYPE_D3DCOLOR:
			case D3DDECLTYPE_UBYTE4N:
			case D3DDECLTYPE_USHORT2N:
			case D3DDECLTYPE_USHORT4N:
				return kFraction;
			default:
				return {};
			}
		}

		// ---- what comes out of the vertex shader

		class VertexSide final : public Surroundings
		{
		public:
			// isSolid: as if all of the colours were.
			VertexSide(const State& state, const Program& program, const VertexChoice* vertices, bool isSolid)
				: m_state(state), m_program(program), m_layout(LayoutOf(state.declaration->layout)), m_vertices(vertices),
				  m_isSolid(isSolid)
			{
			}

			float ConstantOf(int number, int part) const override
			{
				return m_state.vertexConstants.values[number][part];
			}

			Range InputOf(int number, int part) const override
			{
				const std::vector<shader::Semantic>& inputs = m_program.Inputs();
				const auto found = std::find_if(m_layout.begin(), m_layout.end(),
					[&](const VertexPart& vertexPart) { return vertexPart.semantic == inputs[size_t(number)]; });
				if (found == m_layout.end())
				{
					return {0, 0};
				}
				const bool isColour = found->type == D3DDECLTYPE_D3DCOLOR || found->type == D3DDECLTYPE_UBYTE4N;
				if (isColour && part == kAlpha && m_vertices)
				{
					return m_isSolid ? Range{1, 1} : NotBelow(LeastAlphaOf(m_state, found->stream, found->offset, *m_vertices));
				}
				return RangeOf(D3DDECLTYPE(found->type));
			}

			Range TextureOf(int, int) const override { return {}; }

		private:
			const State& m_state;
			const Program& m_program;
			const VertexLayout& m_layout;
			const VertexChoice* const m_vertices;
			const bool m_isSolid;
		};

		// The registers that come into a vertex shader, by their place in the order in which it declares them (Program::Inputs).
		void NumberAsDeclared(const shader::Program& program, Formula& formula)
		{
			for (Formula::Step& step : formula.steps)
			{
				if (step.kind != Formula::Kind::kInput)
				{
					continue;
				}
				u16 number = 0;
				bool isFound = false;
				for (const shader::Declaration& declaration : program.declarations)
				{
					if (declaration.file == shader::File::kInput && !isFound)
					{
						isFound = declaration.index == step.index;
						number += !isFound;
					}
				}
				step.index = number;
				step.kind = isFound ? step.kind : Formula::Kind::kAnything;
			}
		}

		// How a vertex shader makes a part of what goes to the pixels in this place (shader::PlaceOf).
		const Formula& FormulaOf(const Program& program, int place, int part)
		{
			static std::unordered_map<u64, Formula> s_formulas;
			const auto [found, isNew] = s_formulas.try_emplace(u64(program.number) << 32 | u64(place) << 2 | u64(part));
			if (isNew)
			{
				const shader::Program parsed = program.Parsed();
				for (const shader::Declaration& declaration : parsed.declarations)
				{
					if (declaration.file == shader::File::kOutput && shader::PlaceOf(declaration.semantic) == place)
					{
						found->second = Giving(parsed, declaration.index, part);
						NumberAsDeclared(parsed, found->second);
					}
				}
			}
			return found->second;
		}

		// ---- the pixel shader

		struct PixelFormulas
		{
			std::vector<Formula> leavingOut;
			bool canTell = false;
			std::array<int, 16> places; // by the register: where its value comes from
		};

		const PixelFormulas& FormulasOf(const Program& program)
		{
			static std::unordered_map<const Program*, PixelFormulas> s_formulas;
			const auto [found, isNew] = s_formulas.try_emplace(&program);
			PixelFormulas& formulas = found->second;
			if (isNew)
			{
				const shader::Program parsed = program.Parsed();
				formulas.leavingOut = LeavingOut(parsed, formulas.canTell);
				formulas.places.fill(-1);
				for (const shader::Declaration& declaration : parsed.declarations)
				{
					if (declaration.file == shader::File::kInput && declaration.index < formulas.places.size())
					{
						formulas.places[declaration.index] = shader::PlaceOf(declaration.semantic);
					}
				}
			}
			return formulas;
		}

		class PixelSide final : public Surroundings
		{
		public:
			PixelSide(const State& state, const Program& vertex, const PixelFormulas& formulas, const VertexSide& vertexSide)
				: m_state(state), m_vertex(vertex), m_formulas(formulas), m_vertexSide(vertexSide)
			{
			}

			float ConstantOf(int number, int part) const override { return m_state.pixelConstants.values[number][part]; }

			// (between the corners of a triangle it can't be more or less than at them)
			Range InputOf(int number, int part) const override
			{
				const int place = size_t(number) < m_formulas.places.size() ? m_formulas.places[size_t(number)] : -1;
				return place < 0 ? Range{} : FormulaOf(m_vertex, place, part).Of(m_vertexSide);
			}

			Range TextureOf(int sampler, int part) const override
			{
				const State::Texture& texture = m_state.textures[size_t(sampler)];
				const Picture* const picture = texture.store ? texture.store->GetPicture() : nullptr;
				if (!picture)
				{
					return kFraction;
				}
				const Format& format = texture.store->GetFormat();
				return part == kAlpha && !texture.isFour && !format.isDepth && !IsAnything(RangeOf(format.name))
						   ? NotBelow(picture->leastAlpha)
						   : RangeOf(format.name);
			}

		private:
			const State& m_state;
			const Program& m_vertex;
			const PixelFormulas& m_formulas;
			const VertexSide& m_vertexSide;
		};
	} // namespace

	bool IsWhole(const State& state, const Program& vertex, const Program& pixel, const VertexChoice* vertices)
	{
		const PixelFormulas& formulas = FormulasOf(pixel);
		if (!formulas.canTell)
		{
			return false;
		}
		const auto isSure = [&](bool isSolid)
		{
			const VertexSide vertexSide(state, vertex, vertices, isSolid);
			const PixelSide side(state, vertex, formulas, vertexSide);
			return std::all_of(formulas.leavingOut.begin(), formulas.leavingOut.end(),
				[&](const Formula& formula) { return formula.Of(side).low >= 0; });
		};
		// (looking at the vertices takes longer: only when it depends on them)
		return isSure(true) && isSure(false);
	}
} // namespace justmtl
