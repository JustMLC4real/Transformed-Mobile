// The user default material SeDecalManager::RenderTaskOnCreateObjects registers: the material description (the shader, its
// constant buffers and the material) and the D3D9 vertex and pixel shader code, sizes in front.
#include "SeDecalShaders.h"

// sedecalmaterial_dynamic.material
unsigned int _sedecalmaterial_dynamic_material_cpu_size = 0x700;  // 0x00B063E0
unsigned int _sedecalmaterial_dynamic_material_gpu_size = 0x400;  // 0x00B063E4
__declspec(align(16)) unsigned char _sedecalmaterial_dynamic_material_cpu_ptr[0x700] =
{
#include "program_tables/g_SeDecalMaterial_Data.inc"
};  // 0x00B063F0
__declspec(align(16)) unsigned char _sedecalmaterial_dynamic_material_gpu_ptr[0x400] =
{
#include "program_tables/g_SeDecalMaterial_Data2.inc"
};  // 0x00B06AF0
