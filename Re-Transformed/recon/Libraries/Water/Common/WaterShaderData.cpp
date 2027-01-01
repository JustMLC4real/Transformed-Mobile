// The byte data of the water and lava shader definitions (their OnCreateStaticData registers them): each
// material description (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9
// shader code that goes with it, each preceded by its two sizes: the data holds size, size, blob, blob per
// shader, and the registration code loads the sizes.
#include "WaterShaderData.h"

unsigned int _watershader4_material_cpu_size = 0x1600u;  // 0x00B520C0
unsigned int _watershader4_material_gpu_size = 0x2200u;  // 0x00B520C4
// watershader4.material (WaterShader4Definition.cpp)
__declspec(align(16)) unsigned char _watershader4_material_cpu_ptr[0x1600] =
{
#include "program_tables/g_WaterShader4_StaticData.inc"
};  // 0x00B520D0

// WaterShader4Definition.cpp
__declspec(align(16)) unsigned char _watershader4_material_gpu_ptr[0x2200] =
{
#include "program_tables/g_WaterShader4_StaticData2.inc"
};  // 0x00B536D0

unsigned int _watertrailshader_material_cpu_size = 0x1180u;  // 0x00B558D0
unsigned int _watertrailshader_material_gpu_size = 0xE00u;  // 0x00B558D4
// watertrailshader.material (WaterTrailDefinition.cpp)
__declspec(align(16)) unsigned char _watertrailshader_material_cpu_ptr[0x1180] =
{
#include "program_tables/g_WaterTrail_StaticData.inc"
};  // 0x00B558E0

// WaterTrailDefinition.cpp
__declspec(align(16)) unsigned char _watertrailshader_material_gpu_ptr[0xE00] =
{
#include "program_tables/g_WaterTrail_StaticData2.inc"
};  // 0x00B56A60

unsigned int _afterburnerwatershader_material_cpu_size = 0x1580u;  // 0x00B57860
unsigned int _afterburnerwatershader_material_gpu_size = 0x1500u;  // 0x00B57864
// afterburnerwatershader.material (AfterburnerWaterShaderDefinition.cpp)
__declspec(align(16)) unsigned char _afterburnerwatershader_material_cpu_ptr[0x1580] =
{
#include "program_tables/g_AfterburnerWaterShader_StaticData.inc"
};  // 0x00B57870

// AfterburnerWaterShaderDefinition.cpp
__declspec(align(16)) unsigned char _afterburnerwatershader_material_gpu_ptr[0x1500] =
{
#include "program_tables/g_AfterburnerWaterShader_StaticData2.inc"
};  // 0x00B58DF0

unsigned int _watershader2_material_cpu_size = 0x1480u;  // 0x00B5A2F0
unsigned int _watershader2_material_gpu_size = 0x1200u;  // 0x00B5A2F4
// watershader2.material (WaterShader2Definition.cpp)
__declspec(align(16)) unsigned char _watershader2_material_cpu_ptr[0x1480] =
{
#include "program_tables/g_WaterShader2_StaticData.inc"
};  // 0x00B5A300

// WaterShader2Definition.cpp
__declspec(align(16)) unsigned char _watershader2_material_gpu_ptr[0x1200] =
{
#include "program_tables/g_WaterShader2_StaticData2.inc"
};  // 0x00B5B780

unsigned int _watershader3_material_cpu_size = 0x1580u;  // 0x00B5C980
unsigned int _watershader3_material_gpu_size = 0x1600u;  // 0x00B5C984
// watershader3.material (WaterShader3Definition.cpp)
__declspec(align(16)) unsigned char _watershader3_material_cpu_ptr[0x1580] =
{
#include "program_tables/g_WaterShader3_StaticData.inc"
};  // 0x00B5C990

// WaterShader3Definition.cpp
__declspec(align(16)) unsigned char _watershader3_material_gpu_ptr[0x1600] =
{
#include "program_tables/g_WaterShader3_StaticData2.inc"
};  // 0x00B5DF10

unsigned int _lavashader1_material_cpu_size = 0x1100u;  // 0x00B5F510
unsigned int _lavashader1_material_gpu_size = 0xD00u;  // 0x00B5F514
// lavashader1.material (LavaShader1Definition.cpp)
__declspec(align(16)) unsigned char _lavashader1_material_cpu_ptr[0x1100] =
{
#include "program_tables/g_LavaShader1_StaticData.inc"
};  // 0x00B5F520

// LavaShader1Definition.cpp
__declspec(align(16)) unsigned char _lavashader1_material_gpu_ptr[0xD00] =
{
#include "program_tables/g_LavaShader1_StaticData2.inc"
};  // 0x00B60620
