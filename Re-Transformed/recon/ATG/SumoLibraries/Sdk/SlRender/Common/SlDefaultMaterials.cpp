// The renderer's built-in materials (SlMaterialRegistration::RegisterDefaultMaterials): each a
// material description (the shader, its constant buffers and the material) and the D3D9 shader
// code, sizes in front.

// simple.material
unsigned int simple_material_cpu_size = 0x700;  // 0x00B158F0
unsigned int simple_material_gpu_size = 0x300;  // 0x00B158F4
unsigned char simple_material_cpu_data[0x700] =
{
#include "program_tables/simple_material_cpu_data.inc"
};  // 0x00B15900
unsigned char simple_material_gpu_data[0x300] =
{
#include "program_tables/simple_material_gpu_data.inc"
};  // 0x00B16000

// simpletex.material
unsigned int simpletex_material_cpu_size = 0x800;  // 0x00B16300
unsigned int simpletex_material_gpu_size = 0x700;  // 0x00B16304
unsigned char simpletex_material_cpu_data[0x800] =
{
#include "program_tables/simpletex_material_cpu_data.inc"
};  // 0x00B16310
unsigned char simpletex_material_gpu_data[0x700] =
{
#include "program_tables/simpletex_material_gpu_data.inc"
};  // 0x00B16B10

// clearfp.material
unsigned int clearfp_material_cpu_size = 0x500;  // 0x00B17210
unsigned int clearfp_material_gpu_size = 0x500;  // 0x00B17214
unsigned char clearfp_material_cpu_data[0x500] =
{
#include "program_tables/clearfp_material_cpu_data.inc"
};  // 0x00B17220
unsigned char clearfp_material_gpu_data[0x500] =
{
#include "program_tables/clearfp_material_gpu_data.inc"
};  // 0x00B17720

// simpletex2x.material
unsigned int simpletex2x_material_cpu_size = 0x600;  // 0x00B17C20
unsigned int simpletex2x_material_gpu_size = 0x300;  // 0x00B17C24
unsigned char simpletex2x_material_cpu_data[0x600] =
{
#include "program_tables/simpletex2x_material_cpu_data.inc"
};  // 0x00B17C30
unsigned char simpletex2x_material_gpu_data[0x300] =
{
#include "program_tables/simpletex2x_material_gpu_data.inc"
};  // 0x00B18230
