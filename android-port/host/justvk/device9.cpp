#include "device9.h"
#include "caps9.h"
#include "measure.h"
#include "pass_times.h"
#include "screen.h"
#include <algorithm>
#include <cstring>
#include <deque>

namespace justvk
{
	Device9* g_device9;

	HRESULT Refuse(const char* method)
	{
		static std::vector<const char*> s_told;
		Guard guard(g_deviceLock);
		if (std::find(s_told.begin(), s_told.end(), method) == s_told.end())
		{
			s_told.push_back(method);
			Log("NOT AVAILABLE: Direct3D's %s", method);
		}
		return D3DERR_INVALIDCALL;
	}

	namespace
	{
		constexpr u64 kFramesAhead = 3; // that the game may be, of the graphics chip

		template <class Object, class Interface>
		Object* As(Interface* object)
		{
			return static_cast<Object*>(object);
		}

		// All levels, down to a single pixel.
		u32 LevelsOf(Extent extent, u32 asked)
		{
			const u32 most = 32 - u32(__builtin_clz(std::max({extent.width, extent.height, extent.depth})));
			return asked ? std::min(asked, most) : most;
		}
	} // namespace

	// ---- small objects

	template <class Interface>
	HRESULT Shader9<Interface>::GetDevice(IDirect3DDevice9** out)
	{
		return Give(m_device, out);
	}

	template class Shader9<IDirect3DVertexShader9>;
	template class Shader9<IDirect3DPixelShader9>;

	VertexDeclaration9::VertexDeclaration9(Device9* device, const D3DVERTEXELEMENT9* elements) : m_device(device)
	{
		constexpr WORD kEnd = 0xFF;
		VertexLayout parts;
		for (; elements->Stream != kEnd; ++elements)
		{
			m_elements.push_back(*elements);
			if (elements->Type == D3DDECLTYPE_UNUSED)
			{
				continue;
			}
			if (elements->Stream >= kStreams)
			{
				Log("NOT AVAILABLE: vertices from stream %u", elements->Stream);
				continue;
			}
			parts.push_back({elements->Offset, u8(elements->Stream), elements->Type,
				{shader::Usage(elements->Usage), elements->UsageIndex}});
			streams |= 1 << elements->Stream;
		}
		m_elements.push_back(*elements);
		layout = NumberOf(parts);
	}

	HRESULT VertexDeclaration9::GetDevice(IDirect3DDevice9** out)
	{
		return Give(m_device, out);
	}

	HRESULT VertexDeclaration9::GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count)
	{
		if (out)
		{
			std::copy(m_elements.begin(), m_elements.end(), out);
		}
		*count = UINT(m_elements.size());
		return D3D_OK;
	}

	// ---- the device

	Device9::Device9(IDirect3D9* parent, HWND window, const D3DPRESENT_PARAMETERS& parameters)
		: m_parent(parent), m_window(window), m_parameters(parameters), m_painter(m_state)
	{
		g_device9 = this;
		StartMeasuring();
		g_work.Start(ConstantsLayout());
		StartPipelines();
		m_screen = std::make_unique<Screen>(*this, window);
		SetDefaults();
		MakeBackBuffer();
	}

	void Device9::SetDefaults()
	{
		memset(m_state.render, 0, sizeof(m_state.render));
		DWORD* const render = m_state.render;
		render[D3DRS_ZENABLE] = TRUE;
		render[D3DRS_FILLMODE] = D3DFILL_SOLID;
		render[D3DRS_ZWRITEENABLE] = TRUE;
		render[D3DRS_SRCBLEND] = render[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
		render[D3DRS_DESTBLEND] = render[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
		render[D3DRS_BLENDOP] = render[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
		render[D3DRS_CULLMODE] = D3DCULL_CCW;
		render[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
		render[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
		for (const D3DRENDERSTATETYPE state : {D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS,
				 D3DRS_CCW_STENCILFAIL, D3DRS_CCW_STENCILZFAIL, D3DRS_CCW_STENCILPASS})
		{
			render[state] = D3DSTENCILOP_KEEP;
		}
		render[D3DRS_STENCILFUNC] = render[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
		render[D3DRS_STENCILMASK] = render[D3DRS_STENCILWRITEMASK] = 0xFFFFFFFF;
		render[D3DRS_BLENDFACTOR] = 0xFFFFFFFF;
		for (const D3DRENDERSTATETYPE state :
			{D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3})
		{
			render[state] = 15;
		}
		memset(m_state.samplers, 0, sizeof(m_state.samplers));
		for (DWORD(&sampler)[kSamplerStates] : m_state.samplers)
		{
			sampler[D3DSAMP_ADDRESSU] = sampler[D3DSAMP_ADDRESSV] = sampler[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
			sampler[D3DSAMP_MAGFILTER] = sampler[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
			sampler[D3DSAMP_MAXANISOTROPY] = 1;
		}
		memset(m_state.vertexConstants.values, 0, sizeof(m_state.vertexConstants.values));
		memset(m_state.pixelConstants.values, 0, sizeof(m_state.pixelConstants.values));
		m_state.changes = kAllChanged;
	}

	// The game draws its frame into this. The screen shows it.
	void Device9::MakeBackBuffer()
	{
		const u32 width = std::max(m_parameters.BackBufferWidth, 1u),
				  height = std::max(m_parameters.BackBufferHeight, 1u);
		m_parameters.BackBufferCount = std::max(m_parameters.BackBufferCount, 1u);
		const PictureInfo info = {
			m_parameters.BackBufferFormat, Kind::k2D, {width, height, 1}, 1, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT};
		m_backBuffer.Set(new Surface9(this, nullptr, new PictureStore(info), 0, 0));
		m_screen->SetPicture(*m_backBuffer.Get());
		SetRenderTarget(0, m_backBuffer.Get());
	}

	// ---- commands

	VkCommandBuffer Device9::CommandsToFill(Picture& picture)
	{
		// What the batch didn't use yet can be filled before it all, without cutting a step in two.
		m_painter.ClearNow(picture);
		const bool isUsed = picture.lastBatch == g_work.Now();
		if (isUsed)
		{
			m_painter.EndPass();
		}
		const VkCommandBuffer commands = isUsed ? g_work.Commands() : g_work.Before();
		Barriers barriers;
		barriers.Add(picture, Use::kCopyTo);
		barriers.Record(commands);
		return commands;
	}

	void Device9::Filled(Picture& picture)
	{
		Barriers barriers;
		barriers.Add(picture, Use::kRead);
		barriers.Record(picture.lastBatch == g_work.Now() ? g_work.Commands() : g_work.Before());
	}

	VkCommandBuffer Device9::CommandsToCopy(Picture& picture, Use use)
	{
		m_painter.ClearNow(picture);
		m_painter.EndPass();
		Barriers barriers;
		barriers.Add(picture, use);
		barriers.Record(g_work.Commands());
		picture.lastBatch = g_work.Now();
		m_painter.Written(picture);
		return g_work.Commands();
	}

	void Device9::Submit(VkSemaphore ready)
	{
		m_painter.EndPass();
		g_work.Submit(m_screen->TakeWait(), ready);
		m_painter.StartBatch();
		m_isSending = false;
	}

	void Device9::WaitFor(u64 batch)
	{
		if (batch == g_work.Now())
		{
			Submit();
		}
		g_work.Wait(batch);
	}

	void Device9::SendWhenCalm()
	{
		m_isSending = true;
		if (!m_painter.IsDrawing())
		{
			Submit();
		}
	}

	// ---- about the device

	UINT Device9::GetAvailableTextureMem()
	{
		constexpr UINT kPlenty = 1024u << 20;
		return kPlenty;
	}

	HRESULT Device9::GetDirect3D(IDirect3D9** out)
	{
		return Give(m_parent, out);
	}

	HRESULT Device9::GetDeviceCaps(D3DCAPS9* out)
	{
		FillCaps(*out);
		return D3D_OK;
	}

	HRESULT Device9::GetDisplayMode(UINT, D3DDISPLAYMODE* out)
	{
		return m_parent->GetAdapterDisplayMode(0, out);
	}

	HRESULT Device9::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out)
	{
		*out = {0, D3DDEVTYPE_HAL, m_window, D3DCREATE_HARDWARE_VERTEXPROCESSING};
		return D3D_OK;
	}

	HRESULT Device9::GetSwapChain(UINT index, IDirect3DSwapChain9** out)
	{
		*out = nullptr;
		return index ? D3DERR_INVALIDCALL : Give(m_screen->GetSwapChain(), out);
	}

	HRESULT Device9::Reset(D3DPRESENT_PARAMETERS* parameters)
	{
		Guard guard(g_deviceLock);
		m_painter.EndPass();
		for (DWORD i = 0; i < shader::kSamplers; ++i)
		{
			SetTexture(i, nullptr);
		}
		for (DWORD i = 1; i < kColours; ++i)
		{
			SetRenderTarget(i, nullptr);
		}
		SetDepthStencilSurface(nullptr);
		m_parameters = *parameters;
		SetDefaults();
		MakeBackBuffer();
		*parameters = m_parameters;
		return D3D_OK;
	}

	HRESULT Device9::Present(const RECT*, const RECT*, HWND, const RGNDATA*)
	{
		Guard guard(g_deviceLock);
		m_screen->Show(kFramesAhead);
		KeepPipelines();
		TrimRooms();
		pass_times::EndFrame();
		Report();
		return D3D_OK;
	}

	HRESULT Device9::GetBackBuffer(UINT, UINT index, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out)
	{
		*out = nullptr;
		return index ? D3DERR_INVALIDCALL : Give(m_backBuffer.Get(), out);
	}

	// ---- making things

	template <class Texture, class Interface>
	HRESULT Device9::MakeTexture(const PictureInfo& info, Interface** out)
	{
		*out = nullptr;
		if (!info.extent.width || !info.extent.height || !info.extent.depth || !PictureStore::IsPossible(info))
		{
			return D3DERR_INVALIDCALL;
		}
		Guard guard(g_deviceLock);
		return Give(new Texture(this, info), out);
	}

	HRESULT Device9::CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
		IDirect3DTexture9** out, HANDLE*)
	{
		const Extent extent = {width, height, 1};
		return MakeTexture<Texture9>({format, Kind::k2D, extent, LevelsOf(extent, levels), usage, pool}, out);
	}

	HRESULT Device9::CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage,
		D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture9** out, HANDLE*)
	{
		const Extent extent = {width, height, depth};
		return MakeTexture<VolumeTexture9>({format, Kind::kVolume, extent, LevelsOf(extent, levels), usage, pool}, out);
	}

	HRESULT Device9::CreateCubeTexture(
		UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture9** out, HANDLE*)
	{
		const Extent extent = {edge, edge, 1};
		return MakeTexture<CubeTexture9>({format, Kind::kCube, extent, LevelsOf(extent, levels), usage, pool}, out);
	}

	HRESULT Device9::CreateVertexBuffer(
		UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out, HANDLE*)
	{
		return Give(new VertexBuffer9(this, size, usage, fvf, pool), out);
	}

	HRESULT Device9::CreateIndexBuffer(
		UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** out, HANDLE*)
	{
		return Give(new IndexBuffer9(this, size, usage, format, pool), out);
	}

	HRESULT Device9::MakeSurface(const PictureInfo& info, IDirect3DSurface9** out)
	{
		*out = nullptr;
		if (!info.extent.width || !info.extent.height || !PictureStore::IsPossible(info))
		{
			return D3DERR_INVALIDCALL;
		}
		Guard guard(g_deviceLock);
		return Give(new Surface9(this, nullptr, new PictureStore(info), 0, 0), out);
	}

	HRESULT Device9::CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, WINBOOL,
		IDirect3DSurface9** out, HANDLE*)
	{
		return MakeSurface({format, Kind::k2D, {width, height, 1}, 1, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT}, out);
	}

	HRESULT Device9::CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD,
		WINBOOL, IDirect3DSurface9** out, HANDLE*)
	{
		return MakeSurface({format, Kind::k2D, {width, height, 1}, 1, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT}, out);
	}

	HRESULT Device9::CreateOffscreenPlainSurface(
		UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** out, HANDLE*)
	{
		return MakeSurface({format, Kind::k2D, {width, height, 1}, 1, 0, pool}, out);
	}

	HRESULT Device9::CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** out)
	{
		Guard guard(g_deviceLock);
		return Give(new VertexDeclaration9(this, elements), out);
	}

	HRESULT Device9::CreateVertexShader(const DWORD* words, IDirect3DVertexShader9** out)
	{
		static_assert(sizeof(DWORD) == sizeof(u32));
		Guard guard(g_deviceLock);
		const u32* const own = reinterpret_cast<const u32*>(words);
		return Give(new VertexShader9(this, FindProgram(own), words, shader::CountWords(own)), out);
	}

	HRESULT Device9::CreatePixelShader(const DWORD* words, IDirect3DPixelShader9** out)
	{
		Guard guard(g_deviceLock);
		const u32* const own = reinterpret_cast<const u32*>(words);
		return Give(new PixelShader9(this, FindProgram(own), words, shader::CountWords(own)), out);
	}

	HRESULT Device9::CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** out)
	{
		if (type != D3DQUERYTYPE_EVENT && type != D3DQUERYTYPE_OCCLUSION)
		{
			return D3DERR_NOTAVAILABLE;
		}
		return out ? Give(new Query9(this, type), out) : D3D_OK;
	}

	// ---- copying

	HRESULT Device9::UpdateTexture(IDirect3DBaseTexture9* from, IDirect3DBaseTexture9* to)
	{
		Guard guard(g_deviceLock);
		PictureStore *const source = StoreOf(from), *const target = StoreOf(to);
		if (!source || !target || source->GetPicture() || !target->GetPicture())
		{
			return D3DERR_INVALIDCALL;
		}
		target->Fill(*source);
		return D3D_OK;
	}

	HRESULT Device9::GetRenderTargetData(IDirect3DSurface9* from, IDirect3DSurface9* to)
	{
		Guard guard(g_deviceLock);
		const Surface9* const source = As<Surface9>(from);
		const Surface9* const target = As<Surface9>(to);
		if (!source || !target || !source->GetPicture() || target->GetPicture())
		{
			return D3DERR_INVALIDCALL;
		}
		if (!m_screen->CanUse(source))
		{
			return D3DERR_NOTAVAILABLE;
		}
		target->Store().ReadBack(*source->GetPicture(), source->Level(), source->Layer());
		return D3D_OK;
	}

	HRESULT Device9::StretchRect(IDirect3DSurface9* from, const RECT* fromRect, IDirect3DSurface9* to,
		const RECT* toRect, D3DTEXTUREFILTERTYPE filter)
	{
		Guard guard(g_deviceLock);
		const Surface9* const source = As<Surface9>(from);
		const Surface9* const target = As<Surface9>(to);
		if (!source || !target || !source->GetPicture() || !target->GetPicture() || source == target)
		{
			return D3DERR_INVALIDCALL;
		}
		if (!m_screen->CanUse(source) || !m_screen->CanUse(target))
		{
			return D3DERR_NOTAVAILABLE;
		}
		Picture &a = *source->GetPicture(), &b = *target->GetPicture();
		const Extent aExtent = source->GetExtent(), bExtent = target->GetExtent();
		const RECT aAll = {0, 0, LONG(aExtent.width), LONG(aExtent.height)};
		const RECT bAll = {0, 0, LONG(bExtent.width), LONG(bExtent.height)};
		const RECT aRect = fromRect ? *fromRect : aAll, bRect = toRect ? *toRect : bAll;
		CommandsToCopy(a, Use::kCopyFrom);
		const VkCommandBuffer commands = CommandsToCopy(b, Use::kCopyTo);
		const VkImageAspectFlags aspects = a.GetFormat().aspects & b.GetFormat().aspects;
		const VkImageSubresourceLayers aLayer = {aspects, source->Level(), source->Layer(), 1};
		const VkImageSubresourceLayers bLayer = {aspects, target->Level(), target->Layer(), 1};
		const bool isSameSize = aRect.right - aRect.left == bRect.right - bRect.left &&
								aRect.bottom - aRect.top == bRect.bottom - bRect.top;
		if (isSameSize && a.GetFormat().plain == b.GetFormat().plain)
		{
			const VkImageCopy copy = {aLayer, {aRect.left, aRect.top, 0}, bLayer, {bRect.left, bRect.top, 0},
				{u32(aRect.right - aRect.left), u32(aRect.bottom - aRect.top), 1}};
			vk.CmdCopyImage(commands, a.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.Image(),
				VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
			return D3D_OK;
		}
		VkImageBlit blit = {};
		blit.srcSubresource = aLayer;
		blit.srcOffsets[0] = {aRect.left, aRect.top, 0};
		blit.srcOffsets[1] = {aRect.right, aRect.bottom, 1};
		blit.dstSubresource = bLayer;
		blit.dstOffsets[0] = {bRect.left, bRect.top, 0};
		blit.dstOffsets[1] = {bRect.right, bRect.bottom, 1};
		const bool isSmooth = filter > D3DTEXF_POINT && !a.GetFormat().IsDepth();
		vk.CmdBlitImage(commands, a.Image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, isSmooth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
		return D3D_OK;
	}

	HRESULT Device9::ColorFill(IDirect3DSurface9* surface, const RECT* rect, D3DCOLOR colour)
	{
		Guard guard(g_deviceLock);
		const Surface9* const target = As<Surface9>(surface);
		if (!target || !target->GetPicture() || rect || target->GetPicture()->GetFormat().IsDepth())
		{
			return Refuse("ColorFill of a part");
		}
		if (!m_screen->CanUse(target))
		{
			return D3D_OK;
		}
		Picture& picture = *target->GetPicture();
		const VkClearColorValue value = {{float(colour >> 16 & 0xFF) / 255, float(colour >> 8 & 0xFF) / 255,
			float(colour & 0xFF) / 255, float(colour >> 24) / 255}};
		const VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, target->Level(), 1, target->Layer(), 1};
		vk.CmdClearColorImage(CommandsToCopy(picture, Use::kCopyTo), picture.Image(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
		return D3D_OK;
	}

	// ---- the state

	HRESULT Device9::SetRenderTarget(DWORD index, IDirect3DSurface9* surface)
	{
		Guard guard(g_deviceLock);
		if (index >= kColours || (!index && !surface))
		{
			return D3DERR_INVALIDCALL;
		}
		Surface9* const target = As<Surface9>(surface);
		if (m_state.targets[index].Get() != target)
		{
			if (m_isSending && !index)
			{
				Submit();
			}
			m_state.targets[index].Set(target);
			m_state.changes |= kTargetsChanged;
		}
		if (!index)
		{
			// (Direct3D sets these along)
			const Extent extent = target->GetExtent();
			m_state.viewport = {0, 0, extent.width, extent.height, 0, 1};
			m_state.scissor = {0, 0, LONG(extent.width), LONG(extent.height)};
			m_state.changes |= kViewportChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetRenderTarget(DWORD index, IDirect3DSurface9** out)
	{
		*out = nullptr;
		return index < kColours && m_state.targets[index] ? Give(m_state.targets[index].Get(), out) : D3DERR_NOTFOUND;
	}

	HRESULT Device9::SetDepthStencilSurface(IDirect3DSurface9* surface)
	{
		Guard guard(g_deviceLock);
		if (m_state.depth.Get() != As<Surface9>(surface))
		{
			m_state.depth.Set(As<Surface9>(surface));
			m_state.changes |= kTargetsChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetDepthStencilSurface(IDirect3DSurface9** out)
	{
		*out = nullptr;
		return m_state.depth ? Give(m_state.depth.Get(), out) : D3DERR_NOTFOUND;
	}

	HRESULT Device9::SetViewport(const D3DVIEWPORT9* viewport)
	{
		m_state.viewport = *viewport;
		m_state.changes |= kViewportChanged;
		return D3D_OK;
	}

	HRESULT Device9::GetViewport(D3DVIEWPORT9* out)
	{
		*out = m_state.viewport;
		return D3D_OK;
	}

	HRESULT Device9::SetScissorRect(const RECT* rect)
	{
		m_state.scissor = *rect;
		m_state.changes |= kViewportChanged;
		return D3D_OK;
	}

	HRESULT Device9::GetScissorRect(RECT* out)
	{
		*out = m_state.scissor;
		return D3D_OK;
	}

	HRESULT Device9::SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
	{
		if (u32(state) >= kRenderStates || m_state.render[state] == value)
		{
			return D3D_OK;
		}
		m_state.render[state] = value;
		switch (state)
		{
		case D3DRS_SCISSORTESTENABLE:
			m_state.changes |= kViewportChanged;
			break;
		case D3DRS_DEPTHBIAS:
		case D3DRS_SLOPESCALEDEPTHBIAS:
			m_state.changes |= kNumbersChanged | kPipelineChanged; // (whether there is any)
			break;
		case D3DRS_BLENDFACTOR:
		case D3DRS_STENCILREF:
		case D3DRS_STENCILMASK:
		case D3DRS_ALPHAREF:
			m_state.changes |= kNumbersChanged;
			break;
		case D3DRS_STENCILWRITEMASK:
			m_state.changes |= kNumbersChanged | kPipelineChanged;
			break;
		case D3DRS_SRGBWRITEENABLE:
			m_state.changes |= kTargetsChanged | kPipelineChanged;
			break;
		case D3DRS_COLORWRITEENABLE:
		case D3DRS_COLORWRITEENABLE1:
		case D3DRS_COLORWRITEENABLE2:
		case D3DRS_COLORWRITEENABLE3:
			m_state.changes |= kTargetsChanged | kPipelineChanged; // (WantedTargets looks at these)
			break;
		default:
			m_state.changes |= kPipelineChanged;
			break;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetRenderState(D3DRENDERSTATETYPE state, DWORD* out)
	{
		*out = u32(state) < kRenderStates ? m_state.render[state] : 0;
		return D3D_OK;
	}

	HRESULT Device9::SetTexture(DWORD stage, IDirect3DBaseTexture9* texture)
	{
		if (stage >= shader::kSamplers)
		{
			return D3D_OK; // (of the vertex shaders, which read none)
		}
		State::Texture& slot = m_state.textures[stage];
		if (slot.texture != texture)
		{
			slot.texture = texture;
			slot.store = StoreOf(texture);
			slot.held.Set(LivingOf(texture));
			m_state.changes |= kTexturesChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetTexture(DWORD stage, IDirect3DBaseTexture9** out)
	{
		*out = nullptr;
		return stage < shader::kSamplers ? Give(m_state.textures[stage].texture, out) : D3DERR_INVALIDCALL;
	}

	// What the game's port says by way of a state that nothing else uses with such values. False: it is no such signal.
	bool Device9::SetSignal(DWORD sampler, DWORD value)
	{
		const auto isSignal = [&](char a, char b, char c)
		{
			return (value & 0xFFFFFF) == u32(MAKEFOURCC(a, b, c, 0));
		};
		const char last = char(value >> 24);
		if (isSignal('G', 'E', 'T')) // four texels at once, or one (as drivers on the PC have it too)
		{
			m_state.textures[sampler].isFour = last == '4';
			m_state.changes |= kTexturesChanged;
			return true;
		}
		if (isSignal('S', 'C', 'N')) // the scene's picture read back (SlSceneLazyCopy.cpp)
		{
			if (last == 'E')
			{
				sceneWatch = 0;
				return true;
			}
			sceneWatch = last;
			wasSceneRead = false;
			return true;
		}
		// The water's depth (WaterNodes.cpp): a step ends by itself where it is written after it was read. And the
		// names of the steps, for measuring.
		return isSignal('W', 'T', 'R') || isSignal('T', 'A', 'G');
	}

	HRESULT Device9::SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value)
	{
		if (sampler >= shader::kSamplers || u32(type) >= kSamplerStates)
		{
			return D3D_OK;
		}
		if (type == D3DSAMP_MIPMAPLODBIAS && value && SetSignal(sampler, value))
		{
			const bool isAsked = value == u32(MAKEFOURCC('S', 'C', 'N', 'E'));
			return isAsked && wasSceneRead ? S_FALSE : D3D_OK;
		}
		if (m_state.samplers[sampler][type] != value)
		{
			m_state.samplers[sampler][type] = value;
			m_state.changes |= kTexturesChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* out)
	{
		*out = sampler < shader::kSamplers && u32(type) < kSamplerStates ? m_state.samplers[sampler][type] : 0;
		return D3D_OK;
	}

	HRESULT Device9::SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration)
	{
		if (m_state.declaration.Get() != declaration)
		{
			m_state.declaration.Set(As<VertexDeclaration9>(declaration));
			m_state.changes |= kPipelineChanged | kStreamsChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetVertexDeclaration(IDirect3DVertexDeclaration9** out)
	{
		return Give(m_state.declaration.Get(), out);
	}

	// A place, and sets of coordinates: all that the game asks for in this way.
	HRESULT Device9::SetFVF(DWORD fvf)
	{
		Guard guard(g_deviceLock);
		std::unique_ptr<Held<VertexDeclaration9>>& made = m_fvfs[fvf];
		if (!made)
		{
			static const BYTE kSizes[] = {2, 3, 4, 1}; // numbers in a set, by its two bits
			std::vector<D3DVERTEXELEMENT9> elements;
			const DWORD place = fvf & D3DFVF_POSITION_MASK;
			if ((place != D3DFVF_XYZ && place != D3DFVF_XYZW) || fvf & (D3DFVF_NORMAL | D3DFVF_PSIZE | D3DFVF_SPECULAR))
			{
				return Refuse("SetFVF with other parts");
			}
			WORD at = 0;
			const auto add = [&](BYTE type, BYTE usage, BYTE index, WORD size)
			{
				elements.push_back({0, at, type, D3DDECLMETHOD_DEFAULT, usage, index});
				at = WORD(at + size);
			};
			const WORD numbers = place == D3DFVF_XYZ ? 3 : 4;
			add(BYTE(D3DDECLTYPE_FLOAT1 + numbers - 1), D3DDECLUSAGE_POSITION, 0, WORD(numbers * 4));
			if (fvf & D3DFVF_DIFFUSE)
			{
				add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0, 4);
			}
			for (BYTE i = 0; i < (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT; ++i)
			{
				const WORD size = kSizes[fvf >> (16 + 2 * i) & 3];
				add(BYTE(D3DDECLTYPE_FLOAT1 + size - 1), D3DDECLUSAGE_TEXCOORD, i, WORD(size * 4));
			}
			elements.push_back(D3DDECL_END());
			made = std::make_unique<Held<VertexDeclaration9>>(new VertexDeclaration9(this, elements.data()));
		}
		return SetVertexDeclaration(made->Get());
	}

	HRESULT Device9::SetVertexShader(IDirect3DVertexShader9* shader)
	{
		if (m_state.vertexShader.Get() != shader)
		{
			m_state.vertexShader.Set(As<VertexShader9>(shader));
			m_state.changes |= kPipelineChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetVertexShader(IDirect3DVertexShader9** out)
	{
		return Give(m_state.vertexShader.Get(), out);
	}

	HRESULT Device9::SetPixelShader(IDirect3DPixelShader9* shader)
	{
		if (m_state.pixelShader.Get() != shader)
		{
			m_state.pixelShader.Set(As<PixelShader9>(shader));
			m_state.changes |= kPipelineChanged | kTexturesChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetPixelShader(IDirect3DPixelShader9** out)
	{
		return Give(m_state.pixelShader.Get(), out);
	}

	namespace
	{
		HRESULT SetConstants(Constants& constants, UINT first, const float* data, UINT count)
		{
			if (first + count > std::size(constants.values))
			{
				return D3DERR_INVALIDCALL;
			}
			memcpy(constants.values[first], data, count * sizeof(constants.values[0]));
			constants.isChanged = true;
			return D3D_OK;
		}

		HRESULT GetConstants(const Constants& constants, UINT first, float* data, UINT count)
		{
			if (first + count > std::size(constants.values))
			{
				return D3DERR_INVALIDCALL;
			}
			memcpy(data, constants.values[first], count * sizeof(constants.values[0]));
			return D3D_OK;
		}
	} // namespace

	HRESULT Device9::SetVertexShaderConstantF(UINT first, const float* data, UINT count)
	{
		return SetConstants(m_state.vertexConstants, first, data, count);
	}

	HRESULT Device9::GetVertexShaderConstantF(UINT first, float* data, UINT count)
	{
		return GetConstants(m_state.vertexConstants, first, data, count);
	}

	HRESULT Device9::SetPixelShaderConstantF(UINT first, const float* data, UINT count)
	{
		return SetConstants(m_state.pixelConstants, first, data, count);
	}

	HRESULT Device9::GetPixelShaderConstantF(UINT first, float* data, UINT count)
	{
		return GetConstants(m_state.pixelConstants, first, data, count);
	}

	HRESULT Device9::SetStreamSource(UINT number, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride)
	{
		if (number >= kStreams)
		{
			return buffer ? Refuse("SetStreamSource past the fourth") : D3D_OK;
		}
		Stream& stream = m_state.streams[number];
		if (stream.buffer.Get() != buffer)
		{
			stream.buffer.Set(As<VertexBuffer9>(buffer));
			m_state.changes |= kStreamsChanged;
		}
		if (stream.offset != offset)
		{
			stream.offset = offset;
			m_state.changes |= kStreamsChanged;
		}
		if (stream.stride != stride)
		{
			stream.stride = stride;
			m_state.changes |= kPipelineChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetStreamSource(UINT number, IDirect3DVertexBuffer9** out, UINT* offset, UINT* stride)
	{
		if (number >= kStreams)
		{
			return D3DERR_INVALIDCALL;
		}
		const Stream& stream = m_state.streams[number];
		*offset = stream.offset;
		*stride = stream.stride;
		return Give(stream.buffer.Get(), out);
	}

	HRESULT Device9::SetStreamSourceFreq(UINT number, UINT frequency)
	{
		if (number >= kStreams)
		{
			return D3D_OK;
		}
		if (frequency & D3DSTREAMSOURCE_INSTANCEDATA && (frequency & ~D3DSTREAMSOURCE_INSTANCEDATA) != 1)
		{
			Refuse("SetStreamSourceFreq with more than one instance for each");
		}
		m_state.streams[number].frequency = frequency;
		m_state.changes |= kPipelineChanged;
		return D3D_OK;
	}

	HRESULT Device9::GetStreamSourceFreq(UINT number, UINT* out)
	{
		*out = number < kStreams ? m_state.streams[number].frequency : 1;
		return D3D_OK;
	}

	HRESULT Device9::SetIndices(IDirect3DIndexBuffer9* buffer)
	{
		if (m_state.indices.Get() != buffer)
		{
			m_state.indices.Set(As<IndexBuffer9>(buffer));
			m_state.changes |= kIndicesChanged;
		}
		return D3D_OK;
	}

	HRESULT Device9::GetIndices(IDirect3DIndexBuffer9** out)
	{
		return Give(m_state.indices.Get(), out);
	}

	// ---- drawing

	HRESULT Device9::Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float depth, DWORD stencil)
	{
		Guard guard(g_deviceLock);
		m_painter.Clear(count, rects, flags, colour, depth, stencil);
		return D3D_OK;
	}

	HRESULT Device9::DrawPrimitive(D3DPRIMITIVETYPE kind, UINT firstVertex, UINT count)
	{
		Guard guard(g_deviceLock);
		m_painter.Draw({kind, count, i32(firstVertex), 0, false, nullptr, nullptr, 0, 0, VK_INDEX_TYPE_UINT16});
		return D3D_OK;
	}

	HRESULT Device9::DrawIndexedPrimitive(
		D3DPRIMITIVETYPE kind, INT firstVertex, UINT, UINT, UINT firstIndex, UINT count)
	{
		Guard guard(g_deviceLock);
		m_painter.Draw({kind, count, firstVertex, firstIndex, true, nullptr, nullptr, 0, 0, VK_INDEX_TYPE_UINT16});
		return D3D_OK;
	}

	HRESULT Device9::DrawPrimitiveUP(D3DPRIMITIVETYPE kind, UINT count, const void* vertices, UINT stride)
	{
		Guard guard(g_deviceLock);
		const u32 vertexCount = kind == D3DPT_TRIANGLELIST ? count * 3
								: kind == D3DPT_LINELIST   ? count * 2
								: kind == D3DPT_LINESTRIP  ? count + 1
								: kind == D3DPT_POINTLIST  ? count
														   : count + 2;
		m_painter.Draw({kind, count, 0, 0, false, vertices, nullptr, vertexCount, stride, VK_INDEX_TYPE_UINT16});
		return D3D_OK;
	}

	HRESULT Device9::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE kind, UINT first, UINT vertexCount, UINT count,
		const void* indices, D3DFORMAT format, const void* vertices, UINT stride)
	{
		Guard guard(g_deviceLock);
		m_painter.Draw({kind, count, 0, 0, true, vertices, indices, first + vertexCount, stride,
			format == D3DFMT_INDEX32 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16});
		return D3D_OK;
	}

	// ---- queries

	namespace
	{
		constexpr u32 kQueriesInPool = 256;

		// Places for counts, given back when they have been read.
		struct QueryPlace
		{
			VkQueryPool pool;
			u32 index;
			u64 batch; // that used it last
		};

		std::deque<QueryPlace> s_spareQueries; // the longest ago first
	} // namespace

	bool Query9::Add()
	{
		if (s_spareQueries.empty() || !g_work.IsDone(s_spareQueries.front().batch))
		{
			VkQueryPoolCreateInfo info = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
			info.queryType = VK_QUERY_TYPE_OCCLUSION;
			info.queryCount = kQueriesInPool;
			VkQueryPool pool = VK_NULL_HANDLE;
			if (!Check(vk.CreateQueryPool(g_chip.device, &info, nullptr, &pool), "vkCreateQueryPool"))
			{
				return false;
			}
			for (u32 i = 0; i < kQueriesInPool; ++i)
			{
				s_spareQueries.push_front({pool, i, 0});
			}
		}
		const QueryPlace place = s_spareQueries.front();
		s_spareQueries.pop_front();
		m_counts.push_back({place.pool, place.index});
		vk.CmdResetQueryPool(g_work.Before(), place.pool, place.index, 1);
		return true;
	}

	void Query9::GiveBack()
	{
		for (const Count& count : m_counts)
		{
			s_spareQueries.push_back({count.pool, count.index, g_work.Now()});
		}
		m_counts.clear();
	}

	Query9::~Query9()
	{
		m_device->GetPainter().End(*this);
		GiveBack();
	}

	void Query9::Start(VkCommandBuffer commands)
	{
		if (Add())
		{
			const Count& count = m_counts.back();
			vk.CmdBeginQuery(commands, count.pool, count.index,
				g_chip.features.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
			m_isCounting = true;
		}
	}

	void Query9::Stop(VkCommandBuffer commands)
	{
		if (m_isCounting)
		{
			vk.CmdEndQuery(commands, m_counts.back().pool, m_counts.back().index);
			m_isCounting = false;
		}
	}

	HRESULT Query9::Issue(DWORD flags)
	{
		Guard guard(g_deviceLock);
		if (m_type == D3DQUERYTYPE_EVENT)
		{
			m_batch = g_work.Now();
			return D3D_OK;
		}
		if (flags & D3DISSUE_BEGIN)
		{
			if (m_isOn)
			{
				m_device->GetPainter().End(*this);
			}
			GiveBack(); // (nobody wants those any more)
			m_isOn = true;
			m_isKnown = false;
			m_sum = 0;
			m_device->GetPainter().Begin(*this);
		}
		else if (m_isOn)
		{
			m_device->GetPainter().End(*this);
			m_isOn = false;
			m_batch = g_work.Now();
		}
		return D3D_OK;
	}

	HRESULT Query9::GetData(void* data, DWORD size, DWORD flags)
	{
		Guard guard(g_deviceLock);
		if (m_isOn)
		{
			return S_FALSE;
		}
		if (!g_work.IsDone(m_batch))
		{
			if (m_batch == g_work.Now() && flags & D3DGETDATA_FLUSH)
			{
				m_device->SendWhenCalm();
			}
			return S_FALSE;
		}
		if (m_type == D3DQUERYTYPE_EVENT)
		{
			if (data && size >= sizeof(WINBOOL))
			{
				*static_cast<WINBOOL*>(data) = TRUE;
			}
			return S_OK;
		}
		if (!m_isKnown)
		{
			for (const Count& count : m_counts)
			{
				u64 pixels = 0;
				vk.GetQueryPoolResults(g_chip.device, count.pool, count.index, 1, sizeof(pixels), &pixels,
					sizeof(pixels), VK_QUERY_RESULT_64_BIT);
				m_sum += pixels;
			}
			GiveBack();
			m_isKnown = true;
		}
		if (data && size >= sizeof(DWORD))
		{
			*static_cast<DWORD*>(data) = DWORD(std::min<u64>(m_sum, UINT32_MAX));
		}
		return S_OK;
	}
} // namespace justvk
