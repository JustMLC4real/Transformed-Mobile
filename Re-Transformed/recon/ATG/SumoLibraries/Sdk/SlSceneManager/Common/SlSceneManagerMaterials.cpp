// The byte data of the default materials SlSceneManager registers (SlSceneManager_RegisterDefaultMaterials): each
// material description (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9 shader code
// that goes with it, each after its two sizes. The blobs are 16-aligned (the original pads 8 bytes after the sizes).
// Not const: they are writable.
#include "ATG/SumoLibraries/Sdk/SlSceneManager/Common/SlSceneManagerMaterials.h"

unsigned int g_SlDefaultMaterial_EB0D0557_Size = 0x1780;  // 0x00B192F0
unsigned int g_SlDefaultMaterial_EB0D0557_ShadersSize = 0x3C00;  // 0x00B192F4
// mrssaodepth.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_EB0D0557[0x1780] =
{
#include "program_tables/g_SlDefaultMaterial_EB0D0557.inc"
};    // 0x00B19300

__declspec(align(16)) unsigned char g_SlDefaultMaterial_EB0D0557_Shaders[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_EB0D0557_Shaders.inc"
};    // 0x00B1AA80

unsigned int g_SlDefaultMaterial_7054DDEE_Size = 0x600;  // 0x00B1E680
unsigned int g_SlDefaultMaterial_7054DDEE_ShadersSize = 0x200;  // 0x00B1E684
// nofxaa.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_7054DDEE[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_7054DDEE.inc"
};    // 0x00B1E690

__declspec(align(16)) unsigned char g_SlDefaultMaterial_7054DDEE_Shaders[512] =
{
#include "program_tables/g_SlDefaultMaterial_7054DDEE_Shaders.inc"
}; // 0x00B1EC90

unsigned int g_SlDefaultMaterial_9750C0DE_Size = 0xB00;  // 0x00B1EE90
unsigned int g_SlDefaultMaterial_9750C0DE_ShadersSize = 0x1300;  // 0x00B1EE94
// downscaledepthbuffer.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_9750C0DE[0xB00] =
{
#include "program_tables/g_SlDefaultMaterial_9750C0DE.inc"
};    // 0x00B1EEA0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_9750C0DE_Shaders[0x1300] =
{
#include "program_tables/g_SlDefaultMaterial_9750C0DE_Shaders.inc"
};    // 0x00B1F9A0

unsigned int g_SlDefaultMaterial_3717A506_Size = 0x1780;  // 0x00B20CA0
unsigned int g_SlDefaultMaterial_3717A506_ShadersSize = 0x3C00;  // 0x00B20CA4
// mrssao.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_3717A506[0x1780] =
{
#include "program_tables/g_SlDefaultMaterial_3717A506.inc"
};    // 0x00B20CB0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_3717A506_Shaders[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_3717A506_Shaders.inc"
};    // 0x00B22430

unsigned int g_SlDefaultMaterial_151DF33B_Size = 0xF00;  // 0x00B26030
unsigned int g_SlDefaultMaterial_151DF33B_ShadersSize = 0x1800;  // 0x00B26034
// dof.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_151DF33B[0xF00] =
{
#include "program_tables/g_SlDefaultMaterial_151DF33B.inc"
};    // 0x00B26040

__declspec(align(16)) unsigned char g_SlDefaultMaterial_151DF33B_Shaders[0x1800] =
{
#include "program_tables/g_SlDefaultMaterial_151DF33B_Shaders.inc"
};    // 0x00B26F40

unsigned int g_SlDefaultMaterial_6AF680CD_Size = 0x1080;  // 0x00B28740
unsigned int g_SlDefaultMaterial_6AF680CD_ShadersSize = 0x1200;  // 0x00B28744
// fog.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_6AF680CD[0x1080] =
{
#include "program_tables/g_SlDefaultMaterial_6AF680CD.inc"
};    // 0x00B28750

__declspec(align(16)) unsigned char g_SlDefaultMaterial_6AF680CD_Shaders[0x1200] =
{
#include "program_tables/g_SlDefaultMaterial_6AF680CD_Shaders.inc"
};    // 0x00B297D0

unsigned int g_SlDefaultMaterial_B6B50E15_Size = 0xD00;  // 0x00B2A9D0
unsigned int g_SlDefaultMaterial_B6B50E15_ShadersSize = 0x200;  // 0x00B2A9D4
// gbufferdepthclear.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_B6B50E15[0xD00] =
{
#include "program_tables/g_SlDefaultMaterial_B6B50E15.inc"
};    // 0x00B2A9E0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_B6B50E15_Shaders[512] =
{
#include "program_tables/g_SlDefaultMaterial_B6B50E15_Shaders.inc"
}; // 0x00B2B6E0

unsigned int g_SlDefaultMaterial_B3DF9A28_Size = 0xD00;  // 0x00B2B8E0
unsigned int g_SlDefaultMaterial_B3DF9A28_ShadersSize = 0x200;  // 0x00B2B8E4
// gbufferclear.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_B3DF9A28[0xD00] =
{
#include "program_tables/g_SlDefaultMaterial_B3DF9A28.inc"
};    // 0x00B2B8F0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_B3DF9A28_Shaders[512] =
{
#include "program_tables/g_SlDefaultMaterial_B3DF9A28_Shaders.inc"
}; // 0x00B2C5F0

unsigned int g_SlDefaultMaterial_93C136F6_Size = 0x380;  // 0x00B2C7F0
unsigned int g_SlDefaultMaterial_93C136F6_ShadersSize = 0x200;  // 0x00B2C7F4
__declspec(align(16)) unsigned char g_SlDefaultMaterial_93C136F6[0x380] =
{
#include "program_tables/g_SlDefaultMaterial_93C136F6.inc"
};    // 0x00B2C800

__declspec(align(16)) unsigned char g_SlDefaultMaterial_93C136F6_Shaders[0x200] =
{
#include "program_tables/g_SlDefaultMaterial_93C136F6_Shaders.inc"
};    // 0x00B2CB80

unsigned int g_SlDefaultMaterial_2FF83D02_Size = 0x2080;  // 0x00B2CD80
unsigned int g_SlDefaultMaterial_2FF83D02_ShadersSize = 0x8000;  // 0x00B2CD84
// sceneshadows.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_2FF83D02[0x2080] =
{
#include "program_tables/g_SlDefaultMaterial_2FF83D02.inc"
};    // 0x00B2CD90

__declspec(align(16)) unsigned char g_SlDefaultMaterial_2FF83D02_Shaders[0x8000] =
{
#include "program_tables/g_SlDefaultMaterial_2FF83D02_Shaders.inc"
};    // 0x00B2EE10

unsigned int g_SlDefaultMaterial_1E6107AA_Size = 0x600;  // 0x00B36E10
unsigned int g_SlDefaultMaterial_1E6107AA_ShadersSize = 0x200;  // 0x00B36E14
// passthrough.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_1E6107AA[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_1E6107AA.inc"
};    // 0x00B36E20

__declspec(align(16)) unsigned char g_SlDefaultMaterial_1E6107AA_Shaders[512] =
{
#include "program_tables/g_SlDefaultMaterial_1E6107AA_Shaders.inc"
}; // 0x00B37420

unsigned int g_SlDefaultMaterial_055F6F83_Size = 0x600;  // 0x00B37620
unsigned int g_SlDefaultMaterial_055F6F83_ShadersSize = 0x300;  // 0x00B37624
// tonemap.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_055F6F83[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_055F6F83.inc"
};    // 0x00B37630

__declspec(align(16)) unsigned char g_SlDefaultMaterial_055F6F83_Shaders[768] =
{
#include "program_tables/g_SlDefaultMaterial_055F6F83_Shaders.inc"
}; // 0x00B37C30

unsigned int g_SlDefaultMaterial_54B01685_Size = 0xF00;  // 0x00B37F30
unsigned int g_SlDefaultMaterial_54B01685_ShadersSize = 0x700;  // 0x00B37F34
// lightscattering.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_54B01685[0xF00] =
{
#include "program_tables/g_SlDefaultMaterial_54B01685.inc"
};    // 0x00B37F40

__declspec(align(16)) unsigned char g_SlDefaultMaterial_54B01685_Shaders[0x700] =
{
#include "program_tables/g_SlDefaultMaterial_54B01685_Shaders.inc"
};    // 0x00B38E40

unsigned int g_SlDefaultMaterial_ACA826A2_Size = 0xE00;  // 0x00B39540
unsigned int g_SlDefaultMaterial_ACA826A2_ShadersSize = 0x1800;  // 0x00B39544
// ssao.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_ACA826A2[0xE00] =
{
#include "program_tables/g_SlDefaultMaterial_ACA826A2.inc"
};    // 0x00B39550

__declspec(align(16)) unsigned char g_SlDefaultMaterial_ACA826A2_Shaders[0x1800] =
{
#include "program_tables/g_SlDefaultMaterial_ACA826A2_Shaders.inc"
};    // 0x00B3A350

unsigned int g_SlDefaultMaterial_F5D3E422_Size = 0x1280;  // 0x00B3BB50
unsigned int g_SlDefaultMaterial_F5D3E422_ShadersSize = 0x1A00;  // 0x00B3BB54
// deferredspotlight.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_F5D3E422[0x1280] =
{
#include "program_tables/g_SlDefaultMaterial_F5D3E422.inc"
};    // 0x00B3BB60

__declspec(align(16)) unsigned char g_SlDefaultMaterial_F5D3E422_Shaders[0x1A00] =
{
#include "program_tables/g_SlDefaultMaterial_F5D3E422_Shaders.inc"
};    // 0x00B3CDE0

unsigned int g_SlDefaultMaterial_7A6548FC_Size = 0x1280;  // 0x00B3E7E0
unsigned int g_SlDefaultMaterial_7A6548FC_ShadersSize = 0x1900;  // 0x00B3E7E4
// deferredpointlight.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_7A6548FC[0x1280] =
{
#include "program_tables/g_SlDefaultMaterial_7A6548FC.inc"
};    // 0x00B3E7F0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_7A6548FC_Shaders[0x1900] =
{
#include "program_tables/g_SlDefaultMaterial_7A6548FC_Shaders.inc"
};    // 0x00B3FA70

unsigned int g_SlDefaultMaterial_A7B1581C_Size = 0x1700;  // 0x00B41370
unsigned int g_SlDefaultMaterial_A7B1581C_ShadersSize = 0x6600;  // 0x00B41374
// deferreddirectionallight.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_A7B1581C[0x1700] =
{
#include "program_tables/g_SlDefaultMaterial_A7B1581C.inc"
};    // 0x00B41380

__declspec(align(16)) unsigned char g_SlDefaultMaterial_A7B1581C_Shaders[0x6600] =
{
#include "program_tables/g_SlDefaultMaterial_A7B1581C_Shaders.inc"
};    // 0x00B42A80

unsigned int g_SlDefaultMaterial_82403B7D_Size = 0x600;  // 0x00B49080
unsigned int g_SlDefaultMaterial_82403B7D_ShadersSize = 0x700;  // 0x00B49084
// fxaa3.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_82403B7D[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_82403B7D.inc"
};    // 0x00B49090

__declspec(align(16)) unsigned char g_SlDefaultMaterial_82403B7D_Shaders[1792] =
{
#include "program_tables/g_SlDefaultMaterial_82403B7D_Shaders.inc"
}; // 0x00B49690

unsigned int g_SlDefaultMaterial_64B8A1D8_Size = 0x600;  // 0x00B49D90
unsigned int g_SlDefaultMaterial_64B8A1D8_ShadersSize = 0x700;  // 0x00B49D94
// fxaa.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_64B8A1D8[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_64B8A1D8.inc"
};    // 0x00B49DA0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_64B8A1D8_Shaders[1792] =
{
#include "program_tables/g_SlDefaultMaterial_64B8A1D8_Shaders.inc"
}; // 0x00B4A3A0

unsigned int g_SlDefaultMaterial_15C3785E_Size = 0x1B80;  // 0x00B4AAA0
unsigned int g_SlDefaultMaterial_15C3785E_ShadersSize = 0x3C00;  // 0x00B4AAA4
// scenepostprocess.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_15C3785E[0x1B80] =
{
#include "program_tables/g_SlDefaultMaterial_15C3785E.inc"
};    // 0x00B4AAB0

__declspec(align(16)) unsigned char g_SlDefaultMaterial_15C3785E_Shaders[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_15C3785E_Shaders.inc"
};    // 0x00B4C630

unsigned int g_SlDefaultMaterial_D5D76330_Size = 0xB80;  // 0x00B50230
unsigned int g_SlDefaultMaterial_D5D76330_ShadersSize = 0x1200;  // 0x00B50234
// downscale.material
__declspec(align(16)) unsigned char g_SlDefaultMaterial_D5D76330[0xB80] =
{
#include "program_tables/g_SlDefaultMaterial_D5D76330.inc"
};    // 0x00B50240

__declspec(align(16)) unsigned char g_SlDefaultMaterial_D5D76330_Shaders[0x1200] =
{
#include "program_tables/g_SlDefaultMaterial_D5D76330_Shaders.inc"
};    // 0x00B50DC0
