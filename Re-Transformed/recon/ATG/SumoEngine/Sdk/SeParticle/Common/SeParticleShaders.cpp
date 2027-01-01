// The user default material SeParticleManager registers: the material description (the shader, its
// constant buffers and the material) and the D3D9 vertex and pixel shader code, sizes in front.
#include "ATG/SumoEngine/Sdk/SeParticle/Common/SeParticleShaders.h"

// separticle_gpubillboard.material
unsigned int _separticle_gpubillboard_material_cpu_size = 0x4B80;  // 0x00AF0130
unsigned int _separticle_gpubillboard_material_gpu_size = 0x11700;  // 0x00AF0134
unsigned char _separticle_gpubillboard_material_cpu_ptr[0x4B80] =
{
#include "program_tables/g_SeParticleMaterial_Data.inc"
};    // 0x00AF0140
unsigned char _separticle_gpubillboard_material_gpu_ptr[0x11700] =
{
#include "program_tables/g_SeParticleMaterial_Data2.inc"
};    // 0x00AF4CC0
