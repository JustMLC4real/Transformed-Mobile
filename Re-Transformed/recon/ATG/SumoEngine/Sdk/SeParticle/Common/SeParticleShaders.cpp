// The user default material SeParticleManager registers: the material description (the shader, its
// constant buffers and the material) and the D3D9 vertex and pixel shader code, sizes in front.
#include "ATG/SumoEngine/Sdk/SeParticle/Common/SeParticleShaders.h"

// separticle_gpubillboard.material
unsigned int g_SeParticleMaterial_Size = 0x4B80;  // 0x00AF0130
unsigned int g_SeParticleMaterial_Size2 = 0x11700;  // 0x00AF0134
unsigned char g_SeParticleMaterial_Data[0x4B80] =
{
#include "program_tables/g_SeParticleMaterial_Data.inc"
};    // 0x00AF0140
unsigned char g_SeParticleMaterial_Data2[0x11700] =
{
#include "program_tables/g_SeParticleMaterial_Data2.inc"
};    // 0x00AF4CC0
