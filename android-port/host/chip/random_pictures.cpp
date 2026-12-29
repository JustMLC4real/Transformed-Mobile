#include "random_pictures.h"
#include "guest.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <random>
#include <string>

namespace chip
{
	namespace
	{
		const int kPictures = 40; // each time; the next time others
		const int kSteps = 12;    // in a picture
		const int kTimesWrong = 3;

		// Colours of only 0 and 1, and blending that keeps them so: nothing is rounded.
		enum class Blend
		{
			kNone,
			kAdd,
			kKeep, // what is there stays
			kMultiply,
			kCount
		};

		// Direct3D's states of a step.
		struct States
		{
			Program program = Program::kPlain;
			int colour = 7; // a bit each for red, green and blue
			DWORD colourMask = 0xf;
			Blend blend = Blend::kNone;
			bool isDepthTested = true, isDepthWritten = true;
			DWORD depthFunction = D3DCMP_LESSEQUAL;
			DWORD cull = D3DCULL_CCW;
			bool hasStencil = false;
			DWORD stencilFunction = D3DCMP_ALWAYS, stencilNumber = 1, stencilMask = 0xff, stencilWriteMask = 0xff;
			DWORD ifFailed = D3DSTENCILOP_KEEP, ifDepthFailed = D3DSTENCILOP_KEEP, ifPassed = D3DSTENCILOP_REPLACE;
		};

		struct Step
		{
			States states;
			int left, top, right, bottom; // in cells
			float depth;
			bool isTurned;      // seen from behind
			bool isAfterOther;  // something else is painted elsewhere first
			bool clearsStencil; // of the quad's place, first
		};

		using Picture = std::vector<Step>;

		class Dice
		{
		public:
			explicit Dice(unsigned seed) : m_random(seed) {}

			int Below(int count) { return int(m_random() % unsigned(count)); }

			bool Percent(int percent) { return Below(100) < percent; }

			template <class Value, size_t kCount>
			Value From(const Value (&values)[kCount])
			{
				return values[Below(kCount)];
			}

		private:
			std::mt19937 m_random;
		};

		// The most is as it was in the step before: a state that stays while the program changes is what goes wrong
		// most.
		void ChangeSome(States& states, Dice& dice)
		{
			const DWORD kFunctions[] = {
				D3DCMP_LESS, D3DCMP_LESSEQUAL, D3DCMP_GREATER, D3DCMP_GREATEREQUAL, D3DCMP_ALWAYS};
			const DWORD kStencilFunctions[] = {
				D3DCMP_EQUAL, D3DCMP_NOTEQUAL, D3DCMP_LESSEQUAL, D3DCMP_GREATER, D3DCMP_ALWAYS};
			const DWORD kOperations[] = {D3DSTENCILOP_KEEP, D3DSTENCILOP_ZERO, D3DSTENCILOP_REPLACE,
				D3DSTENCILOP_INCRSAT, D3DSTENCILOP_DECRSAT, D3DSTENCILOP_INVERT, D3DSTENCILOP_INCR, D3DSTENCILOP_DECR};
			const DWORD kMasks[] = {0xff, 0xff, 1, 2, 0};
			const DWORD kColourMasks[] = {
				0xf, 0xf, 0, D3DCOLORWRITEENABLE_RED, D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE};
			const Program kPrograms[] = {Program::kPlain, Program::kPlainToo, Program::kCutOut};
			const int kOften = 45, kSometimes = 22;
			states.program = dice.From(kPrograms);
			states.colour = 1 + dice.Below(7);
			const auto change = [&](int percent, auto& state, const auto& values)
			{
				if (dice.Percent(percent))
				{
					state = dice.From(values);
				}
			};
			const bool kEither[] = {false, true}, kMostlyOn[] = {true, true, false};
			const DWORD kCulls[] = {D3DCULL_NONE, D3DCULL_CW, D3DCULL_CCW};
			change(kSometimes, states.colourMask, kColourMasks);
			change(kSometimes, states.isDepthTested, kMostlyOn);
			change(kOften, states.isDepthWritten, kEither);
			change(kOften, states.depthFunction, kFunctions);
			change(kSometimes, states.cull, kCulls);
			change(kOften, states.hasStencil, kEither);
			change(kOften, states.stencilFunction, kStencilFunctions);
			change(kSometimes, states.stencilMask, kMasks);
			change(kSometimes, states.stencilWriteMask, kMasks);
			change(kSometimes, states.ifFailed, kOperations);
			change(kSometimes, states.ifDepthFailed, kOperations);
			change(kOften, states.ifPassed, kOperations);
			if (dice.Percent(kSometimes))
			{
				states.stencilNumber = DWORD(dice.Below(4));
			}
			if (dice.Percent(kSometimes))
			{
				states.blend = Blend(dice.Below(int(Blend::kCount)));
			}
		}

		Picture MakePicture(unsigned number)
		{
			const int kDepths = 8;
			Dice dice(number);
			Picture picture;
			States states;
			for (int i = 0; i < kSteps; ++i)
			{
				ChangeSome(states, dice);
				Step step;
				step.states = states;
				step.left = dice.Below(kCellsAcross);
				step.top = dice.Below(kCellsAcross);
				step.right = step.left + 1 + dice.Below(kCellsAcross - step.left);
				step.bottom = step.top + 1 + dice.Below(kCellsAcross - step.top);
				if (dice.Percent(30))
				{
					step.left = step.top = 0;
					step.right = step.bottom = kCellsAcross;
				}
				step.depth = .1f * float(1 + dice.Below(kDepths)) + .002f * float(i); // (never twice the same)
				step.isTurned = dice.Percent(25);
				step.isAfterOther = dice.Percent(10);
				step.clearsStencil = dice.Percent(8);
				picture.push_back(step);
			}
			return picture;
		}

		// ---- what must come out

		struct Point
		{
			int colour = 0;
			float depth = 1;
			DWORD stencil = 0;
		};

		template <class Value>
		bool Compare(DWORD function, Value one, Value other)
		{
			switch (function)
			{
			case D3DCMP_LESS:
				return one < other;
			case D3DCMP_LESSEQUAL:
				return one <= other;
			case D3DCMP_GREATER:
				return one > other;
			case D3DCMP_GREATEREQUAL:
				return one >= other;
			case D3DCMP_EQUAL:
				return one == other;
			case D3DCMP_NOTEQUAL:
				return one != other;
			default:
				return true;
			}
		}

		DWORD Operate(DWORD operation, DWORD stencil, DWORD number)
		{
			switch (operation)
			{
			case D3DSTENCILOP_ZERO:
				return 0;
			case D3DSTENCILOP_REPLACE:
				return number;
			case D3DSTENCILOP_INCRSAT:
				return std::min<DWORD>(stencil + 1, 0xff);
			case D3DSTENCILOP_DECRSAT:
				return stencil ? stencil - 1 : 0;
			case D3DSTENCILOP_INVERT:
				return ~stencil & 0xff;
			case D3DSTENCILOP_INCR:
				return (stencil + 1) & 0xff;
			case D3DSTENCILOP_DECR:
				return (stencil - 1) & 0xff;
			default:
				return stencil;
			}
		}

		void PaintPoint(Point& point, const Step& step)
		{
			const States& states = step.states;
			const auto operate = [&](DWORD operation)
			{
				const DWORD made = Operate(operation, point.stencil, states.stencilNumber);
				point.stencil = (point.stencil & ~states.stencilWriteMask) | (made & states.stencilWriteMask);
			};
			if (states.hasStencil && !Compare(states.stencilFunction, states.stencilNumber & states.stencilMask,
										 point.stencil & states.stencilMask))
			{
				operate(states.ifFailed);
				return;
			}
			if (states.isDepthTested && !Compare(states.depthFunction, step.depth, point.depth))
			{
				if (states.hasStencil)
				{
					operate(states.ifDepthFailed);
				}
				return;
			}
			if (states.hasStencil)
			{
				operate(states.ifPassed);
			}
			if (states.isDepthTested && states.isDepthWritten)
			{
				point.depth = step.depth;
			}
			int colour = states.colour;
			switch (states.blend)
			{
			case Blend::kAdd:
				colour |= point.colour;
				break;
			case Blend::kKeep:
				colour = point.colour;
				break;
			case Blend::kMultiply:
				colour &= point.colour;
				break;
			default:
				break;
			}
			const int mask = int(states.colourMask) & 7;
			point.colour = (point.colour & ~mask) | (colour & mask);
		}

		Colour ColourOfBits(int bits)
		{
			return {float(bits & 1), float(bits >> 1 & 1), float(bits >> 2 & 1)};
		}

		void WorkOut(const Picture& picture, Painter::Seen& expected)
		{
			Point points[kCells][2]; // of each cell the left and the right half
			for (const Step& step : picture)
			{
				const States& states = step.states;
				const bool isSeen = states.cull == D3DCULL_NONE || (states.cull == D3DCULL_CW) == step.isTurned;
				for (int y = step.top; y < step.bottom; ++y)
				{
					for (int x = step.left; x < step.right; ++x)
					{
						for (int half = 0; half < 2; ++half)
						{
							Point& point = points[y * kCellsAcross + x][half];
							point.stencil = step.clearsStencil ? 0 : point.stencil;
							const bool isHole = states.program == Program::kCutOut && half == 1;
							if (isSeen && !isHole)
							{
								PaintPoint(point, step);
							}
						}
					}
				}
			}
			for (int cell = 0; cell < kCells; ++cell)
			{
				expected.left[cell] = ColourOfBits(points[cell][0].colour);
				expected.right[cell] = ColourOfBits(points[cell][1].colour);
			}
		}

		// ---- painting it

		void Paint(Painter& painter, const Picture& picture)
		{
			painter.Begin();
			for (const Step& step : picture)
			{
				const States& states = step.states;
				if (step.isAfterOther)
				{
					painter.PaintElsewhere();
					painter.Set(D3DRS_COLORWRITEENABLE, 0xf);
					painter.Use(Program::kPlain);
					painter.Rect(0, 0, kCellsAcross, kCellsAcross, .5f, false);
					painter.GoOn();
				}
				if (step.clearsStencil)
				{
					painter.ClearStencil(step.left, step.top, step.right, step.bottom);
				}
				painter.Set(D3DRS_COLORWRITEENABLE, states.colourMask);
				painter.Set(D3DRS_ALPHABLENDENABLE, states.blend != Blend::kNone);
				painter.Set(D3DRS_SRCBLEND, states.blend == Blend::kKeep       ? D3DBLEND_ZERO
											: states.blend == Blend::kMultiply ? D3DBLEND_DESTCOLOR
																			   : D3DBLEND_ONE);
				painter.Set(D3DRS_DESTBLEND, states.blend == Blend::kMultiply ? D3DBLEND_ZERO : D3DBLEND_ONE);
				painter.Set(D3DRS_ZENABLE, states.isDepthTested ? D3DZB_TRUE : D3DZB_FALSE);
				painter.Set(D3DRS_ZWRITEENABLE, states.isDepthWritten);
				painter.Set(D3DRS_ZFUNC, states.depthFunction);
				painter.Set(D3DRS_CULLMODE, states.cull);
				painter.Set(D3DRS_STENCILENABLE, states.hasStencil);
				painter.Set(D3DRS_STENCILFUNC, states.stencilFunction);
				painter.Set(D3DRS_STENCILREF, states.stencilNumber);
				painter.Set(D3DRS_STENCILMASK, states.stencilMask);
				painter.Set(D3DRS_STENCILWRITEMASK, states.stencilWriteMask);
				painter.Set(D3DRS_STENCILFAIL, states.ifFailed);
				painter.Set(D3DRS_STENCILZFAIL, states.ifDepthFailed);
				painter.Set(D3DRS_STENCILPASS, states.ifPassed);
				painter.Use(states.program);
				painter.Use(ColourOfBits(states.colour), states.program == Program::kCutOut ? .5f : 0);
				painter.Rect(step.left, step.top, step.right, step.bottom, step.depth, step.isTurned);
			}
		}

		bool ComesOutWrong(Painter& painter, const Picture& picture)
		{
			Painter::Seen expected, seen;
			WorkOut(picture, expected);
			Paint(painter, picture);
			if (!painter.Read(seen))
			{
				return true;
			}
			for (int cell = 0; cell < kCells; ++cell)
			{
				if (!IsNear(seen.left[cell], expected.left[cell]) || !IsNear(seen.right[cell], expected.right[cell]))
				{
					return true;
				}
			}
			return false;
		}

		// Leaves out each step that it goes wrong without, too.
		Picture Shorten(Painter& painter, Picture picture)
		{
			for (size_t i = picture.size(); i-- > 0;)
			{
				Picture shorter = picture;
				shorter.erase(shorter.begin() + long(i));
				if (ComesOutWrong(painter, shorter))
				{
					picture = shorter;
				}
			}
			return picture;
		}

		void Tell(unsigned number, const Picture& picture)
		{
			Log("the chip test: random picture %u is wrong, with these steps:", number);
			for (const Step& step : picture)
			{
				const States& s = step.states;
				Log("  program %d colour %d mask %x blend %d, depth %.3f test %d write %d by %u, cull %u turned %d, "
					"stencil %d by %u number %u masks %x %x then %u %u %u%s%s",
					int(s.program), s.colour, unsigned(s.colourMask), int(s.blend), step.depth, s.isDepthTested,
					s.isDepthWritten, unsigned(s.depthFunction), unsigned(s.cull), step.isTurned, s.hasStencil,
					unsigned(s.stencilFunction), unsigned(s.stencilNumber), unsigned(s.stencilMask),
					unsigned(s.stencilWriteMask), unsigned(s.ifFailed), unsigned(s.ifDepthFailed), unsigned(s.ifPassed),
					step.isAfterOther ? ", after another picture" : "", step.clearsStencil ? ", stencil cleared" : "");
			}
		}
	} // namespace

	int RandomPictures(Painter& painter)
	{
		static unsigned s_number;
		static bool s_isTold;
		int wrong = 0;
		for (int i = 0; i < kPictures; ++i)
		{
			const unsigned number = ++s_number;
			const Picture picture = MakePicture(number);
			int times = 0;
			while (times < kTimesWrong && ComesOutWrong(painter, picture))
			{
				++times;
			}
			if (times && times < kTimesWrong)
			{
				Log("the chip test: random picture %u was wrong, and then right", number);
			}
			if (times < kTimesWrong)
			{
				continue;
			}
			++wrong;
			if (!s_isTold)
			{
				s_isTold = true;
				Tell(number, Shorten(painter, picture));
			}
		}
		return wrong;
	}
} // namespace chip
