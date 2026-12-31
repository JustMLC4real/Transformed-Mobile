#include "painter.h"
#include "device9.h"
#include "measure.h"
#include "pass_times.h"
#include "passes.h"
#include "screen.h"
#include "ways.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace justvk
{
	namespace
	{
		constexpr u32 kFrequencyCount = 0x3FFFFFFF; // the rest of the bits says what kind it is
		constexpr u8 kDepthCleared = 1 << kColours, kStencilCleared = 1 << (kColours + 1);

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

		D3DRENDERSTATETYPE WritesOf(u32 colour)
		{
			static const D3DRENDERSTATETYPE kStates[] = {
				D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3};
			return kStates[colour];
		}

		VkRect2D RectOf(i32 left, i32 top, i32 right, i32 bottom)
		{
			return {{left, top}, {u32(std::max(right - left, 0)), u32(std::max(bottom - top, 0))}};
		}

		// What is in both.
		VkRect2D Within(const VkRect2D& a, const VkRect2D& b)
		{
			return RectOf(std::max(a.offset.x, b.offset.x), std::max(a.offset.y, b.offset.y),
				std::min(a.offset.x + i32(a.extent.width), b.offset.x + i32(b.extent.width)),
				std::min(a.offset.y + i32(a.extent.height), b.offset.y + i32(b.extent.height)));
		}

		// One step of what the depth is stored in, as Direct3D counts it.
		float DepthStep(VkFormat format)
		{
			switch (format)
			{
			case VK_FORMAT_D16_UNORM:
				return float(1 << 16);
			case VK_FORMAT_D24_UNORM_S8_UINT:
				return float(1 << 24);
			default:
				return float(1 << 23);
			}
		}

		void WaitForAll(VkCommandBuffer commands)
		{
			const VkPipelineStageFlags all = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
			VkMemoryBarrier barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
			barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
			barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
			vk.CmdPipelineBarrier(commands, all, all, 0, 1, &barrier, 0, nullptr, 0, nullptr);
		}

		void TellOnce(bool& isTold, const char* what)
		{
			if (!isTold)
			{
				isTold = true;
				Log("%s", what);
			}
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
		if (!depth || g_ways.needsColour || std::find(m_mixed.begin(), m_mixed.end(), depth) != m_mixed.end())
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
			targets.depth = TargetOf(m_state.depth.Get(), false);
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
			TakeNews(); // (it can have started a new batch)
		}
		m_state.changes &= ~kTargetsChanged;
		Targets wanted = WantedTargets();
		if (wanted == m_targets)
		{
			return;
		}
		if (m_isInPass && m_passDraws && wanted.depth.picture && wanted.depth == m_targets.depth)
		{
			const auto hasColours = [](const Targets& targets)
			{
				return std::any_of(targets.colours.begin(), targets.colours.end(),
					[](const Target& target) { return target.picture != nullptr; });
			};
			if (hasColours(m_targets) != hasColours(wanted))
			{
				// Both in one step: cutting it in two would cost more than it saves. From now on they stay together.
				m_mixed.push_back(wanted.depth.picture);
				wanted = WantedTargets();
				if (wanted == m_targets)
				{
					return;
				}
			}
		}
		EndPass();
		m_targets = wanted;
		TargetFormats formats = {};
		for (u32 i = 0; i < kColours; ++i)
		{
			if (const Picture* const picture = wanted.colours[i].picture)
			{
				formats.colours[i] = wanted.colours[i].isSrgb ? picture->GetFormat().srgb : picture->GetFormat().plain;
			}
		}
		formats.depth = wanted.depth.picture ? wanted.depth.picture->GetFormat().plain : VK_FORMAT_UNDEFINED;
		m_formats = NumberOf(formats);
		m_state.changes |= kPipelineChanged | kViewportChanged | kNumbersChanged;
	}

	// ---- steps

	void Painter::Written(Picture& picture)
	{
		if (!picture.isWritten)
		{
			picture.isWritten = true;
			m_written.push_back(&picture);
		}
	}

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
		m_written.erase(std::remove(m_written.begin(), m_written.end(), &picture), m_written.end());
		m_mixed.erase(std::remove(m_mixed.begin(), m_mixed.end(), &picture), m_mixed.end());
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
		if (static_cast<const BufferStore*>(m_state.indices.Get()) == &buffer)
		{
			m_news |= kIndicesChanged;
		}
	}

	// The chip's rough copy of the depth is right again once some of the depth has been read.
	void Painter::ReadDepthPixel(Picture& depth)
	{
		static const Room s_pixel = TakeRoom(16, RoomKind::kFromChip);
		const VkCommandBuffer commands = g_work.Commands();
		Barriers barriers;
		barriers.Add(depth, Use::kCopyFrom);
		barriers.Record(commands);
		VkBufferImageCopy copy = {};
		copy.bufferOffset = s_pixel.at;
		copy.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, m_targets.depth.level, m_targets.depth.layer, 1};
		copy.imageExtent = {1, 1, 1};
		vk.CmdCopyImageToBuffer(
			commands, depth.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_pixel.buffer, 1, &copy);
	}

	void Painter::BeginPass()
	{
		const VkCommandBuffer commands = g_work.Commands();
		if (g_ways.vertexWait || g_ways.careful)
		{
			WaitForAll(commands);
		}
		PassKey key = {m_formats, 0, m_isDepthRead, false};
		std::array<VkImageView, kColours + 1> views;
		std::array<VkClearValue, kColours + 1> clears = {};
		u32 count = 0;
		Barriers barriers;
		const auto isTarget = [&](const Picture* picture)
		{
			return picture == m_targets.depth.picture ||
				   std::any_of(m_targets.colours.begin(), m_targets.colours.end(),
					   [&](const Target& target) { return target.picture == picture; });
		};
		for (Picture* const picture : m_written)
		{
			if (!isTarget(picture))
			{
				barriers.Add(*picture, Use::kRead);
			}
			picture->isWritten = false;
		}
		m_written.clear();

		for (u32 i = 0; i < kColours; ++i)
		{
			const Target& target = m_targets.colours[i];
			if (!target.picture)
			{
				continue;
			}
			if (target.isSrgb && !target.picture->HasSrgb())
			{
				target.picture->GiveSrgb(commands);
			}
			const Clearing clearing = TakeClearing(target);
			clears[count] = clearing.value;
			if (clearing.aspects || target.picture->use == Use::kNew)
			{
				key.cleared |= 1 << i;
			}
			barriers.Add(*target.picture, Use::kColour);
			views[count++] = target.picture->TargetView(target.level, target.layer, target.isSrgb);
			target.picture->lastBatch = g_work.Now();
			Written(*target.picture);
		}
		if (Picture* const depth = m_targets.depth.picture)
		{
			const bool isNew = depth->use == Use::kNew;
			const Clearing clearing = TakeClearing(m_targets.depth);
			clears[count] = clearing.value;
			key.cleared |= clearing.aspects & VK_IMAGE_ASPECT_DEPTH_BIT || isNew ? kDepthCleared : 0;
			key.cleared |= clearing.aspects & VK_IMAGE_ASPECT_STENCIL_BIT || isNew ? kStencilCleared : 0;
			if (key.cleared & (kDepthCleared | kStencilCleared))
			{
				key.isDepthRead = m_isDepthRead = false;
			}
			if (g_ways.roughDepth && !(key.cleared & kDepthCleared))
			{
				ReadDepthPixel(*depth);
			}
			barriers.Add(*depth, m_isDepthRead ? Use::kRead : Use::kDepth);
			views[count++] = depth->TargetView(m_targets.depth.level, m_targets.depth.layer, false);
			depth->lastBatch = g_work.Now();
			Written(*depth);
		}
		barriers.Record(commands);
		VkRenderPassBeginInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
		info.renderPass = FindPass(key);
		info.framebuffer = FindFramebuffer(key, views.data(), count, m_targets.width, m_targets.height);
		info.renderArea = {{0, 0}, {m_targets.width, m_targets.height}};
		info.clearValueCount = count;
		info.pClearValues = clears.data();
		vk.CmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
		m_isInPass = true;
		m_passCleared = key.cleared;
		m_passDraws = 0;
		Count(Counter::kPasses);
		for (Query9* const query : m_queries)
		{
			query->Start(commands);
		}
	}

	void Painter::EndPass()
	{
		if (m_isInPass)
		{
			for (Query9* const query : m_queries)
			{
				query->Stop(g_work.Commands());
			}
			vk.CmdEndRenderPass(g_work.Commands());
			m_isInPass = false;
			if (pass_times::IsWanted())
			{
				pass_times::Add(g_work.Commands(), DescribePass());
			}
		}
	}

	std::string Painter::DescribePass() const
	{
		std::string text = std::to_string(m_targets.width) + "x" + std::to_string(m_targets.height);
		const auto add = [&](const Picture* picture, u32 bit)
		{
			if (picture)
			{
				text +=
					" " + std::to_string(int(picture->GetFormat().plain)) + (m_passCleared >> bit & 1 ? ":C" : ":L");
			}
		};
		for (u32 i = 0; i < kColours; ++i)
		{
			add(m_targets.colours[i].picture, i);
		}
		add(m_targets.depth.picture, kColours);
		char last[40] = "";
		if (m_pixel)
		{
			snprintf(last, sizeof(last), " %07llx", (unsigned long long)(m_pixel->Sum() >> 36));
		}
		static const bool s_isListing = getenv("SASRT_LISTPASSES");
		return text + (m_isDepthRead ? " reads depth" : "") + last +
			   (s_isListing ? " " + std::to_string(m_passDraws) + " draws" : "");
	}

	void Painter::StartBatch()
	{
		m_textureSets.clear();
		m_isNewBatch = true;
	}

	void Painter::TakeNews()
	{
		m_state.changes |= m_news.exchange(0);
		if (m_isNewBatch.exchange(false))
		{
			m_pipeline = VK_NULL_HANDLE;
			m_constantSet = m_textureSet = VK_NULL_HANDLE;
			m_state.changes |= kAllChanged;
			m_state.vertexConstants.isChanged = m_state.pixelConstants.isChanged = true;
		}
	}

	// ---- clearing

	void Painter::NoteClearing(const Target& target, VkImageAspectFlags aspects, const VkClearValue& value)
	{
		for (Clearing& clearing : m_clearings)
		{
			if (clearing.target == target)
			{
				if (aspects & VK_IMAGE_ASPECT_DEPTH_BIT)
				{
					clearing.value.depthStencil.depth = value.depthStencil.depth;
				}
				if (aspects & VK_IMAGE_ASPECT_STENCIL_BIT)
				{
					clearing.value.depthStencil.stencil = value.depthStencil.stencil;
				}
				if (aspects & VK_IMAGE_ASPECT_COLOR_BIT)
				{
					clearing.value = value;
				}
				clearing.aspects |= aspects;
				return;
			}
		}
		m_clearings.push_back({target, aspects, value});
	}

	Painter::Clearing Painter::TakeClearing(const Target& target)
	{
		// (a step begins with clearing no more than it draws to)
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
		return {target, 0, {}};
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
			const VkCommandBuffer commands = CommandsToCopy(picture, Use::kCopyTo);
			const VkImageSubresourceRange range = {
				clearing.aspects, clearing.target.level, 1, clearing.target.layer, 1};
			if (clearing.aspects & VK_IMAGE_ASPECT_COLOR_BIT)
			{
				vk.CmdClearColorImage(
					commands, picture.Image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearing.value.color, 1, &range);
			}
			else
			{
				vk.CmdClearDepthStencilImage(commands, picture.Image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
					&clearing.value.depthStencil, 1, &range);
			}
		}
	}

	void Painter::Clear(u32 count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float depth, DWORD stencil)
	{
		UseTargets();
		if (!m_targets.width || m_targets.width == UINT32_MAX)
		{
			return;
		}
		// What of it all there is, and what it is to become.
		std::vector<VkClearAttachment> attachments;
		std::vector<const Target*> targets;
		for (u32 i = 0; i < kColours && flags & D3DCLEAR_TARGET; ++i)
		{
			if (!m_targets.colours[i].picture)
			{
				continue;
			}
			VkClearAttachment attachment = {VK_IMAGE_ASPECT_COLOR_BIT, i, {}};
			for (int part = 0; part < 4; ++part) // red, green, blue, alpha
			{
				attachment.clearValue.color.float32[part] =
					float(colour >> (part < 3 ? 16 - 8 * part : 24) & 0xFF) / 255;
			}
			attachments.push_back(attachment);
			targets.push_back(&m_targets.colours[i]);
		}
		if (m_targets.depth.picture)
		{
			const VkImageAspectFlags wanted = (flags & D3DCLEAR_ZBUFFER ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
											  (flags & D3DCLEAR_STENCIL ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			VkClearAttachment attachment = {wanted & m_targets.depth.picture->GetFormat().aspects, 0, {}};
			attachment.clearValue.depthStencil = {std::clamp(depth, 0.f, 1.f), stencil & 0xFF};
			if (attachment.aspectMask)
			{
				attachments.push_back(attachment);
				targets.push_back(&m_targets.depth);
			}
		}

		const VkRect2D whole = {{0, 0}, {m_targets.width, m_targets.height}};
		const D3DVIEWPORT9& view = m_state.viewport;
		VkRect2D area = Within(whole, {{i32(view.X), i32(view.Y)}, {view.Width, view.Height}});
		if (m_state.render[D3DRS_SCISSORTESTENABLE])
		{
			const RECT& scissor = m_state.scissor;
			area = Within(area, RectOf(scissor.left, scissor.top, scissor.right, scissor.bottom));
		}
		std::vector<VkClearRect> parts;
		for (u32 i = 0; i < std::max(count, 1u); ++i)
		{
			const VkRect2D part =
				count && rects ? Within(area, RectOf(rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2)) : area;
			if (part.extent.width && part.extent.height)
			{
				parts.push_back({part, 0, 1});
			}
		}
		if (parts.empty() || attachments.empty())
		{
			return;
		}

		const bool isWhole = parts.size() == 1 && !memcmp(&parts[0].rect, &whole, sizeof(whole)) &&
							 std::all_of(targets.begin(), targets.end(),
								 [&](const Target* target)
								 {
									 const Extent extent = target->picture->GetExtent().At(target->level);
									 return extent.width == whole.extent.width && extent.height == whole.extent.height;
								 });
		if (isWhole && !m_isInPass)
		{
			for (size_t i = 0; i < targets.size(); ++i)
			{
				NoteClearing(*targets[i], attachments[i].aspectMask, attachments[i].clearValue);
			}
			return;
		}
		if (m_isInPass && m_isDepthRead && !(attachments.back().aspectMask & VK_IMAGE_ASPECT_COLOR_BIT))
		{
			EndPass();
		}
		if (!m_isInPass)
		{
			m_isDepthRead = false;
			BeginPass();
			m_state.changes |= kTexturesChanged; // (whether the depth can be read is looked at again)
		}
		vk.CmdClearAttachments(
			g_work.Commands(), u32(attachments.size()), attachments.data(), u32(parts.size()), parts.data());
		m_state.changes |= kStreamsChanged | kIndicesChanged; // (an Adreno loses these by it, as Skia found)
	}

	// ---- filling and copying

	VkCommandBuffer Painter::CommandsToFill(Picture& picture)
	{
		// What the batch didn't use yet can be filled before it all, without cutting a step in two.
		ClearNow(picture);
		const bool isUsed = picture.lastBatch == g_work.Now();
		if (isUsed)
		{
			EndPass();
		}
		const VkCommandBuffer commands = isUsed ? g_work.Commands() : g_work.Before();
		Barriers barriers;
		barriers.Add(picture, Use::kCopyTo);
		barriers.Record(commands);
		return commands;
	}

	void Painter::Filled(Picture& picture)
	{
		Barriers barriers;
		barriers.Add(picture, Use::kRead);
		barriers.Record(picture.lastBatch == g_work.Now() ? g_work.Commands() : g_work.Before());
	}

	VkCommandBuffer Painter::CommandsToCopy(Picture& picture, Use use)
	{
		ClearNow(picture);
		EndPass();
		Barriers barriers;
		barriers.Add(picture, use);
		barriers.Record(g_work.Commands());
		picture.lastBatch = g_work.Now();
		Written(picture);
		return g_work.Commands();
	}

	// ---- before something is drawn

	bool Painter::ReadsOwnDepth(const Program& pixel) const
	{
		const Picture* const depth = m_targets.depth.picture;
		if (!depth)
		{
			return false;
		}
		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			const PictureStore* const store = m_state.textures[__builtin_ctz(used)].store;
			if (store && store->GetPicture() == depth)
			{
				return true;
			}
		}
		return false;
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

	// Everything that the shader reads has to be done and ready. That can't be arranged in the middle of a step.
	void Painter::MakeReadable(const Program& pixel)
	{
		const bool writesDepth = m_state.render[D3DRS_ZENABLE] && m_state.render[D3DRS_ZWRITEENABLE];
		const bool wantsDepthRead = !writesDepth && ReadsOwnDepth(pixel);
		if (m_isInPass ? (m_isDepthRead ? writesDepth : wantsDepthRead) : m_isDepthRead != wantsDepthRead)
		{
			EndPass();
			m_isDepthRead = wantsDepthRead;
			m_state.changes |= kTexturesChanged;
		}
		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			const PictureStore* const store = m_state.textures[__builtin_ctz(used)].store;
			Picture* const picture = store ? store->GetPicture() : nullptr;
			if (picture && !m_clearings.empty())
			{
				ClearNow(*picture);
			}
			const bool isSrgb = m_state.samplers[__builtin_ctz(used)][D3DSAMP_SRGBTEXTURE] & 1;
			if (picture && isSrgb && !picture->HasSrgb() && picture->CanBeSrgb())
			{
				EndPass();
				picture->GiveSrgb(g_work.Commands());
				picture->lastBatch = g_work.Now();
				m_state.changes |= kTexturesChanged;
			}
			if (!picture || picture->use == Use::kRead || picture == m_targets.depth.picture)
			{
				continue;
			}
			const bool isDrawnTo = std::any_of(m_targets.colours.begin(), m_targets.colours.end(),
				[&](const Target& target) { return target.picture == picture; });
			if (isDrawnTo)
			{
				static bool isTold;
				TellOnce(isTold, "NOT AVAILABLE: reading a picture while drawing to it");
				continue;
			}
			EndPass();
			Written(*picture);
		}
	}

	// ---- the pipeline

	// Whether a step that writes no colour adds nothing to its first one instead (g_ways.needsColour). Not to one of
	// floats: nothing times infinity is no number.
	bool Painter::WritesInVain(const PipelineState& state) const
	{
		const Picture* const picture = m_targets.colours[0].picture;
		if (!g_ways.needsColour || !picture ||
			std::any_of(state.writes.begin(), state.writes.end(), [](u8 writes) { return writes; }))
		{
			return false;
		}
		switch (picture->GetFormat().plain)
		{
		case VK_FORMAT_B8G8R8A8_UNORM:
		case VK_FORMAT_R8G8B8A8_UNORM:
		case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
		case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
			return true;
		default:
			return false;
		}
	}

	void Painter::ChoosePipeline(const Drawing& drawing, const Program& vertex, const Program& pixel)
	{
		const DWORD* const render = m_state.render;
		PipelineState state;
		memset(&state, 0, sizeof(state));

		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			const u32 sampler = u32(__builtin_ctz(used));
			const State::Texture& texture = m_state.textures[sampler];
			if (texture.store && pixel.Kinds()[sampler] != shader::TextureKind::kVolume)
			{
				state.variant.compared |= u16(texture.store->GetFormat().isCompared) << sampler;
				state.variant.fours |= u16(texture.isFour) << sampler;
			}
		}
		state.variant.absent = pixel.Places() & ~vertex.Places();
		if (render[D3DRS_ALPHATESTENABLE] && render[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS)
		{
			const Picture* const target = m_targets.colours[0].picture;
			const VkFormat format = target ? target->GetFormat().plain : VK_FORMAT_UNDEFINED;
			state.variant.alphaTest = u8(render[D3DRS_ALPHAFUNC]);
			state.variant.roundsAlpha =
				format != VK_FORMAT_R16G16B16A16_SFLOAT && format != VK_FORMAT_R32G32B32A32_SFLOAT;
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
		state.primitive = u8(drawing.kind);
		state.cull = u8(render[D3DRS_CULLMODE]);
		state.fill = u8(render[D3DRS_FILLMODE]);

		for (u32 i = 0; i < kColours; ++i)
		{
			if (const Picture* const picture = m_targets.colours[i].picture)
			{
				// (what the shader doesn't give stays as it is)
				state.writes[i] = pixel.Outputs() >> i & 1 ? u8(render[WritesOf(i)] & 15) : 0;
				state.noAlpha |= u8(!picture->GetFormat().hasAlpha) << i;
			}
		}
		if (WritesInVain(state))
		{
			// (its colour times nothing, added to what is there)
			state.writes[0] = 15;
			state.isBlended = 1;
			state.source = state.alphaSource = D3DBLEND_ZERO;
			state.destination = state.alphaDestination = D3DBLEND_ONE;
			state.operation = state.alphaOperation = D3DBLENDOP_ADD;
		}
		else if (render[D3DRS_ALPHABLENDENABLE])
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
		}
		else
		{
			state.noAlpha = 0;
		}
		if (m_targets.depth.picture && render[D3DRS_ZENABLE])
		{
			state.testsDepth = 1;
			state.writesDepth = render[D3DRS_ZWRITEENABLE] != 0;
			state.depthTest = u8(render[D3DRS_ZFUNC]);
			state.hasBias = FloatOf(render[D3DRS_DEPTHBIAS]) != 0 || FloatOf(render[D3DRS_SLOPESCALEDEPTHBIAS]) != 0;
		}
		if (m_targets.depth.picture && render[D3DRS_STENCILENABLE])
		{
			state.hasStencil = 1;
			state.stencilWrites = (render[D3DRS_STENCILWRITEMASK] & 0xFF) != 0;
			state.front = {u8(render[D3DRS_STENCILFUNC]), u8(render[D3DRS_STENCILFAIL]), u8(render[D3DRS_STENCILZFAIL]),
				u8(render[D3DRS_STENCILPASS])};
			state.isTwoSided = render[D3DRS_TWOSIDEDSTENCILMODE] != 0;
			if (state.isTwoSided)
			{
				state.back = {u8(render[D3DRS_CCW_STENCILFUNC]), u8(render[D3DRS_CCW_STENCILFAIL]),
					u8(render[D3DRS_CCW_STENCILZFAIL]), u8(render[D3DRS_CCW_STENCILPASS])};
			}
		}

		const bool isSame =
			m_pipeline && m_vertex == &vertex && m_pixel == &pixel && !memcmp(&state, &m_pipelineState, sizeof(state));
		if (isSame)
		{
			return;
		}
		m_pipelineState = state;
		m_pipeline = FindPipeline(vertex, pixel, state);
		const VkPipelineLayout layout = FindLayout(u32(__builtin_popcount(pixel.Samplers())));
		if (layout != m_layout)
		{
			m_layout = layout;
			m_textureSet = VK_NULL_HANDLE; // (Vulkan forgets those of a shader with another number of them)
		}
		Count(Counter::kPipelinesBound);
		if (m_pipeline)
		{
			vk.CmdBindPipeline(g_work.Commands(), VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
		}
		if (g_ways.forgetsStates)
		{
			m_state.changes |= kViewportChanged | kNumbersChanged;
		}
	}

	// ---- what is set while drawing

	void Painter::SetViewport()
	{
		const D3DVIEWPORT9& view = m_state.viewport;
		// Direct3D 9 has the middle of a pixel at whole numbers, and up is up. Depth from a point to the same point
		// isn't drawn by every driver.
		constexpr float kHalfPixel = .5f, kLeastDepth = .001f;
		const float nearest = std::clamp(view.MinZ, 0.f, 1.f);
		const float farthest =
			std::clamp(std::max(view.MaxZ, view.MinZ + (view.MinZ < .5f ? kLeastDepth : 0)), 0.f, 1.f);
		const VkViewport viewport = {float(view.X) + kHalfPixel, float(view.Y + view.Height) + kHalfPixel,
			float(view.Width), -float(view.Height), nearest, farthest};
		VkRect2D area = Within(
			{{0, 0}, {m_targets.width, m_targets.height}}, {{i32(view.X), i32(view.Y)}, {view.Width, view.Height}});
		if (m_state.render[D3DRS_SCISSORTESTENABLE])
		{
			const RECT& scissor = m_state.scissor;
			area = Within(area, RectOf(scissor.left, scissor.top, scissor.right, scissor.bottom));
		}
		if (!area.extent.width || !area.extent.height)
		{
			area = {}; // (a place outside isn't allowed, also when it is empty)
		}
		vk.CmdSetViewport(g_work.Commands(), 0, 1, &viewport);
		vk.CmdSetScissor(g_work.Commands(), 0, 1, &area);
	}

	void Painter::SetNumbers()
	{
		const VkCommandBuffer commands = g_work.Commands();
		const DWORD* const render = m_state.render;
		const Picture* const depth = m_targets.depth.picture;
		const float step = depth ? DepthStep(depth->GetFormat().plain) : 0;
		vk.CmdSetDepthBias(
			commands, FloatOf(render[D3DRS_DEPTHBIAS]) * step, 0, FloatOf(render[D3DRS_SLOPESCALEDEPTHBIAS]));

		const D3DCOLOR factor = render[D3DRS_BLENDFACTOR];
		const float constants[] = {float(factor >> 16 & 0xFF) / 255, float(factor >> 8 & 0xFF) / 255,
			float(factor & 0xFF) / 255, float(factor >> 24) / 255};
		vk.CmdSetBlendConstants(commands, constants);
		vk.CmdSetStencilCompareMask(commands, VK_STENCIL_FACE_FRONT_AND_BACK, render[D3DRS_STENCILMASK] & 0xFF);
		vk.CmdSetStencilWriteMask(commands, VK_STENCIL_FACE_FRONT_AND_BACK, render[D3DRS_STENCILWRITEMASK] & 0xFF);
		vk.CmdSetStencilReference(commands, VK_STENCIL_FACE_FRONT_AND_BACK, render[D3DRS_STENCILREF] & 0xFF);

		// The alpha test counts in the steps that the picture has.
		const Picture* const target = m_targets.colours[0].picture;
		const u32 reference = render[D3DRS_ALPHAREF] & 0xFF;
		shader::PixelNumbers numbers = {255, float(reference)};
		switch (target ? target->GetFormat().plain : VK_FORMAT_UNDEFINED)
		{
		case VK_FORMAT_R16G16B16A16_SFLOAT:
		case VK_FORMAT_R32G32B32A32_SFLOAT:
			numbers = {1, float(reference) / 255};
			break;
		case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
		case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
			numbers = {1023, float(reference << 2 | reference >> 6)};
			break;
		default:
			break;
		}
		vk.CmdPushConstants(commands, m_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(numbers), &numbers);
	}

	Space Painter::TakeConstants(const Program& program, const Constants& constants)
	{
		const std::vector<u8>& used = program.Constants();
		const Space space = g_work.Take(u32(used.size() * sizeof(constants.values[0])),
			u32(std::max<VkDeviceSize>(g_chip.properties.limits.minUniformBufferOffsetAlignment, 16)));
		float (*to)[4] = reinterpret_cast<float (*)[4]>(space.data);
		for (const u8 number : used)
		{
			memcpy(to++, constants.values[number], sizeof(*to));
		}
		return space;
	}

	void Painter::SetConstants(const Program& vertex, const Program& pixel)
	{
		const bool isNewVertex = m_state.vertexConstants.isChanged || m_vertex != &vertex || !m_constantSet;
		const bool isNewPixel = m_state.pixelConstants.isChanged || m_pixel != &pixel || !m_constantSet;
		if (!isNewVertex && !isNewPixel)
		{
			return;
		}
		m_state.vertexConstants.isChanged = m_state.pixelConstants.isChanged = false;
		if (g_ways.eachConstants)
		{
			// (a new batch has both to give anew)
			m_constantSpaces[0] = isNewVertex ? TakeConstants(vertex, m_state.vertexConstants) : m_constantSpaces[0];
			m_constantSpaces[1] = isNewPixel ? TakeConstants(pixel, m_state.pixelConstants) : m_constantSpaces[1];
			m_constantSet = g_work.TakeConstantSet(ConstantsLayout(), m_constantSpaces);
			vk.CmdBindDescriptorSets(
				g_work.Commands(), VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 0, 1, &m_constantSet, 0, nullptr);
			return;
		}
		Space spaces[2] = {};
		if (isNewVertex)
		{
			spaces[0] = TakeConstants(vertex, m_state.vertexConstants);
		}
		if (isNewPixel)
		{
			spaces[1] = TakeConstants(pixel, m_state.pixelConstants);
		}
		// Both lie in the same buffer; when a new one is begun the other goes there too.
		const VkDescriptorSet set = isNewPixel ? spaces[1].constants : spaces[0].constants;
		if (spaces[0].constants != set && (isNewVertex || set != m_constantSet))
		{
			spaces[0] = TakeConstants(vertex, m_state.vertexConstants);
		}
		if (spaces[1].constants != set && set != m_constantSet)
		{
			spaces[1] = TakeConstants(pixel, m_state.pixelConstants);
		}
		for (int i = 0; i < 2; ++i)
		{
			m_constantsAt[i] = spaces[i].constants ? u32(spaces[i].at) : m_constantsAt[i];
		}
		m_constantSet = set;
		vk.CmdBindDescriptorSets(
			g_work.Commands(), VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 0, 1, &set, 2, m_constantsAt);
	}

	// ---- textures

	bool Painter::TextureKey::operator==(const TextureKey& other) const
	{
		return count == other.count && !memcmp(textures.data(), other.textures.data(), count * sizeof(textures[0]));
	}

	size_t Painter::TextureKeyHash::operator()(const TextureKey& key) const
	{
		u64 sum = key.count;
		for (u32 i = 0; i < key.count; ++i)
		{
			sum = (sum ^ u64(key.textures[i].imageView)) * 0x9E3779B97F4A7C15ull;
			sum = (sum ^ sum >> 29 ^ u64(key.textures[i].sampler)) * 0xBF58476D1CE4E5B9ull;
		}
		return sum ^ sum >> 32;
	}

	void Painter::SetTextures(const Program& pixel)
	{
		TextureKey key;
		memset(&key, 0, sizeof(key));
		for (u32 used = pixel.Samplers(); used; used &= used - 1)
		{
			static const Kind kKinds[] = {Kind::k2D, Kind::k2D, Kind::kCube, Kind::kVolume};
			const u32 sampler = u32(__builtin_ctz(used));
			const Kind kind = kKinds[int(pixel.Kinds()[sampler])];
			const PictureStore* const store = m_state.textures[sampler].store;
			Picture* picture = store ? store->GetPicture() : nullptr;
			const bool isOwnDepth = picture && picture == m_targets.depth.picture && !m_isDepthRead;
			if (!picture || picture->GetKind() != kind || isOwnDepth || picture->use != Use::kRead)
			{
				picture = &EmptyPicture(kind);
			}
			picture->lastBatch = g_work.Now();
			const DWORD* const states = m_state.samplers[sampler];
			const bool isCompared = store && store->GetFormat().isCompared && kind != Kind::kVolume;
			VkDescriptorImageInfo& info = key.textures[key.count++];
			info.sampler = FindSampler(states, isCompared, isCompared || picture->GetFormat().canSmooth,
				kind == Kind::kCube, picture->Levels());
			info.imageView = picture->ReadView(states[D3DSAMP_SRGBTEXTURE] & 1);
			info.imageLayout = LayoutOf(*picture, Use::kRead);
		}
		if (!key.count)
		{
			return;
		}
		VkDescriptorSet& set = m_textureSets[key];
		if (!set)
		{
			set = g_work.TakeSet(TexturesLayout(key.count));
			Count(Counter::kSetsMade);
			VkWriteDescriptorSet writes[shader::kSamplers] = {};
			for (u32 i = 0; i < key.count; ++i)
			{
				writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
				writes[i].dstSet = set;
				writes[i].dstBinding = i;
				writes[i].descriptorCount = 1;
				writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
				writes[i].pImageInfo = &key.textures[i];
			}
			vk.UpdateDescriptorSets(g_chip.device, key.count, writes, 0, nullptr);
		}
		if (set != m_textureSet)
		{
			m_textureSet = set;
			vk.CmdBindDescriptorSets(
				g_work.Commands(), VK_PIPELINE_BIND_POINT_GRAPHICS, m_layout, 1, 1, &set, 0, nullptr);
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
		VkBuffer buffers[kStreams + 1];
		VkDeviceSize offsets[kStreams + 1];
		for (u32 i = 0; i <= kStreams; ++i)
		{
			buffers[i] = s_zeroes.buffer;
			offsets[i] = s_zeroes.at;
		}
		if (drawing.vertices)
		{
			const u32 size = drawing.vertexCount * drawing.stride;
			const Space space = g_work.Take(size);
			memcpy(space.data, drawing.vertices, size);
			buffers[0] = space.buffer;
			offsets[0] = space.at;
		}
		else
		{
			for (u32 i = 0; i < kStreams; ++i)
			{
				const Stream& stream = m_state.streams[i];
				if (m_state.declaration->streams >> i & 1 && stream.buffer && stream.buffer->GetRoom().data)
				{
					buffers[i] = stream.buffer->GetRoom().buffer;
					offsets[i] = stream.buffer->GetRoom().at + stream.offset;
					stream.buffer->lastBatch = g_work.Now();
				}
			}
		}
		vk.CmdBindVertexBuffers(g_work.Commands(), 0, kStreams + 1, buffers, offsets);
	}

	// ---- drawing

	bool Painter::ShowsPixels(const Program& pixel) const
	{
		if (pixel.ChangesShape() || m_state.render[D3DRS_ALPHATESTENABLE] || g_ways.needsColour)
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
		const Program& pixel = ShowsPixels(*pixelShader->program) ? *pixelShader->program : NoPixels();
		const bool isNewPixel = m_pixel != &pixel;
		if (m_state.changes & (kTexturesChanged | kPipelineChanged) || isNewPixel || !m_isInPass)
		{
			MakeReadable(pixel);
		}
		if (!m_isInPass)
		{
			BeginPass();
		}
		if (m_state.changes & (kPipelineChanged | kTexturesChanged) || isNewPixel || m_vertex != &vertex ||
			!m_pipeline || drawing.vertices || m_pipelineState.primitive != drawing.kind)
		{
			ChoosePipeline(drawing, vertex, pixel);
		}
		if (!m_pipeline)
		{
			return false;
		}
		if (m_state.changes & kViewportChanged)
		{
			SetViewport();
		}
		if (m_state.changes & kNumbersChanged)
		{
			SetNumbers();
		}
		SetConstants(vertex, pixel);
		if (m_state.changes & kTexturesChanged || isNewPixel || !m_textureSet)
		{
			SetTextures(pixel);
		}
		if (m_state.changes & kStreamsChanged || drawing.vertices)
		{
			SetStreams(drawing);
		}
		if (m_state.changes & kIndicesChanged && drawing.isIndexed && !drawing.indices && m_state.indices)
		{
			IndexBuffer9& indices = *m_state.indices.Get();
			if (!indices.GetRoom().data)
			{
				return false;
			}
			vk.CmdBindIndexBuffer(g_work.Commands(), indices.GetRoom().buffer, indices.GetRoom().at, indices.Type());
			indices.lastBatch = g_work.Now();
			m_state.changes &= ~kIndicesChanged;
		}
		m_state.changes &= kIndicesChanged; // (what was drawn without indices leaves those for later)
		m_vertex = &vertex;
		m_pixel = &pixel;
		if (drawing.vertices)
		{
			m_state.changes |= kStreamsChanged | kPipelineChanged; // the next thing has its own again
		}
		return true;
	}

	void Painter::Draw(const Drawing& drawing)
	{
		if (!drawing.count || !Prepare(drawing))
		{
			return;
		}
		Count(Counter::kDraws);
		++m_passDraws;
		const VkCommandBuffer commands = g_work.Commands();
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
		const u32 vertices = VerticesOf(drawing.kind, drawing.count);
		if (!drawing.isIndexed)
		{
			vk.CmdDraw(commands, vertices, instances, u32(drawing.firstVertex), 0);
			return;
		}
		if (drawing.indices)
		{
			const u32 size = vertices * (drawing.indexType == VK_INDEX_TYPE_UINT32 ? 4 : 2);
			const Space space = g_work.Take(size);
			memcpy(space.data, drawing.indices, size);
			vk.CmdBindIndexBuffer(commands, space.buffer, space.at, drawing.indexType);
			m_state.changes |= kIndicesChanged;
		}
		else if (!m_state.indices)
		{
			return;
		}
		vk.CmdDrawIndexed(commands, vertices, instances, drawing.firstIndex, drawing.firstVertex, 0);
	}

	// ---- counting pixels

	void Painter::Begin(Query9& query)
	{
		m_queries.push_back(&query);
		if (m_isInPass)
		{
			query.Start(g_work.Commands());
		}
	}

	void Painter::End(Query9& query)
	{
		const auto found = std::find(m_queries.begin(), m_queries.end(), &query);
		if (found != m_queries.end())
		{
			if (m_isInPass)
			{
				query.Stop(g_work.Commands());
			}
			m_queries.erase(found);
		}
	}

	// ---- samplers

	namespace
	{
		VkSamplerAddressMode AddressOf(DWORD address)
		{
			switch (address)
			{
			case D3DTADDRESS_MIRROR:
				return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
			case D3DTADDRESS_CLAMP:
			case D3DTADDRESS_MIRRORONCE: // (needs an extension; the game doesn't use it)
				return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
			case D3DTADDRESS_BORDER:
				return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
			default:
				return VK_SAMPLER_ADDRESS_MODE_REPEAT;
			}
		}

		// The nearest of the three that every driver has.
		VkBorderColor BorderOf(D3DCOLOR colour)
		{
			return (colour & 0xFFFFFF) == 0xFFFFFF ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE
				   : colour >> 24                  ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK
												   : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
		}

		VkSampler MakeSampler(const DWORD* states, bool isCompared, bool canSmooth, bool isCube, bool hasLevels)
		{
			VkSamplerCreateInfo info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
			info.minFilter =
				canSmooth && states[D3DSAMP_MINFILTER] > D3DTEXF_POINT ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
			info.magFilter =
				canSmooth && states[D3DSAMP_MAGFILTER] > D3DTEXF_POINT ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
			info.mipmapMode = canSmooth && states[D3DSAMP_MIPFILTER] > D3DTEXF_POINT ? VK_SAMPLER_MIPMAP_MODE_LINEAR
																					 : VK_SAMPLER_MIPMAP_MODE_NEAREST;
			info.addressModeU = isCube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : AddressOf(states[D3DSAMP_ADDRESSU]);
			info.addressModeV = isCube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : AddressOf(states[D3DSAMP_ADDRESSV]);
			info.addressModeW = isCube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : AddressOf(states[D3DSAMP_ADDRESSW]);
			info.compareEnable = isCompared;
			info.compareOp = isCompared ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_ALWAYS;
			info.borderColor = BorderOf(states[D3DSAMP_BORDERCOLOR]);
			if (states[D3DSAMP_MIPFILTER] && hasLevels)
			{
				const VkPhysicalDeviceLimits& limits = g_chip.properties.limits;
				const float most = std::min(float(states[D3DSAMP_MAXANISOTROPY]), limits.maxSamplerAnisotropy);
				info.anisotropyEnable = canSmooth && states[D3DSAMP_MINFILTER] == D3DTEXF_ANISOTROPIC &&
										g_chip.features.samplerAnisotropy && most > 1;
				info.maxAnisotropy = info.anisotropyEnable ? most : 1;
				info.mipLodBias = std::clamp(
					FloatOf(states[D3DSAMP_MIPMAPLODBIAS]), -limits.maxSamplerLodBias, limits.maxSamplerLodBias);
				info.minLod = float(states[D3DSAMP_MAXMIPLEVEL]);
				info.maxLod = std::max(16.f, info.minLod);
			}
			else
			{
				info.maxLod = 0.25f; // (0 would take the choice between the two filters away)
			}
			VkSampler sampler = VK_NULL_HANDLE;
			Check(vk.CreateSampler(g_chip.device, &info, nullptr, &sampler), "vkCreateSampler");
			return sampler;
		}
	} // namespace

	VkSampler FindSampler(const DWORD* states, bool isCompared, bool canSmooth, bool isCube, u32 levels)
	{
		const bool hasLevels = levels > 1;
		const u64 filters = states[D3DSAMP_ADDRESSU] | states[D3DSAMP_ADDRESSV] << 3 | states[D3DSAMP_ADDRESSW] << 6 |
							states[D3DSAMP_MINFILTER] << 9 | states[D3DSAMP_MAGFILTER] << 12 |
							states[D3DSAMP_MIPFILTER] << 15 | states[D3DSAMP_MAXANISOTROPY] << 18 |
							states[D3DSAMP_MAXMIPLEVEL] << 24 | u32(isCompared) << 28 | u32(isCube) << 29 |
							u32(hasLevels) << 30 | u32(canSmooth) << 31;

		struct Key
		{
			u64 filters, numbers;

			bool operator==(const Key& other) const { return filters == other.filters && numbers == other.numbers; }
		};

		struct Hash
		{
			size_t operator()(const Key& key) const
			{
				return (key.filters ^ key.numbers << 21) * 0x9E3779B97F4A7C15ull >> 16;
			}
		};

		static std::unordered_map<Key, VkSampler, Hash> s_samplers;
		const Key key = {filters, u64(states[D3DSAMP_BORDERCOLOR]) << 32 | states[D3DSAMP_MIPMAPLODBIAS]};
		VkSampler& sampler = s_samplers[key];
		if (!sampler)
		{
			sampler = MakeSampler(states, isCompared, canSmooth, isCube, hasLevels);
		}
		return sampler;
	}

	Picture& EmptyPicture(Kind kind)
	{
		static std::array<std::unique_ptr<Picture>, 3> s_pictures;
		std::unique_ptr<Picture>& picture = s_pictures[int(kind)];
		if (!picture)
		{
			picture = std::make_unique<Picture>(FormatOf(D3DFMT_A8R8G8B8), kind, Extent{1, 1, 1}, 1, false);
			const VkClearColorValue black = {{0, 0, 0, 1}};
			const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, picture->Layers()};
			const VkCommandBuffer commands = g_device9->GetPainter().CommandsToFill(*picture);
			vk.CmdClearColorImage(commands, picture->Image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
			g_device9->GetPainter().Filled(*picture);
		}
		return *picture;
	}
} // namespace justvk
