#include "painter.h"
#include "burst.h"
#include "device9.h"
#include "holes.h"
#include "measure.h"
#include "own_pixel.h"
#include "pass_times.h"
#include "quads.h"
#include "screen.h"
#include "sum.h"
#include "ways.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace justmtl
{
	namespace
	{
		constexpr u32 kFrequencyCount = 0x3FFFFFFF; // the rest of the bits says what kind it is
#if TARGET_OS_OSX
		constexpr u32 kConstantsAlignment = 256;
#else
		constexpr u32 kConstantsAlignment = 16;
#endif

		float FloatOf(DWORD bits)
		{
			float value;
			memcpy(&value, &bits, sizeof(value));
			return value;
		}

		u32 VerticesOf(D3DPRIMITIVETYPE kind, u32 count)
		{
			switch (kind)
			{
			case D3DPT_POINTLIST:
				return count;
			case D3DPT_LINELIST:
				return count * 2;
			case D3DPT_LINESTRIP:
				return count + 1;
			case D3DPT_TRIANGLELIST:
				return count * 3;
			default: // a strip or a fan
				return count + 2;
			}
		}

		MTLPrimitiveType TypeOf(D3DPRIMITIVETYPE kind)
		{
			switch (kind)
			{
			case D3DPT_POINTLIST:
				return MTLPrimitiveTypePoint;
			case D3DPT_LINELIST:
				return MTLPrimitiveTypeLine;
			case D3DPT_LINESTRIP:
				return MTLPrimitiveTypeLineStrip;
			case D3DPT_TRIANGLESTRIP:
				return MTLPrimitiveTypeTriangleStrip;
			default:
				return MTLPrimitiveTypeTriangle;
			}
		}

		D3DRENDERSTATETYPE WritesOf(u32 colour)
		{
			static const D3DRENDERSTATETYPE kStates[] = {
				D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3};
			return kStates[colour];
		}

		struct Area
		{
			i32 left, top, right, bottom;

			bool IsEmpty() const { return left >= right || top >= bottom; }

			// What is in both.
			Area Within(const Area& other) const
			{
				return {std::max(left, other.left), std::max(top, other.top), std::min(right, other.right),
					std::min(bottom, other.bottom)};
			}

			MTLScissorRect Rect() const { return {NSUInteger(left), NSUInteger(top), NSUInteger(right - left), NSUInteger(bottom - top)}; }
		};

		bool IsFloat(MTLPixelFormat format)
		{
			return format == MTLPixelFormatRGBA16Float || format == MTLPixelFormatRGBA32Float;
		}

		MTLClearColor ColourOf(D3DCOLOR colour)
		{
			return MTLClearColorMake((colour >> 16 & 0xFF) / 255.0, (colour >> 8 & 0xFF) / 255.0, (colour & 0xFF) / 255.0,
				(colour >> 24) / 255.0);
		}

		// Whether it is another value than Metal knows; it is taken to be told then.
		template <class Value>
		bool IsNews(std::optional<Value>& told, const Value& value)
		{
			if (told == value)
			{
				return false;
			}
			told = value;
			return true;
		}

		void TellOnce(bool& isTold, const char* what)
		{
			if (!isTold)
			{
				isTold = true;
				Log("%s", what);
			}
		}

		// SASRT_LISTPASSES=1: the steps of one frame in so many go to the log.
		bool IsListing()
		{
			constexpr u32 kFrames = 300;
			static const bool s_isWanted = getenv("SASRT_LISTPASSES");
			return s_isWanted && g_work.FramesShown() % kFrames == 0;
		}
	} // namespace

	// ---- into which pictures is drawn

	Painter::Target Painter::TargetOf(const Surface9* surface, bool isSrgb)
	{
		if (!surface || !surface->GetPicture())
		{
			return {};
		}
		return {
			surface->GetPicture(), surface->Level(), surface->Layer(), isSrgb && surface->GetPicture()->CanBeSrgb()};
	}

	bool Painter::IsOnlyDepth() const
	{
		const Picture* const depth = m_state.depth ? m_state.depth->GetPicture() : nullptr;
		if (!depth || std::find(m_mixed.begin(), m_mixed.end(), depth) != m_mixed.end())
		{
			return false;
		}
		for (u32 i = 0; i < kColours; ++i)
		{
			if (m_state.targets[i] && m_state.render[WritesOf(i)])
			{
				return false;
			}
		}
		return true;
	}

	Painter::Targets Painter::WantedTargets() const
	{
		Targets targets;
		targets.width = targets.height = UINT32_MAX;
		const auto fit = [&](const Surface9* surface)
		{
			const Extent extent = surface->GetExtent();
			targets.width = std::min(targets.width, extent.width);
			targets.height = std::min(targets.height, extent.height);
		};
		if (m_state.depth)
		{
			fit(m_state.depth.Get());
		}
		for (u32 i = 0; i < kColours && !IsOnlyDepth(); ++i)
		{
			if (const Surface9* const surface = m_state.targets[i].Get())
			{
				targets.colours[i] = TargetOf(surface, m_state.render[D3DRS_SRGBWRITEENABLE]);
				fit(surface);
			}
		}
		return targets;
	}

	void Painter::UseTargets()
	{
		TakeNews();
		Screen& screen = g_device9->GetScreen();
		if (std::any_of(m_state.targets.begin(), m_state.targets.end(),
				[&](const Held<Surface9>& target) { return target && target.Get() == screen.GetPicture(); }))
		{
			screen.BeforeDrawing(m_state.render[D3DRS_SRGBWRITEENABLE]);
			TakeNews();
		}
		m_state.changes &= ~kTargetsChanged;
		Targets wanted = WantedTargets();
		const auto isSame = [&]
		{
			return m_commands && wanted.colours == m_targets.colours && wanted.width == m_targets.width &&
				   wanted.height == m_targets.height;
		};
		if (isSame())
		{
			m_state.changes |= kPipelineChanged; // (the game may have set another depth)
			return;
		}
		const Target depth = OwnDepth();
		if (m_commands && m_passDraws && depth.picture && (!m_targets.depth.picture || depth == m_targets.depth))
		{
			const auto hasColours = [](const Targets& targets)
			{
				return std::any_of(targets.colours.begin(), targets.colours.end(),
					[](const Target& target) { return target.picture != nullptr; });
			};
			if (hasColours(m_targets) != hasColours(wanted))
			{
				// Both in one step: cutting it in two would cost more than it saves. From now on they stay together.
				m_mixed.push_back(depth.picture);
				wanted = WantedTargets();
				if (isSame())
				{
					m_state.changes |= kPipelineChanged;
					return;
				}
			}
		}
		EndPass();
		SetTargets(wanted);
	}

	void Painter::SetTargets(const Targets& wanted)
	{
		m_targets = wanted;
		TargetFormats formats = {};
		for (u32 i = 0; i < kColours; ++i)
		{
			if (const Picture* const picture = wanted.colours[i].picture)
			{
				formats.colours[i] = wanted.colours[i].isSrgb ? picture->GetFormat().srgb : picture->GetFormat().plain;
			}
		}
		formats.depth = wanted.depth.picture ? wanted.depth.picture->GetFormat().plain : MTLPixelFormatInvalid;
		formats.stencil = wanted.hasStencil ? MTLPixelFormatStencil8 : MTLPixelFormatInvalid;
		m_formats = NumberOf(formats);
		m_state.changes |= kPipelineChanged | kViewportChanged | kNumbersChanged;
	}

	// ---- the depth of a step

	bool Painter::UsesDepth() const
	{
		const Picture* const depth = OwnDepth().picture;
		const DWORD* const render = m_state.render;
		return depth && ((render[D3DRS_ZENABLE] && (render[D3DRS_ZWRITEENABLE] || render[D3DRS_ZFUNC] != D3DCMP_ALWAYS)) ||
							UsesStencil());
	}

	bool Painter::UsesStencil() const
	{
		const Picture* const depth = OwnDepth().picture;
		const DWORD* const render = m_state.render;
		if (!depth || !depth->GetFormat().hasStencil || !render[D3DRS_STENCILENABLE])
		{
			return false;
		}
		const auto isUsed = [&](D3DRENDERSTATETYPE test, D3DRENDERSTATETYPE fail, D3DRENDERSTATETYPE depthFail,
								D3DRENDERSTATETYPE pass)
		{
			return render[test] != D3DCMP_ALWAYS ||
				   (render[D3DRS_STENCILWRITEMASK] & 0xFF && (render[fail] != D3DSTENCILOP_KEEP ||
																 render[depthFail] != D3DSTENCILOP_KEEP ||
																 render[pass] != D3DSTENCILOP_KEEP));
		};
		return isUsed(D3DRS_STENCILFUNC, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS) ||
			   (render[D3DRS_TWOSIDEDSTENCILMODE] && isUsed(D3DRS_CCW_STENCILFUNC, D3DRS_CCW_STENCILFAIL,
														 D3DRS_CCW_STENCILZFAIL, D3DRS_CCW_STENCILPASS));
	}

	bool Painter::LacksDepth() const
	{
		return (!(m_targets.depth == OwnDepth()) && (g_ways.keepsDepth || UsesDepth())) ||
			   (!m_targets.hasStencil && UsesStencil());
	}

	u64 Painter::StepKey(const Program* pixel) const
	{
		// (not by the pictures: the window has a few, that take turns)
		TargetFormats formats = FormatsOf(m_formats);
		formats.depth = formats.stencil = MTLPixelFormatInvalid;
		return (pixel ? pixel->Sum() : 0) ^ (u64(NumberOf(formats)) << 48 | u64(m_targets.width) << 24 | m_targets.height);
	}

	void Painter::ChooseDepth(const Program& pixel)
	{
		m_stepKey = StepKey(&pixel);
		const bool hasColours = std::any_of(m_targets.colours.begin(), m_targets.colours.end(),
			[](const Target& target) { return target.picture != nullptr; });
		Targets wanted = m_targets;
		wanted.depth = {};
		wanted.hasStencil = false;
		const auto later = m_laterDepths.find(m_stepKey);
		if (g_ways.keepsDepth || !hasColours || UsesDepth())
		{
			wanted.depth = OwnDepth();
			wanted.hasStencil = wanted.depth.picture && wanted.depth.picture->GetFormat().hasStencil &&
								(g_ways.keepsDepth || UsesStencil() ||
									(later != m_laterDepths.end() && later->second.depth == wanted.depth &&
										later->second.hasStencil));
		}
		else if (later != m_laterDepths.end())
		{
			const Target& depth = later->second.depth;
			const Extent extent = depth.picture->GetExtent().At(depth.level);
			if (extent.width >= m_targets.width && extent.height >= m_targets.height && !ReadersOf(pixel, depth.picture))
			{
				wanted.depth = depth;
				wanted.hasStencil = later->second.hasStencil;
			}
		}
		if (!wanted.HasSameDepth(m_targets))
		{
			SetTargets(wanted);
		}
	}

	void Painter::AttachDepth(bool withStencil)
	{
		Targets wanted = m_targets;
		wanted.depth = OwnDepth();
		wanted.hasStencil = wanted.depth.picture && (withStencil || (m_targets.hasStencil && wanted.depth == m_targets.depth));
		if (m_commands && m_passDraws && wanted.depth.picture)
		{
			m_laterDepths[m_stepKey] = {wanted.depth, wanted.hasStencil};
		}
		EndPass();
		SetTargets(wanted);
	}

	// ---- steps

	void Painter::Forget(const Picture& picture)
	{
		const auto isIt = [&](const Target& target)
		{
			return target.picture == &picture;
		};
		if (std::any_of(m_targets.colours.begin(), m_targets.colours.end(), isIt) || isIt(m_targets.depth))
		{
			EndPass();
			m_targets = {};
			m_news |= kTargetsChanged;
		}
		m_mixed.erase(std::remove(m_mixed.begin(), m_mixed.end(), &picture), m_mixed.end());
		for (auto later = m_laterDepths.begin(); later != m_laterDepths.end();)
		{
			later = isIt(later->second.depth) ? m_laterDepths.erase(later) : std::next(later);
		}
		m_clearings.erase(std::remove_if(m_clearings.begin(), m_clearings.end(),
							  [&](const Clearing& clearing) { return clearing.target.picture == &picture; }),
			m_clearings.end());
	}

	void Painter::ForgetBuffer(const BufferStore& buffer)
	{
		for (const Stream& stream : m_state.streams)
		{
			if (static_cast<const BufferStore*>(stream.buffer.Get()) == &buffer)
			{
				m_news |= kStreamsChanged;
			}
		}
	}

	void Painter::BeginPass()
	{
		m_hasReadDepth = m_hasReadAround = m_hasDepthChanged = false;
		MTLRenderPassDescriptor* const step = [MTLRenderPassDescriptor new];
		for (u32 i = 0; i < kColours; ++i)
		{
			const Target& target = m_targets.colours[i];
			if (!target.picture)
			{
				continue;
			}
			const Clearing clearing = TakeClearing(target);
			MTLRenderPassColorAttachmentDescriptor* const colour = step.colorAttachments[i];
			colour.texture = target.picture->TargetView(target.isSrgb);
			colour.level = target.level;
			colour.slice = target.layer;
			colour.loadAction =
				clearing.ofColour || !target.picture->hasContent ? MTLLoadActionClear : MTLLoadActionLoad;
			colour.clearColor = clearing.colour;
			colour.storeAction = MTLStoreActionStore;
			target.picture->lastBatch = g_work.Now();
			target.picture->hasContent = true;
		}
		if (Picture* const picture = m_targets.depth.picture)
		{
			const Clearing clearing = TakeClearing(m_targets.depth);
			const bool isNew = !picture->hasContent;
			m_hasDepthChanged = clearing.ofDepth || isNew;
			m_isDepthRead &= !m_hasDepthChanged;
			step.depthAttachment.texture = picture->Texture();
			step.depthAttachment.level = m_targets.depth.level;
			step.depthAttachment.slice = m_targets.depth.layer;
			step.depthAttachment.loadAction = clearing.ofDepth || isNew ? MTLLoadActionClear : MTLLoadActionLoad;
			step.depthAttachment.clearDepth = clearing.depth;
			step.depthAttachment.storeAction = MTLStoreActionStore;
			if (m_targets.hasStencil)
			{
				step.stencilAttachment.texture = picture->Stencil();
				step.stencilAttachment.level = m_targets.depth.level;
				step.stencilAttachment.slice = m_targets.depth.layer;
				step.stencilAttachment.loadAction =
					clearing.ofStencil || !picture->hasStencilContent ? MTLLoadActionClear : MTLLoadActionLoad;
				step.stencilAttachment.clearStencil = clearing.stencil;
				step.stencilAttachment.storeAction = MTLStoreActionStore;
				picture->hasStencilContent = true;
			}
			else if (clearing.ofStencil)
			{
				NoteClearing({m_targets.depth, false, false, true, {}, 0, clearing.stencil}); // (still to be done)
			}
			picture->lastBatch = g_work.Now();
			picture->hasContent = true;
		}
		step.renderTargetWidth = m_targets.width;
		step.renderTargetHeight = m_targets.height;
		if (!m_queries.empty())
		{
			step.visibilityResultBuffer = PixelCount::Counts();
		}
		m_commands = g_work.BeginStep(step);
		[m_commands setFrontFacingWinding:MTLWindingClockwise];
		m_passDraws = 0;
		m_seeThrough = {};
		// Nothing is set in a new step.
		m_told = {};
		m_pipeline = nil;
		m_constants = {};
		m_textures = {};
		m_samplers = {};
		memset(&m_depthState, 0xFF, sizeof(m_depthState));
		m_state.changes |= kAllChanged & ~kTargetsChanged;
		m_state.vertexConstants.isChanged = m_state.pixelConstants.isChanged = true;
		Count(Counter::kPasses);
		for (Query9* const query : m_queries)
		{
			query->Start(m_commands);
		}
	}

	void Painter::EndPass()
	{
		if (m_commands)
		{
			for (Query9* const query : m_queries)
			{
				query->Stop(m_commands);
			}
			if (m_targets.depth.picture && !m_targets.colours[0].picture)
			{
				burst::NoteShadows(*m_targets.depth.picture, m_passDraws);
			}
			m_commands = nil;
			if (IsListing())
			{
				Log("STEP %s: %u draws, %u blended, %u with holes, %u partial", DescribePass().c_str(), m_passDraws,
					m_seeThrough.blended, m_seeThrough.withHoles, m_seeThrough.partial);
			}
			pass_times::IsWanted() ? g_work.EndStep(DescribePass()) : g_work.EndStep();
		}
	}

	void Painter::CountDraw()
	{
		m_seeThrough.blended += m_pipelineState.isBlended;
		m_seeThrough.withHoles += m_pipelineState.variant.alphaTest || (m_pixel->ChangesShape() && !m_isWhole);
		for (u32 i = 0; i < kColours; ++i)
		{
			if (m_targets.colours[i].picture && m_pipelineState.writes[i] != 15)
			{
				++m_seeThrough.partial;
				return;
			}
		}
	}

	std::string Painter::DescribePass() const
	{
		std::string text = std::to_string(m_targets.width) + "x" + std::to_string(m_targets.height);
		for (const Target& target : m_targets.colours)
		{
			text += target.picture ? " " + std::to_string(int(target.picture->GetFormat().plain)) : "";
		}
		text += m_targets.depth.picture ? m_hasReadDepth ? " reads depth" : " depth" : "";
		text += m_targets.hasStencil ? " stencil" : "";
		char last[40] = "";
		if (m_pixel)
		{
			snprintf(last, sizeof(last), " %07llx", (unsigned long long)(m_pixel->Sum() >> 36));
		}
		return text + last;
	}

	void Painter::TakeNews()
	{
		m_state.changes |= m_news.exchange(0);
	}

	// ---- clearing

	void Painter::NoteClearing(const Clearing& clearing)
	{
		for (Clearing& other : m_clearings)
		{
			if (other.target == clearing.target)
			{
				if (clearing.ofColour)
				{
					other.colour = clearing.colour;
				}
				if (clearing.ofDepth)
				{
					other.depth = clearing.depth;
				}
				if (clearing.ofStencil)
				{
					other.stencil = clearing.stencil;
				}
				other.ofColour |= clearing.ofColour;
				other.ofDepth |= clearing.ofDepth;
				other.ofStencil |= clearing.ofStencil;
				return;
			}
		}
		m_clearings.push_back(clearing);
	}

	Painter::Clearing Painter::TakeClearing(const Target& target)
	{
		// (a step begins with clearing all of a picture, or nothing)
		const Extent extent = target.picture->GetExtent().At(target.level);
		const bool isWhole = extent.width == m_targets.width && extent.height == m_targets.height;
		for (auto clearing = m_clearings.begin(); clearing != m_clearings.end(); ++clearing)
		{
			if (clearing->target == target && isWhole)
			{
				const Clearing taken = *clearing;
				m_clearings.erase(clearing);
				return taken;
			}
			// (the same picture, but another of its levels, or seen in its other format)
			if (clearing->target.picture == target.picture)
			{
				ClearNow(*target.picture);
				break;
			}
		}
		return {target, false, false, false, {}, 0, 0};
	}

	void Painter::ClearNow(Picture& picture)
	{
		for (size_t i = 0; i < m_clearings.size();)
		{
			if (m_clearings[i].target.picture != &picture)
			{
				++i;
				continue;
			}
			const Clearing clearing = m_clearings[i];
			m_clearings.erase(m_clearings.begin() + i);
			ClearAlone(clearing);
		}
	}

	// A step that does nothing else.
	void Painter::ClearAlone(const Clearing& clearing)
	{
		EndPass();
		Picture& picture = *clearing.target.picture;
		MTLRenderPassDescriptor* const step = [MTLRenderPassDescriptor new];
		const auto attach = [&](MTLRenderPassAttachmentDescriptor* attachment, id<MTLTexture> texture)
		{
			attachment.texture = texture;
			attachment.level = clearing.target.level;
			attachment.slice = clearing.target.layer;
			attachment.loadAction = MTLLoadActionClear;
			attachment.storeAction = MTLStoreActionStore;
		};
		if (clearing.ofColour)
		{
			attach(step.colorAttachments[0], picture.TargetView(clearing.target.isSrgb));
			step.colorAttachments[0].clearColor = clearing.colour;
		}
		if (clearing.ofDepth)
		{
			attach(step.depthAttachment, picture.Texture());
			step.depthAttachment.clearDepth = clearing.depth;
		}
		if (clearing.ofStencil)
		{
			attach(step.stencilAttachment, picture.Stencil());
			step.stencilAttachment.clearStencil = clearing.stencil;
			picture.hasStencilContent = true;
		}
		g_work.BeginStep(step);
		g_work.EndStep();
		picture.hasContent |= clearing.ofColour || clearing.ofDepth;
		picture.lastBatch = g_work.Now();
	}

	void Painter::ClearAlone(Picture& picture, u32 level, u32 layer, D3DCOLOR colour)
	{
		ClearNow(picture);
		ClearAlone({{&picture, level, layer, false}, true, false, false, ColourOf(colour), 0, 0});
	}

	void Painter::Clear(u32 count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float depth, DWORD stencil)
	{
		UseTargets();
		if (!m_targets.width || m_targets.width == UINT32_MAX)
		{
			return;
		}
		const Picture* const depthPicture = OwnDepth().picture;
		const bool clearsStencil = flags & D3DCLEAR_STENCIL && depthPicture && depthPicture->GetFormat().hasStencil;
		if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL) && !(m_targets.depth == OwnDepth())) ||
			(clearsStencil && !m_targets.hasStencil))
		{
			AttachDepth(clearsStencil);
		}
		// What of it all there is, and what it is to become.
		std::vector<Clearing> clearings;
		ClearingValues values = {};
		const MTLClearColor wanted = ColourOf(colour);
		for (u32 i = 0; i < kColours && flags & D3DCLEAR_TARGET; ++i)
		{
			if (m_targets.colours[i].picture)
			{
				clearings.push_back({m_targets.colours[i], true, false, false, wanted, 0, 0});
				values.colours |= 1 << i;
			}
		}
		if (m_targets.depth.picture)
		{
			values.clearsDepth = flags & D3DCLEAR_ZBUFFER;
			values.clearsStencil = clearsStencil;
			values.depth = std::clamp(depth, 0.f, 1.f);
			values.stencil = stencil & 0xFF;
			if (values.clearsDepth || values.clearsStencil)
			{
				clearings.push_back({m_targets.depth, false, values.clearsDepth, values.clearsStencil, {}, values.depth,
					values.stencil});
			}
		}
		const float parts4[] = {float(wanted.red), float(wanted.green), float(wanted.blue), float(wanted.alpha)};
		std::copy(parts4, parts4 + 4, values.colour);

		const Area whole = {0, 0, i32(m_targets.width), i32(m_targets.height)};
		const D3DVIEWPORT9& view = m_state.viewport;
		Area area = whole.Within({i32(view.X), i32(view.Y), i32(view.X + view.Width), i32(view.Y + view.Height)});
		if (m_state.render[D3DRS_SCISSORTESTENABLE])
		{
			const RECT& scissor = m_state.scissor;
			area = area.Within({scissor.left, scissor.top, scissor.right, scissor.bottom});
		}
		std::vector<MTLScissorRect> parts;
		for (u32 i = 0; i < std::max(count, 1u); ++i)
		{
			const Area part = count && rects ? area.Within({rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2}) : area;
			if (!part.IsEmpty())
			{
				parts.push_back(part.Rect());
			}
		}
		if (parts.empty() || clearings.empty())
		{
			return;
		}
		const bool isWhole = parts.size() == 1 && parts[0].width == m_targets.width && parts[0].height == m_targets.height &&
							 std::all_of(clearings.begin(), clearings.end(),
								 [&](const Clearing& clearing)
								 {
									 const Extent extent = clearing.target.picture->GetExtent().At(clearing.target.level);
									 return extent.width == m_targets.width && extent.height == m_targets.height;
								 });
		if (isWhole && !(m_commands && m_passDraws))
		{
			EndPass(); // (one in which nothing was drawn)
			for (const Clearing& clearing : clearings)
			{
				NoteClearing(clearing);
			}
			return;
		}
		if (m_commands && values.clearsDepth && (g_ways.cutsAtDepth ? m_hasReadDepth : m_hasReadAround))
		{
			EndPass();
		}
		if (!m_commands)
		{
			m_isDepthRead = false;
			m_stepKey = StepKey(nullptr);
			BeginPass();
		}
		ClearParts(m_commands, FormatsOf(m_formats), values, parts, m_targets.width, m_targets.height);
		m_hasDepthChanged |= values.clearsDepth;
		++m_passDraws;
		m_told = {};
		m_pipeline = nil;
		m_constants = {};
		memset(&m_depthState, 0xFF, sizeof(m_depthState));
		m_state.changes |= kAllChanged & ~kTargetsChanged;
		m_state.vertexConstants.isChanged = m_state.pixelConstants.isChanged = true;
	}

	// ---- filling and copying

	id<MTLBlitCommandEncoder> Painter::CopiesToFill(Picture& picture)
	{
		// What the batch didn't use yet can be filled before it all, without cutting a step in two.
		ClearNow(picture);
		if (picture.lastBatch != g_work.Now())
		{
			return g_work.Before();
		}
		EndPass();
		return g_work.Copies();
	}

	id<MTLBlitCommandEncoder> Painter::CopiesOf(Picture& picture)
	{
		ClearNow(picture);
		EndPass();
		picture.lastBatch = g_work.Now();
		return g_work.Copies();
	}

	// ---- before something is drawn

	u16 Painter::ReadersOf(const Program& pixel, const Picture* depth) const
	{
		u16 readers = 0;
		for (u32 used = depth ? pixel.Samplers() : 0; used; used &= used - 1)
		{
			const u32 sampler = u32(__builtin_ctz(used));
			const PictureStore* const store = m_state.textures[sampler].store;
			readers |= u16(store && store->GetPicture() == depth) << sampler;
		}
		return readers;
	}

	bool Painter::WritesDepth() const
	{
		return m_state.render[D3DRS_ZENABLE] && m_state.render[D3DRS_ZWRITEENABLE] && m_targets.depth == OwnDepth();
	}

	// See SlSceneLazyCopy.cpp in the game: the scene as it is until now is only copied when something reads it.
	void Painter::CopySceneWhenRead(const Program& pixel)
	{
		Surface9* const scene = m_state.targets[0].Get();
		if (g_device9->wasSceneRead || !scene || !scene->GetPicture())
		{
			return;
		}
		const PictureInfo& into = scene->Store().Info();
		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			const State::Texture& texture = m_state.textures[__builtin_ctz(used)];
			const PictureStore* const store = texture.store;
			if (!store || store == &scene->Store() || !(store->Info().usage & D3DUSAGE_RENDERTARGET) ||
				store->Info().kind != Kind::k2D || store->Info().format != into.format ||
				store->Info().extent.width != into.extent.width || store->Info().extent.height != into.extent.height)
			{
				continue;
			}
			g_device9->wasSceneRead = true;
			if (g_device9->sceneWatch == 'L')
			{
				IDirect3DSurface9* level = nullptr;
				static_cast<Texture9*>(texture.texture)->GetSurfaceLevel(0, &level);
				g_device9->StretchRect(scene, nullptr, level, nullptr, D3DTEXF_NONE);
				level->Release();
			}
			return;
		}
	}

	// What the shader reads has to be done: that can't be arranged in the middle of a step.
	void Painter::MakeReadable(const Program& pixel)
	{
		const bool writesDepth = WritesDepth();
		const bool wantsDepthRead = !writesDepth && ReadersOf(pixel, m_targets.depth.picture);
		const bool isInTheWay = g_ways.cutsAtDepth ? (m_hasReadDepth ? writesDepth : wantsDepthRead)
												   : (wantsDepthRead && m_hasDepthChanged) || (writesDepth && m_hasReadAround);
		if (m_commands && isInTheWay)
		{
			EndPass();
		}
		if (m_isDepthRead != wantsDepthRead)
		{
			m_isDepthRead = wantsDepthRead;
			m_state.changes |= kTexturesChanged;
		}
		if (!m_commands && wantsDepthRead &&
			std::any_of(m_clearings.begin(), m_clearings.end(), [&](const Clearing& clearing)
				{ return clearing.target.picture == m_targets.depth.picture && clearing.ofDepth; }))
		{
			ClearNow(*m_targets.depth.picture); // (a step can't clear what it reads)
		}
		for (u32 used = pixel.Samplers(); used && !m_clearings.empty(); used &= used - 1)
		{
			const PictureStore* const store = m_state.textures[__builtin_ctz(used)].store;
			Picture* const picture = store ? store->GetPicture() : nullptr;
			const bool isAwaited = picture && std::any_of(m_clearings.begin(), m_clearings.end(), [&](const Clearing& clearing)
											  { return clearing.target.picture == picture && (clearing.ofColour || clearing.ofDepth); });
			if (isAwaited && picture != m_targets.depth.picture)
			{
				ClearNow(*picture);
			}
		}
	}

	// The samplers that a shader reads only at its own pixel, if the picture is as large as what is drawn to.
	static u16 OwnPixelReaders(const Program& pixel)
	{
		static std::unordered_map<const Program*, u16> s_readers;
		const auto [found, isNew] = s_readers.try_emplace(&pixel);
		if (isNew)
		{
			found->second = StraightSamplers(pixel.Parsed());
		}
		return found->second;
	}

	void Painter::NoteDepthUse(const Program& pixel)
	{
		if (!m_targets.depth.picture)
		{
			return;
		}
		m_hasDepthChanged |= WritesDepth();
		if (m_isDepthRead)
		{
			const Extent extent = m_targets.depth.picture->GetExtent().At(m_targets.depth.level);
			const bool isSameSize = extent.width == m_targets.width && extent.height == m_targets.height;
			m_hasReadDepth = true;
			m_hasReadAround |= !isSameSize || ReadersOf(pixel, m_targets.depth.picture) & ~OwnPixelReaders(pixel);
		}
	}

	// ---- the pipeline

	void Painter::ChoosePipeline(const Drawing& drawing, const Program& vertex, const Program& pixel)
	{
		const DWORD* const render = m_state.render;
		PipelineState state;
		memset(&state, 0, sizeof(state));

		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			const u32 sampler = u32(__builtin_ctz(used));
			const State::Texture& texture = m_state.textures[sampler];
			if (texture.store && pixel.Kinds()[sampler] == shader::TextureKind::k2D)
			{
				const Format& format = texture.store->GetFormat();
				state.variant.compared |= u16(format.isCompared) << sampler;
				state.variant.depths |= u16(format.isDepth) << sampler;
				state.variant.fours |= u16(texture.isFour) << sampler;
			}
		}
		state.variant.absent = pixel.Places() & ~vertex.Places();
		state.variant.isWhole = m_isWhole && pixel.ChangesShape();
		if (render[D3DRS_ALPHATESTENABLE] && render[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
		{
			const Picture* const target = m_targets.colours[0].picture;
			state.variant.alphaTest = u8(render[D3DRS_ALPHAFUNC]);
			state.variant.roundsAlpha = !target || !IsFloat(target->GetFormat().plain);
		}
		state.formats = m_formats;
		state.layout = m_state.declaration->layout;
		if (drawing.vertices)
		{
			state.strides[0] = u16(drawing.stride);
		}
		else
		{
			for (u32 i = 0; i < kStreams; ++i)
			{
				if (m_state.declaration->streams >> i & 1)
				{
					state.strides[i] = u16(m_state.streams[i].stride);
					state.instanced |= u8((m_state.streams[i].frequency & D3DSTREAMSOURCE_INSTANCEDATA) != 0) << i;
				}
			}
		}
		for (u32 i = 0; i < kColours; ++i)
		{
			if (const Picture* const picture = m_targets.colours[i].picture)
			{
				// (what the shader doesn't give stays as it is)
				state.writes[i] = pixel.Outputs() >> i & 1 ? u8(render[WritesOf(i)] & 15) : 0;
				state.noAlpha |= u8(!picture->GetFormat().hasAlpha) << i;
			}
		}
		if (render[D3DRS_ALPHABLENDENABLE])
		{
			const bool isSeparate = render[D3DRS_SEPARATEALPHABLENDENABLE];
			state.isBlended = 1;
			state.source = u8(render[D3DRS_SRCBLEND]);
			state.destination = u8(render[D3DRS_DESTBLEND]);
			state.operation = u8(render[D3DRS_BLENDOP]);
			state.alphaSource = isSeparate ? u8(render[D3DRS_SRCBLENDALPHA]) : state.source;
			state.alphaDestination = isSeparate ? u8(render[D3DRS_DESTBLENDALPHA]) : state.destination;
			state.alphaOperation = isSeparate ? u8(render[D3DRS_BLENDOPALPHA]) : state.operation;
			const auto isTwo = [](u8 factor)
			{
				return factor == D3DBLEND_SRCCOLOR2 || factor == D3DBLEND_INVSRCCOLOR2;
			};
			state.variant.blendsTwo = isTwo(state.source) || isTwo(state.destination);
			// (blending that changes nothing would keep the chip from leaving out what is hidden)
			const auto isPlain = [](u8 source, u8 destination, u8 operation)
			{
				return source == D3DBLEND_ONE && destination == D3DBLEND_ZERO && operation == D3DBLENDOP_ADD;
			};
			if (isPlain(state.source, state.destination, state.operation) &&
				isPlain(state.alphaSource, state.alphaDestination, state.alphaOperation))
			{
				state.isBlended = state.source = state.destination = state.operation = 0;
				state.alphaSource = state.alphaDestination = state.alphaOperation = 0;
				state.noAlpha = 0;
			}
		}
		else
		{
			state.noAlpha = 0;
		}
		if (m_pipeline && m_vertex == &vertex && m_pixel == &pixel && !memcmp(&state, &m_pipelineState, sizeof(state)))
		{
			return;
		}
		m_pipelineState = state;
		m_pipeline = FindPipeline(vertex, pixel, state);
		Count(Counter::kPipelinesBound);
		if (m_pipeline)
		{
			[m_commands setRenderPipelineState:m_pipeline];
		}
	}

	void Painter::SetDepthState()
	{
		const DWORD* const render = m_state.render;
		// (one that is only in the step for what is drawn before or after this stays as it is)
		const Picture* const depth = m_targets.depth == OwnDepth() ? m_targets.depth.picture : nullptr;
		DepthState state;
		memset(&state, 0, sizeof(state));
		if (depth && render[D3DRS_ZENABLE])
		{
			state.testsDepth = 1;
			state.writesDepth = render[D3DRS_ZWRITEENABLE] != 0;
			state.depthTest = u8(render[D3DRS_ZFUNC]);
		}
		if (depth && m_targets.hasStencil && render[D3DRS_STENCILENABLE])
		{
			state.hasStencil = 1;
			state.readMask = u8(render[D3DRS_STENCILMASK]);
			state.writeMask = u8(render[D3DRS_STENCILWRITEMASK]);
			state.front = {u8(render[D3DRS_STENCILFUNC]), u8(render[D3DRS_STENCILFAIL]), u8(render[D3DRS_STENCILZFAIL]),
				u8(render[D3DRS_STENCILPASS])};
			state.back = state.front;
			if (render[D3DRS_TWOSIDEDSTENCILMODE])
			{
				state.back = {u8(render[D3DRS_CCW_STENCILFUNC]), u8(render[D3DRS_CCW_STENCILFAIL]),
					u8(render[D3DRS_CCW_STENCILZFAIL]), u8(render[D3DRS_CCW_STENCILPASS])};
			}
		}
		if (memcmp(&state, &m_depthState, sizeof(state)))
		{
			m_depthState = state;
			[m_commands setDepthStencilState:FindDepthState(state)];
		}
	}

	// ---- what is set while drawing

	static std::pair<double, double> DepthsOf(const D3DVIEWPORT9& view)
	{
		constexpr double kLeastDepth = .001;
		return {std::clamp(double(view.MinZ), 0.0, 1.0),
			std::clamp(std::max(double(view.MaxZ), view.MinZ + (view.MinZ < .5f ? kLeastDepth : 0)), 0.0, 1.0)};
	}

	void Painter::SetDepthBias()
	{
		const DWORD* const render = m_state.render;
		const bool hasBias = m_targets.depth.picture && render[D3DRS_ZENABLE];
		const float slope = hasBias ? FloatOf(render[D3DRS_SLOPESCALEDEPTHBIAS]) : 0;
		if (IsNews(m_told.slopeBias, slope))
		{
			[m_commands setDepthBias:0 slopeScale:slope clamp:0];
		}
		// The vertex shader adds the rest (GiveVertex in metal_shader.cpp), before the viewport makes the depths smaller.
		const auto [nearest, farthest] = DepthsOf(m_state.viewport);
		const float bias =
			hasBias && farthest > nearest ? float(FloatOf(render[D3DRS_DEPTHBIAS]) / (farthest - nearest)) : 0;
		if (IsNews(m_told.depthBias, bias))
		{
			[m_commands setVertexBytes:&bias length:sizeof(bias) atIndex:1];
		}
	}

	void Painter::SetViewport()
	{
		const D3DVIEWPORT9& view = m_state.viewport;
		// (Direct3D 9 has the middle of a pixel at whole numbers)
		constexpr double kHalfPixel = .5;
		const auto [nearest, farthest] = DepthsOf(view);
		[m_commands setViewport:{view.X + kHalfPixel, view.Y + kHalfPixel, double(view.Width), double(view.Height),
									nearest, farthest}];
		Area area = Area{0, 0, i32(m_targets.width), i32(m_targets.height)}.Within(
			{i32(view.X), i32(view.Y), i32(view.X + view.Width), i32(view.Y + view.Height)});
		if (m_state.render[D3DRS_SCISSORTESTENABLE])
		{
			const RECT& scissor = m_state.scissor;
			area = area.Within({scissor.left, scissor.top, scissor.right, scissor.bottom});
		}
		m_isAreaEmpty = area.IsEmpty();
		if (!m_isAreaEmpty)
		{
			[m_commands setScissorRect:area.Rect()];
		}
	}

	void Painter::SetNumbers()
	{
		const DWORD* const render = m_state.render;
		const D3DCOLOR factor = render[D3DRS_BLENDFACTOR];
		if (IsNews(m_told.blendFactor, factor))
		{
			[m_commands setBlendColorRed:float(factor >> 16 & 0xFF) / 255
								   green:float(factor >> 8 & 0xFF) / 255
									blue:float(factor & 0xFF) / 255
								   alpha:float(factor >> 24) / 255];
		}
		const DWORD stencil = render[D3DRS_STENCILREF] & 0xFF;
		if (IsNews(m_told.stencil, stencil))
		{
			[m_commands setStencilReferenceValue:stencil];
		}

		// The alpha test counts in the steps that the picture has.
		const Picture* const target = m_targets.colours[0].picture;
		const MTLPixelFormat format = target ? target->GetFormat().plain : MTLPixelFormatInvalid;
		const u32 reference = render[D3DRS_ALPHAREF] & 0xFF;
		shader::PixelNumbers numbers = {255, float(reference)};
		if (IsFloat(format))
		{
			numbers = {1, float(reference) / 255};
		}
		else if (format == MTLPixelFormatBGR10A2Unorm || format == MTLPixelFormatRGB10A2Unorm)
		{
			numbers = {1023, float(reference << 2 | reference >> 6)};
		}
		if (IsNews(m_told.alphaTest, {numbers.alphaScale, numbers.alphaReference}))
		{
			[m_commands setFragmentBytes:&numbers length:sizeof(numbers) atIndex:1];
		}
	}

	void Painter::SetConstants(const Program& vertex, const Program& pixel)
	{
		const auto set = [&](int side, const Program& program, Constants& constants, bool isNew)
		{
			const std::vector<u8>& used = program.Constants();
			if ((!constants.isChanged && !isNew) || used.empty())
			{
				return;
			}
			constants.isChanged = false;
			const Space space = g_work.Take(u32(used.size() * sizeof(constants.values[0])), kConstantsAlignment);
			float (*to)[4] = reinterpret_cast<float (*)[4]>(space.data);
			for (const u8 number : used)
			{
				memcpy(to++, constants.values[number], sizeof(*to));
			}
			const void* const buffer = (__bridge const void*)space.buffer;
			const bool isSame = m_constants[side] == buffer;
			m_constants[side] = buffer;
			if (side)
			{
				isSame ? [m_commands setFragmentBufferOffset:space.at atIndex:0]
					   : [m_commands setFragmentBuffer:space.buffer offset:space.at atIndex:0];
			}
			else
			{
				isSame ? [m_commands setVertexBufferOffset:space.at atIndex:0]
					   : [m_commands setVertexBuffer:space.buffer offset:space.at atIndex:0];
			}
		};
		set(0, vertex, m_state.vertexConstants, m_vertex != &vertex);
		set(1, pixel, m_state.pixelConstants, m_pixel != &pixel);
	}

	// ---- textures

	void Painter::SetTextures(const Program& pixel)
	{
		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			static const Kind kKinds[] = {Kind::k2D, Kind::k2D, Kind::kCube, Kind::kVolume};
			const u32 sampler = u32(__builtin_ctz(used));
			const Kind kind = kKinds[int(pixel.Kinds()[sampler])];
			const PictureStore* const store = m_state.textures[sampler].store;
			Picture* picture = store ? store->GetPicture() : nullptr;
			const bool isDepth = store && store->GetFormat().isDepth && kind == Kind::k2D;
			const bool isOwnDepth = picture && picture == m_targets.depth.picture && !m_isDepthRead;
			const bool isDrawnTo = picture && std::any_of(m_targets.colours.begin(), m_targets.colours.end(),
												  [&](const Target& target) { return target.picture == picture; });
			if (isDrawnTo)
			{
				static bool isTold;
				TellOnce(isTold, "NOT AVAILABLE: reading a picture while drawing to it");
			}
			if (!picture || picture->GetKind() != kind || isOwnDepth || isDrawnTo || !picture->hasContent)
			{
				picture = &EmptyPicture(kind, isDepth);
			}
			picture->lastBatch = g_work.Now();
			const DWORD* const states = m_state.samplers[sampler];
			const bool isCompared = isDepth && store->GetFormat().isCompared;
			id<MTLTexture> const texture = picture->ReadView(states[D3DSAMP_SRGBTEXTURE] & 1);
			id<MTLSamplerState> const how = FindSampler(states, isCompared, isCompared || picture->GetFormat().canSmooth,
				kind == Kind::kCube, picture->Levels());
			if (m_textures[sampler] != (__bridge const void*)texture)
			{
				m_textures[sampler] = (__bridge const void*)texture;
				[m_commands setFragmentTexture:texture atIndex:sampler];
			}
			if (m_samplers[sampler] != (__bridge const void*)how)
			{
				m_samplers[sampler] = (__bridge const void*)how;
				[m_commands setFragmentSamplerState:how atIndex:sampler];
			}
		}
	}

	// ---- vertices

	void Painter::SetStreams(const Drawing& drawing)
	{
		static const Room s_zeroes = []
		{
			const Room room = TakeRoom(64, RoomKind::kForChip);
			memset(room.data, 0, 64);
			return room;
		}();
		for (u32 i = 0; i <= kStreams; ++i)
		{
			id<MTLBuffer> buffer = s_zeroes.buffer;
			u64 at = s_zeroes.at;
			if (drawing.vertices && !i)
			{
				const u32 size = drawing.vertexCount * drawing.stride;
				const Space space = g_work.Take(size);
				memcpy(space.data, drawing.vertices, size);
				buffer = space.buffer;
				at = space.at;
			}
			else if (!drawing.vertices && i < kStreams)
			{
				const Stream& stream = m_state.streams[i];
				if (m_state.declaration->streams >> i & 1 && stream.buffer && stream.buffer->GetRoom().data)
				{
					buffer = stream.buffer->GetRoom().buffer;
					at = stream.buffer->GetRoom().at + stream.offset;
					stream.buffer->lastBatch = g_work.Now();
				}
			}
			std::optional<std::pair<const void*, u64>>& told = m_told.streams[i];
			const bool isSameBuffer = told && told->first == (__bridge const void*)buffer;
			if (!IsNews(told, {(__bridge const void*)buffer, at}))
			{
				continue;
			}
			isSameBuffer ? [m_commands setVertexBufferOffset:at atIndex:kFirstStream + i]
						 : [m_commands setVertexBuffer:buffer offset:at atIndex:kFirstStream + i];
		}
	}

	// ---- drawing

	bool Painter::ShowsPixels(const Program& pixel) const
	{
		if ((pixel.ChangesShape() && !m_isWhole) || m_state.render[D3DRS_ALPHATESTENABLE])
		{
			return true;
		}
		for (u32 i = 0; i < kColours; ++i)
		{
			if (m_targets.colours[i].picture && pixel.Outputs() >> i & 1 && m_state.render[WritesOf(i)])
			{
				return true;
			}
		}
		return false;
	}

	bool Painter::Prepare(const Drawing& drawing)
	{
		const VertexShader9* const vertexShader = m_state.vertexShader.Get();
		const PixelShader9* const pixelShader = m_state.pixelShader.Get();
		if (!vertexShader || !pixelShader || !vertexShader->program || !pixelShader->program || !m_state.declaration)
		{
			static bool isTold;
			TellOnce(isTold, "NOT AVAILABLE: drawing without a shader of its own");
			return false;
		}
		if (g_device9->sceneWatch)
		{
			CopySceneWhenRead(*pixelShader->program);
		}
		TakeNews();
		if (m_state.changes & kTargetsChanged)
		{
			UseTargets();
		}
		if (m_targets.width == UINT32_MAX || !m_targets.width)
		{
			return false; // there is nothing to draw to
		}
		const Program& vertex = *vertexShader->program;
		const VertexChoice choice = {drawing.firstVertex, drawing.firstIndex, VerticesOf(drawing.kind, drawing.count),
			drawing.isIndexed};
		const bool isWhole = pixelShader->program->ChangesShape() && !g_ways.keepsHoles &&
							 IsWhole(m_state, vertex, *pixelShader->program, drawing.vertices ? nullptr : &choice);
		if (isWhole != m_isWhole)
		{
			m_isWhole = isWhole;
			m_state.changes |= kPipelineChanged;
		}
		const Program& pixel = ShowsPixels(*pixelShader->program) ? *pixelShader->program : NoPixels();
		const bool isNewPixel = m_pixel != &pixel;
		if (m_commands && m_state.changes & kPipelineChanged && LacksDepth())
		{
			AttachDepth(g_ways.keepsDepth ? OwnDepth().picture && OwnDepth().picture->GetFormat().hasStencil : UsesStencil());
		}
		if (m_commands && (m_state.changes & (kTexturesChanged | kPipelineChanged) || isNewPixel))
		{
			MakeReadable(pixel);
		}
		if (!m_commands)
		{
			ChooseDepth(pixel);
			MakeReadable(pixel);
		}
		if (!m_commands)
		{
			BeginPass();
		}
		if (m_state.changes & (kPipelineChanged | kTexturesChanged) || isNewPixel || m_vertex != &vertex || !m_pipeline ||
			drawing.vertices)
		{
			NoteDepthUse(pixel);
			ChoosePipeline(drawing, vertex, pixel);
			SetDepthState();
			const DWORD cull = m_state.render[D3DRS_CULLMODE];
			if (IsNews(m_told.cullMode, cull))
			{
				[m_commands setCullMode:cull == D3DCULL_CW    ? MTLCullModeFront
										: cull == D3DCULL_CCW ? MTLCullModeBack
															  : MTLCullModeNone];
			}
			const DWORD fill = m_state.render[D3DRS_FILLMODE];
			if (IsNews(m_told.fillMode, fill))
			{
				[m_commands setTriangleFillMode:fill == D3DFILL_WIREFRAME ? MTLTriangleFillModeLines
																		  : MTLTriangleFillModeFill];
			}
		}
		if (!m_pipeline)
		{
			return false;
		}
		if (m_state.changes & kViewportChanged)
		{
			SetViewport();
		}
		if (m_state.changes & (kNumbersChanged | kPipelineChanged))
		{
			SetNumbers();
		}
		if (m_state.changes & (kViewportChanged | kNumbersChanged | kPipelineChanged))
		{
			SetDepthBias();
		}
		SetConstants(vertex, pixel);
		if (m_state.changes & kTexturesChanged || isNewPixel)
		{
			SetTextures(pixel);
		}
		if (m_state.changes & kStreamsChanged || drawing.vertices)
		{
			SetStreams(drawing);
		}
		m_state.changes = 0;
		m_vertex = &vertex;
		m_pixel = &pixel;
		if (drawing.vertices)
		{
			m_state.changes |= kStreamsChanged | kPipelineChanged; // the next thing has its own again
		}
		return !m_isAreaEmpty;
	}

	void Painter::Draw(const Drawing& drawing)
	{
		if (!drawing.count || !Prepare(drawing))
		{
			return;
		}
		Count(Counter::kDraws);
		++m_passDraws;
		if (IsListing())
		{
			CountDraw();
		}
		u32 instances = 1;
		if (!drawing.vertices)
		{
			for (const Stream& stream : m_state.streams)
			{
				if (stream.frequency & D3DSTREAMSOURCE_INDEXEDDATA)
				{
					instances = std::max(stream.frequency & kFrequencyCount, 1u);
				}
			}
		}
		if (drawing.kind == D3DPT_TRIANGLEFAN)
		{
			DrawFan(drawing, instances);
			return;
		}
		const u32 vertices = VerticesOf(drawing.kind, drawing.count);
		if (!drawing.isIndexed)
		{
			[m_commands drawPrimitives:TypeOf(drawing.kind)
						   vertexStart:NSUInteger(drawing.firstVertex)
						   vertexCount:vertices
						 instanceCount:instances];
			return;
		}
		id<MTLBuffer> buffer = nil;
		u64 at = 0;
		IndexType type = drawing.indexType;
		if (drawing.indices)
		{
			const u32 size = vertices * (type == kIndex32 ? 4 : 2);
			const Space space = g_work.Take(size);
			memcpy(space.data, drawing.indices, size);
			buffer = space.buffer;
			at = space.at;
		}
		else if (m_state.indices && m_state.indices->GetRoom().data)
		{
			IndexBuffer9& indices = *m_state.indices.Get();
			type = indices.Type();
			buffer = indices.GetRoom().buffer;
			at = indices.GetRoom().at + u64(drawing.firstIndex) * (type == kIndex32 ? 4 : 2);
			indices.lastBatch = g_work.Now();
		}
		else
		{
			return;
		}
		[m_commands drawIndexedPrimitives:TypeOf(drawing.kind)
							   indexCount:vertices
								indexType:type
							  indexBuffer:buffer
						indexBufferOffset:at
							instanceCount:instances
							   baseVertex:drawing.firstVertex
							 baseInstance:0];
	}

	// Metal has none: it becomes a list of triangles.
	void Painter::DrawFan(const Drawing& drawing, u32 instances)
	{
		const u8* given = static_cast<const u8*>(drawing.indices);
		bool isWide = drawing.indexType == kIndex32;
		if (drawing.isIndexed && !given)
		{
			if (!m_state.indices || !m_state.indices->GetRoom().data)
			{
				return;
			}
			isWide = m_state.indices->Type() == kIndex32;
			given = m_state.indices->GetRoom().data + drawing.firstIndex * (isWide ? 4 : 2);
		}
		const auto indexAt = [&](u32 number) -> u32
		{
			if (!given)
			{
				return number;
			}
			u32 index = 0;
			memcpy(&index, given + number * (isWide ? 4 : 2), isWide ? 4 : 2);
			return index;
		};
		const Space space = g_work.Take(drawing.count * 3 * sizeof(u32));
		u32* to = reinterpret_cast<u32*>(space.data);
		for (u32 i = 0; i < drawing.count; ++i)
		{
			*to++ = indexAt(0);
			*to++ = indexAt(i + 1);
			*to++ = indexAt(i + 2);
		}
		[m_commands drawIndexedPrimitives:MTLPrimitiveTypeTriangle
							   indexCount:drawing.count * 3
								indexType:MTLIndexTypeUInt32
							  indexBuffer:space.buffer
						indexBufferOffset:space.at
							instanceCount:instances
							   baseVertex:drawing.firstVertex
							 baseInstance:0];
	}

	// ---- counting pixels

	void Painter::Begin(Query9& query)
	{
		EndPass(); // (a step has to know from its start on that there is counting in it)
		m_queries.push_back(&query);
	}

	void Painter::End(Query9& query)
	{
		const auto found = std::find(m_queries.begin(), m_queries.end(), &query);
		if (found != m_queries.end())
		{
			if (m_commands)
			{
				query.Stop(m_commands);
			}
			m_queries.erase(found);
		}
	}

	// ---- samplers

	namespace
	{
		MTLSamplerAddressMode AddressOf(DWORD address)
		{
			switch (address)
			{
			case D3DTADDRESS_MIRROR:
				return MTLSamplerAddressModeMirrorRepeat;
			case D3DTADDRESS_CLAMP:
			case D3DTADDRESS_MIRRORONCE: // (the game doesn't use it)
				return MTLSamplerAddressModeClampToEdge;
			case D3DTADDRESS_BORDER: // (the game only ever asks for a border of nothing)
				return MTLSamplerAddressModeClampToZero;
			default:
				return MTLSamplerAddressModeRepeat;
			}
		}

		id<MTLSamplerState> MakeSampler(
			const DWORD* states, bool isCompared, bool canSmooth, bool isCube, bool hasLevels)
		{
			const auto isLinear = [&](D3DSAMPLERSTATETYPE filter)
			{
				return canSmooth && states[filter] > D3DTEXF_POINT;
			};
			const auto address = [&](D3DSAMPLERSTATETYPE direction)
			{
				return isCube ? MTLSamplerAddressModeClampToEdge : AddressOf(states[direction]);
			};
			MTLSamplerDescriptor* const wanted = [MTLSamplerDescriptor new];
			wanted.minFilter = isLinear(D3DSAMP_MINFILTER) ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
			wanted.magFilter = isLinear(D3DSAMP_MAGFILTER) ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
			wanted.sAddressMode = address(D3DSAMP_ADDRESSU);
			wanted.tAddressMode = address(D3DSAMP_ADDRESSV);
			wanted.rAddressMode = address(D3DSAMP_ADDRESSW);
			if (isCompared)
			{
				wanted.compareFunction = MTLCompareFunctionLessEqual;
			}
			if (states[D3DSAMP_MIPFILTER] && hasLevels)
			{
				wanted.mipFilter = isLinear(D3DSAMP_MIPFILTER) ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest;
				wanted.lodMinClamp = float(states[D3DSAMP_MAXMIPLEVEL]);
				if (canSmooth && states[D3DSAMP_MINFILTER] == D3DTEXF_ANISOTROPIC)
				{
					wanted.maxAnisotropy = std::clamp<DWORD>(states[D3DSAMP_MAXANISOTROPY], 1, 16);
				}
			}
			return [g_chip.device newSamplerStateWithDescriptor:wanted];
		}
	} // namespace

	id<MTLSamplerState> FindSampler(const DWORD* states, bool isCompared, bool canSmooth, bool isCube, u32 levels)
	{
		const bool hasLevels = levels > 1;
		const u64 key = u64(states[D3DSAMP_ADDRESSU]) | u64(states[D3DSAMP_ADDRESSV]) << 3 |
						u64(states[D3DSAMP_ADDRESSW]) << 6 | u64(states[D3DSAMP_MINFILTER]) << 9 |
						u64(states[D3DSAMP_MAGFILTER]) << 12 | u64(states[D3DSAMP_MIPFILTER]) << 15 |
						u64(states[D3DSAMP_MAXANISOTROPY] & 31) << 18 | u64(states[D3DSAMP_MAXMIPLEVEL] & 15) << 24 |
						u64(isCompared) << 28 | u64(isCube) << 29 | u64(hasLevels) << 30 | u64(canSmooth) << 31;
		static std::unordered_map<u64, id<MTLSamplerState>> s_samplers;
		__strong id<MTLSamplerState>& sampler = s_samplers[key];
		if (!sampler)
		{
			sampler = MakeSampler(states, isCompared, canSmooth, isCube, hasLevels);
		}
		return sampler;
	}

	Picture& EmptyPicture(Kind kind, bool isDepth)
	{
		static std::array<std::unique_ptr<Picture>, 4> s_pictures;
		std::unique_ptr<Picture>& picture = s_pictures[isDepth ? 3 : int(kind)];
		if (!picture)
		{
			const u32 kBytes = 4, kSides = 6;
			picture = std::make_unique<Picture>(
				FormatOf(isDepth ? D3DFMT_D24S8 : D3DFMT_A8R8G8B8), kind, Extent{1, 1, 1}, 1, false);
			Room pixels = TakeRoom(kBytes * kSides, RoomKind::kToCopy);
			for (u32 layer = 0; layer < picture->Layers(); ++layer)
			{
				const u32 value = isDepth ? 0 : 0xFF000000;
				memcpy(pixels.data + layer * kBytes, &value, kBytes);
				[g_work.Before() copyFromBuffer:pixels.buffer
								   sourceOffset:pixels.at + layer * kBytes
							  sourceBytesPerRow:kBytes
							sourceBytesPerImage:kBytes
									 sourceSize:MTLSizeMake(1, 1, 1)
									  toTexture:picture->Texture()
							   destinationSlice:layer
							   destinationLevel:0
							  destinationOrigin:MTLOriginMake(0, 0, 0)
										options:MTLBlitOptionNone];
			}
			picture->hasContent = true;
			g_work.Drop(pixels);
		}
		return *picture;
	}
} // namespace justmtl
