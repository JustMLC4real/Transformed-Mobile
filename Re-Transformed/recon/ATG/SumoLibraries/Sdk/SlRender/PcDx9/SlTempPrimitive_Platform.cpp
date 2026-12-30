// End draws it from those buffers: with the primitive's material set (its platform part, the pass,
// the flags), the declaration's Direct3D declaration set on the device (SetVertexDeclaration), then
// the device's DrawIndexedPrimitiveUP with the Direct3D primitive type for the primitive's type, the
// vertex count, the primitive count from the index count (indices per primitive and extra indices),
// 16 or 32 bit indices (2 = 16 bit) and the declaration's stride.
// Begin hands out the two buffers of the primitive.
#include "SlMemory/Common/SlMemory.h"
#include "SlRenderContext.h"
#include "SlRender/Common/SlTempPrimitive.h"
#include "SlRender/Common/SlMaterial2.h"
#include "SlMaterial2_Platform.h"
#include "SlRender/Common/SlVertexDeclaration.h"
#include <d3d9.h>

extern const int g_SlTempPrimitive_D3DPrimitiveType[8] = { 1, 2, 3, 4, 5, 6, 1, 1 };  // 0x00A62110 (by primitive type)
extern const unsigned int g_SlTempPrimitive_D3DPrimitiveCount[7][2] = { { 0, 0 },{ 1, 0 },{ 2, 0 },{ 1, 1 },{ 3, 0 },{ 1, 2 },{ 1, 2 } }; // 0x00A62130 (indices per primitive, extra indices)

#ifdef SASRT_MOBILE
#include "SlSceneShortcuts.h"
// Not in the original: a phone's graphics chip draws in tiles, and first fetches what the target holds, a whole screen of memory
// each time. Where a quad is about to cover all of the target, unblended and untested, the target is cleared instead, which is free.
static void SlTempPrimitive_ForgetTarget(IDirect3DDevice9* device, const void* data, unsigned int count, unsigned int stride)
{
	if ((count != 4 && count != 18) || stride < 8 || !SlSceneShortcut::IsTaken(SlSceneShortcut::kTargetsCleared))
	{
		return;
	}
	float left = 9.0f, top = 9.0f, right = -9.0f, bottom = -9.0f;
	for (unsigned int i = 0; i < count; ++i)
	{
		const float* const v = reinterpret_cast<const float*>(static_cast<const char*>(data) + i * stride);
		left = v[0] < left ? v[0] : left;
		right = v[0] > right ? v[0] : right;
		top = v[1] < top ? v[1] : top;
		bottom = v[1] > bottom ? v[1] : bottom;
	}
	IDirect3DSurface9* target = 0;
	if (left > -1.0f || left < -1.1f || top > -0.9f || top < -1.1f || right < 0.9f || right > 1.1f || bottom < 0.9f || bottom > 1.1f
		|| device->GetRenderTarget(0, &target) != D3D_OK || target == 0)
	{
		return;
	}
	D3DSURFACE_DESC size;
	D3DVIEWPORT9 view;
	RECT scissor = { 1, 1, 0, 0 };  // (the engine always has the test on)
	DWORD state[4] = { 1, 0, 1, 1 };
	target->GetDesc(&size);
	target->Release();
	device->GetViewport(&view);
	if (size.Width < 256 || view.X != 0 || view.Y != 0 || view.Width != size.Width || view.Height != size.Height
		|| right < 1.0f - 1.5f / size.Width || bottom < 1.0f - 1.5f / size.Height || top > -1.0f + 1.5f / size.Height)
	{
		return;
	}
	device->GetRenderState(D3DRS_ALPHABLENDENABLE, &state[0]);
	device->GetRenderState(D3DRS_COLORWRITEENABLE, &state[1]);
	device->GetRenderState(D3DRS_ZENABLE, &state[2]);
	device->GetRenderState(D3DRS_STENCILENABLE, &state[3]);
	device->GetScissorRect(&scissor);
	if (state[0] == 0 && (state[1] & 15) == 15 && state[2] == 0 && state[3] == 0 && scissor.left <= 0 && scissor.top <= 0
		&& scissor.right >= static_cast<LONG>(size.Width) && scissor.bottom >= static_cast<LONG>(size.Height))
	{
		device->Clear(0, 0, D3DCLEAR_TARGET, 0, 1.0f, 0);
	}
}
#endif

void SlTempPrimitive_Platform::Begin(SlRenderContext& context, void** vertices, void** indices)
{
	*vertices = m_pVertices;
	*indices = m_pIndices;
}

void SlTempPrimitive_Platform::End(SlRenderContext& context)
{
	if (m_pPrimitive->m_material.IsValid())
	{
		SlMaterial2_Platform::Set(context, &m_pPrimitive->m_material->m_platform, m_pPrimitive->m_pass, m_pPrimitive->m_passArg, true);
	}
	context.m_pDevice->SetVertexDeclaration(m_pPrimitive->m_declaration->m_platform.m_pDeclaration);
	const int type = g_SlTempPrimitive_D3DPrimitiveType[m_pPrimitive->m_type];
#ifdef SASRT_MOBILE
	SlTempPrimitive_ForgetTarget(context.m_pDevice, m_pVertices, m_pPrimitive->m_vertexCount, m_pPrimitive->m_declaration->GetStreamStride(0));
#endif
	context.m_pDevice->DrawIndexedPrimitiveUP(static_cast<D3DPRIMITIVETYPE>(type), 0, m_pPrimitive->m_vertexCount,
		(m_pPrimitive->m_indexCount - g_SlTempPrimitive_D3DPrimitiveCount[type][1]) / g_SlTempPrimitive_D3DPrimitiveCount[type][0], m_pIndices,
		m_pPrimitive->m_indexSize != 2 ? D3DFMT_INDEX32 : D3DFMT_INDEX16, m_pVertices, m_pPrimitive->m_declaration->GetStreamStride(0));
	if (m_pPrimitive->m_material.IsValid())
	{
		m_pPrimitive->m_material->Unset(context);
	}
}
