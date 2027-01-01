// The byte data of the four user default materials SeMaterialManager registers: the material description
// (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9 vertex and pixel shader
// code, each after its two sizes; the blobs are 16-aligned (the original pads 8 bytes after the sizes).
#include "SeMaterialShaders.h"

unsigned int _sesimple_material_cpu_size = 0xC00u;  // 0x00B06F90
unsigned int _sesimple_material_gpu_size = 0x300u;  // 0x00B06F94
// sesimple.material
__declspec(align(16)) unsigned char _sesimple_material_cpu_ptr[0xC00] =
{
#include "program_tables/g_SeUserDefaultMaterial0_Data.inc"
};  // 0x00B06FA0

__declspec(align(16)) unsigned char _sesimple_material_gpu_ptr[0x300] =
{
#include "program_tables/g_SeUserDefaultMaterial0_Data2.inc"
};  // 0x00B07BA0

unsigned int _sesimpletex_material_cpu_size = 0xC80u;  // 0x00B07EA0
unsigned int _sesimpletex_material_gpu_size = 0x300u;  // 0x00B07EA4
// sesimpletex.material
__declspec(align(16)) unsigned char _sesimpletex_material_cpu_ptr[0xC80] =
{
#include "program_tables/g_SeUserDefaultMaterial1_Data.inc"
};  // 0x00B07EB0

__declspec(align(16)) unsigned char _sesimpletex_material_gpu_ptr[0x300] =
{
#include "program_tables/g_SeUserDefaultMaterial1_Data2.inc"
};  // 0x00B08B30

unsigned int _sesimpletex_alphatest_material_cpu_size = 0xC80u;  // 0x00B08E30
unsigned int _sesimpletex_alphatest_material_gpu_size = 0x300u;  // 0x00B08E34
// sesimpletex_alphatest.material
__declspec(align(16)) unsigned char _sesimpletex_alphatest_material_cpu_ptr[0xC80] =
{
#include "program_tables/g_SeUserDefaultMaterial2_Data.inc"
};  // 0x00B08E40

__declspec(align(16)) unsigned char _sesimpletex_alphatest_material_gpu_ptr[0x300] =
{
#include "program_tables/g_SeUserDefaultMaterial2_Data2.inc"
};  // 0x00B09AC0

unsigned int _sesimplecolour_material_cpu_size = 0xE00u;  // 0x00B09DC0
unsigned int _sesimplecolour_material_gpu_size = 0x300u;  // 0x00B09DC4
// sesimplecolour.material
__declspec(align(16)) unsigned char _sesimplecolour_material_cpu_ptr[0xE00] =
{
#include "program_tables/g_SeUserDefaultMaterial3_Data.inc"
};  // 0x00B09DD0

__declspec(align(16)) unsigned char _sesimplecolour_material_gpu_ptr[0x300] =
{
#include "program_tables/g_SeUserDefaultMaterial3_Data2.inc"
};  // 0x00B0ABD0
