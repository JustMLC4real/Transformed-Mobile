// The user default material SeDecalManager::RenderTaskOnCreateObjects registers: the material description (the shader, its
// constant buffers and the material) and the D3D9 vertex and pixel shader code, sizes in front.
#include "SeDecalShaders.h"

// sedecalmaterial_dynamic.material
unsigned int g_SeDecalMaterial_Size = 0x700;  // 0x00B063E0
unsigned int g_SeDecalMaterial_Size2 = 0x400;  // 0x00B063E4
__declspec(align(16)) unsigned char g_SeDecalMaterial_Data[0x700] =
{
#include "program_tables/g_SeDecalMaterial_Data.inc"
};  // 0x00B063F0
__declspec(align(16)) unsigned char g_SeDecalMaterial_Data2[0x400] =
{
#include "program_tables/g_SeDecalMaterial_Data2.inc"
};  // 0x00B06AF0
