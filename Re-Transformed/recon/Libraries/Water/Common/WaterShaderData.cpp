// The byte data of the water and lava shader definitions (their OnCreateStaticData registers them): each
// material description (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9
// shader code that goes with it, each preceded by its two sizes: the data holds size, size, blob, blob per
// shader, and the registration code loads the sizes.
#include "WaterShaderData.h"

unsigned int g_WaterShader4_StaticDataSize = 0x1600u;  // 0x00B520C0
unsigned int g_WaterShader4_StaticData2Size = 0x2200u;  // 0x00B520C4
// watershader4.material (WaterShader4Definition.cpp)
__declspec(align(16)) unsigned char g_WaterShader4_StaticData[0x1600] =
{
#include "program_tables/g_WaterShader4_StaticData.inc"
};  // 0x00B520D0

// WaterShader4Definition.cpp
__declspec(align(16)) unsigned char g_WaterShader4_StaticData2[0x2200] =
{
#include "program_tables/g_WaterShader4_StaticData2.inc"
};  // 0x00B536D0

unsigned int g_WaterTrail_StaticDataSize = 0x1180u;  // 0x00B558D0
unsigned int g_WaterTrail_StaticData2Size = 0xE00u;  // 0x00B558D4
// watertrailshader.material (WaterTrailDefinition.cpp)
__declspec(align(16)) unsigned char g_WaterTrail_StaticData[0x1180] =
{
#include "program_tables/g_WaterTrail_StaticData.inc"
};  // 0x00B558E0

// WaterTrailDefinition.cpp
__declspec(align(16)) unsigned char g_WaterTrail_StaticData2[0xE00] =
{
#include "program_tables/g_WaterTrail_StaticData2.inc"
};  // 0x00B56A60

unsigned int g_AfterburnerWaterShader_StaticDataSize = 0x1580u;  // 0x00B57860
unsigned int g_AfterburnerWaterShader_StaticData2Size = 0x1500u;  // 0x00B57864
// afterburnerwatershader.material (AfterburnerWaterShaderDefinition.cpp)
__declspec(align(16)) unsigned char g_AfterburnerWaterShader_StaticData[0x1580] =
{
#include "program_tables/g_AfterburnerWaterShader_StaticData.inc"
};  // 0x00B57870

// AfterburnerWaterShaderDefinition.cpp
__declspec(align(16)) unsigned char g_AfterburnerWaterShader_StaticData2[0x1500] =
{
#include "program_tables/g_AfterburnerWaterShader_StaticData2.inc"
};  // 0x00B58DF0

unsigned int g_WaterShader2_StaticDataSize = 0x1480u;  // 0x00B5A2F0
unsigned int g_WaterShader2_StaticData2Size = 0x1200u;  // 0x00B5A2F4
// watershader2.material (WaterShader2Definition.cpp)
__declspec(align(16)) unsigned char g_WaterShader2_StaticData[0x1480] =
{
#include "program_tables/g_WaterShader2_StaticData.inc"
};  // 0x00B5A300

// WaterShader2Definition.cpp
__declspec(align(16)) unsigned char g_WaterShader2_StaticData2[0x1200] =
{
#include "program_tables/g_WaterShader2_StaticData2.inc"
};  // 0x00B5B780

unsigned int g_WaterShader3_StaticDataSize = 0x1580u;  // 0x00B5C980
unsigned int g_WaterShader3_StaticData2Size = 0x1600u;  // 0x00B5C984
// watershader3.material (WaterShader3Definition.cpp)
__declspec(align(16)) unsigned char g_WaterShader3_StaticData[0x1580] =
{
#include "program_tables/g_WaterShader3_StaticData.inc"
};  // 0x00B5C990

// WaterShader3Definition.cpp
__declspec(align(16)) unsigned char g_WaterShader3_StaticData2[0x1600] =
{
#include "program_tables/g_WaterShader3_StaticData2.inc"
};  // 0x00B5DF10

unsigned int g_LavaShader1_StaticDataSize = 0x1100u;  // 0x00B5F510
unsigned int g_LavaShader1_StaticData2Size = 0xD00u;  // 0x00B5F514
// lavashader1.material (LavaShader1Definition.cpp)
__declspec(align(16)) unsigned char g_LavaShader1_StaticData[0x1100] =
{
#include "program_tables/g_LavaShader1_StaticData.inc"
};  // 0x00B5F520

// LavaShader1Definition.cpp
__declspec(align(16)) unsigned char g_LavaShader1_StaticData2[0xD00] =
{
#include "program_tables/g_LavaShader1_StaticData2.inc"
};  // 0x00B60620
