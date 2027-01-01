// The byte data of the user default material registered in SlInput.cpp (deferredgilight.material): the material
// description (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9 vertex and pixel
// shader code, after its two sizes; the blobs are 16-aligned (the original pads 8 bytes after the sizes). This file
// holds the bytes. Not const: they are kept writable.
#include "SlInputShaders.h"

unsigned int _deferredgilight_material_cpu_size = 0xD00;  // 0x00B127A0
unsigned int _deferredgilight_material_gpu_size = 0x1300;  // 0x00B127A4
// deferredgilight.material
__declspec(align(16)) unsigned char _deferredgilight_material_cpu_ptr[0xD00] =
{
#include "program_tables/g_SlUserDefaultMaterial_data.inc"
};  // 0x00B127B0

__declspec(align(16)) unsigned char _deferredgilight_material_gpu_ptr[0x1300] =
{
#include "program_tables/g_SlUserDefaultMaterial_data2.inc"
};  // 0x00B134B0
