// Direct3D 9's device, made of Vulkan: IDirect3DDevice9 with only what the game uses of it.
#pragma once
#include "painter.h"
#include "state9.h"
#include <memory>

namespace justvk
{
	class Screen;

	// For a method that the game doesn't use: told once in the log.
	HRESULT Refuse(const char* method);

	class Device9 final : public Counted<IDirect3DDevice9>
	{
	public:
		Device9(IDirect3D9* parent, HWND window, const D3DPRESENT_PARAMETERS& parameters);

		// ---- for the resources

		// Where to put commands that fill all or a part of a picture, which is made ready for that; Filled ends it.
		VkCommandBuffer CommandsToFill(Picture& picture);
		void Filled(Picture& picture);
		// The same for a copy from or to a picture that was drawn to.
		VkCommandBuffer CommandsToCopy(Picture& picture, Use use);
		// ready: told when it is done; may be null.
		void Submit(VkSemaphore ready = VK_NULL_HANDLE);
		void WaitFor(u64 batch);
		// Sends off what there is as soon as no step of drawing would be cut in two by that.
		void SendWhenCalm();

		Painter& GetPainter() { return m_painter; }

		Screen& GetScreen() { return *m_screen; }

		const D3DPRESENT_PARAMETERS& Parameters() const { return m_parameters; }

		void ForgetBuffer(const BufferStore& buffer) { m_painter.ForgetBuffer(buffer); }

		// ---- the device

		HRESULT TestCooperativeLevel() override { return D3D_OK; }

		UINT GetAvailableTextureMem() override;

		HRESULT EvictManagedResources() override { return D3D_OK; }

		HRESULT GetDirect3D(IDirect3D9** out) override;
		HRESULT GetDeviceCaps(D3DCAPS9* out) override;
		HRESULT GetDisplayMode(UINT, D3DDISPLAYMODE* out) override;
		HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out) override;
		HRESULT GetSwapChain(UINT index, IDirect3DSwapChain9** out) override;

		UINT GetNumberOfSwapChains() override { return 1; }

		HRESULT Reset(D3DPRESENT_PARAMETERS* parameters) override;
		HRESULT Present(const RECT* from, const RECT* to, HWND window, const RGNDATA* changed) override;
		HRESULT GetBackBuffer(UINT, UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** out) override;

		HRESULT BeginScene() override { return D3D_OK; }

		HRESULT EndScene() override { return D3D_OK; }

		// ---- making things

		HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
			IDirect3DTexture9** out, HANDLE*) override;
		HRESULT CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format,
			D3DPOOL pool, IDirect3DVolumeTexture9** out, HANDLE*) override;
		HRESULT CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
			IDirect3DCubeTexture9** out, HANDLE*) override;
		HRESULT CreateVertexBuffer(
			UINT size, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out, HANDLE*) override;
		HRESULT CreateIndexBuffer(
			UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** out, HANDLE*) override;
		HRESULT CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD,
			WINBOOL, IDirect3DSurface9** out, HANDLE*) override;
		HRESULT CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE samples, DWORD,
			WINBOOL, IDirect3DSurface9** out, HANDLE*) override;
		HRESULT CreateOffscreenPlainSurface(
			UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** out, HANDLE*) override;
		HRESULT CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** out) override;
		HRESULT CreateVertexShader(const DWORD* words, IDirect3DVertexShader9** out) override;
		HRESULT CreatePixelShader(const DWORD* words, IDirect3DPixelShader9** out) override;
		HRESULT CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** out) override;

		// ---- copying

		HRESULT UpdateTexture(IDirect3DBaseTexture9* from, IDirect3DBaseTexture9* to) override;
		HRESULT GetRenderTargetData(IDirect3DSurface9* from, IDirect3DSurface9* to) override;
		HRESULT StretchRect(IDirect3DSurface9* from, const RECT* fromRect, IDirect3DSurface9* to, const RECT* toRect,
			D3DTEXTUREFILTERTYPE filter) override;
		HRESULT ColorFill(IDirect3DSurface9* surface, const RECT* rect, D3DCOLOR colour) override;

		// ---- the state

		HRESULT SetRenderTarget(DWORD index, IDirect3DSurface9* surface) override;
		HRESULT GetRenderTarget(DWORD index, IDirect3DSurface9** out) override;
		HRESULT SetDepthStencilSurface(IDirect3DSurface9* surface) override;
		HRESULT GetDepthStencilSurface(IDirect3DSurface9** out) override;
		HRESULT SetViewport(const D3DVIEWPORT9* viewport) override;
		HRESULT GetViewport(D3DVIEWPORT9* out) override;
		HRESULT SetScissorRect(const RECT* rect) override;
		HRESULT GetScissorRect(RECT* out) override;
		HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value) override;
		HRESULT GetRenderState(D3DRENDERSTATETYPE state, DWORD* out) override;
		HRESULT SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) override;
		HRESULT GetTexture(DWORD stage, IDirect3DBaseTexture9** out) override;
		HRESULT SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) override;
		HRESULT GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* out) override;
		HRESULT SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration) override;
		HRESULT GetVertexDeclaration(IDirect3DVertexDeclaration9** out) override;
		HRESULT SetFVF(DWORD fvf) override;
		HRESULT SetVertexShader(IDirect3DVertexShader9* shader) override;
		HRESULT GetVertexShader(IDirect3DVertexShader9** out) override;
		HRESULT SetPixelShader(IDirect3DPixelShader9* shader) override;
		HRESULT GetPixelShader(IDirect3DPixelShader9** out) override;
		HRESULT SetVertexShaderConstantF(UINT first, const float* data, UINT count) override;
		HRESULT GetVertexShaderConstantF(UINT first, float* data, UINT count) override;
		HRESULT SetPixelShaderConstantF(UINT first, const float* data, UINT count) override;
		HRESULT GetPixelShaderConstantF(UINT first, float* data, UINT count) override;
		HRESULT SetStreamSource(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) override;
		HRESULT GetStreamSource(UINT stream, IDirect3DVertexBuffer9** out, UINT* offset, UINT* stride) override;
		HRESULT SetStreamSourceFreq(UINT stream, UINT frequency) override;
		HRESULT GetStreamSourceFreq(UINT stream, UINT* out) override;
		HRESULT SetIndices(IDirect3DIndexBuffer9* buffer) override;
		HRESULT GetIndices(IDirect3DIndexBuffer9** out) override;

		// ---- drawing

		HRESULT Clear(
			DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float depth, DWORD stencil) override;
		HRESULT DrawPrimitive(D3DPRIMITIVETYPE kind, UINT firstVertex, UINT count) override;
		HRESULT DrawIndexedPrimitive(
			D3DPRIMITIVETYPE kind, INT firstVertex, UINT, UINT, UINT firstIndex, UINT count) override;
		HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE kind, UINT count, const void* vertices, UINT stride) override;
		HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE kind, UINT, UINT vertexCount, UINT count, const void* indices,
			D3DFORMAT format, const void* vertices, UINT stride) override;

#include "unused9.inl" // the methods that the game doesn't use

	private:
		void SetDefaults();
		void MakeBackBuffer();
		template <class Texture, class Interface>
		HRESULT MakeTexture(const PictureInfo& info, Interface** out);
		HRESULT MakeSurface(const PictureInfo& info, IDirect3DSurface9** out);
		bool SetSignal(DWORD sampler, DWORD value);

		IDirect3D9* const m_parent;
		const HWND m_window;
		D3DPRESENT_PARAMETERS m_parameters;
		State m_state;
		Painter m_painter;
		std::unique_ptr<Screen> m_screen;
		Held<Surface9> m_backBuffer;
		std::unordered_map<DWORD, std::unique_ptr<Held<VertexDeclaration9>>> m_fvfs;
		bool m_isSending = false;

	public:
		// SlSceneLazyCopy.cpp in the game: 'W' notes whether anything reads the picture that the scene is copied to,
		// 'L' makes that copy when something does.
		char sceneWatch = 0;
		bool wasSceneRead = false;
	};

	// There is one at a time.
	extern Device9* g_device9;

	class Query9 final : public Counted<IDirect3DQuery9>
	{
	public:
		Query9(Device9* device, D3DQUERYTYPE type) : m_device(device), m_type(type) {}

		~Query9();

		HRESULT GetDevice(IDirect3DDevice9** out) override { return Give(m_device, out); }

		D3DQUERYTYPE GetType() override { return m_type; }

		DWORD GetDataSize() override { return m_type == D3DQUERYTYPE_EVENT ? sizeof(WINBOOL) : sizeof(DWORD); }

		HRESULT Issue(DWORD flags) override;
		HRESULT GetData(void* data, DWORD size, DWORD flags) override;

		// Vulkan counts within a step at most: the painter starts and stops a count with each.
		void Start(VkCommandBuffer commands);
		void Stop(VkCommandBuffer commands);

	private:
		struct Count
		{
			VkQueryPool pool;
			u32 index;
		};

		bool Add();
		void GiveBack();

		Device9* const m_device;
		const D3DQUERYTYPE m_type;
		u64 m_batch = 0; // in which it ended
		bool m_isOn = false, m_isCounting = false, m_isKnown = false;
		std::vector<Count> m_counts;
		u64 m_sum = 0;
	};
} // namespace justvk
