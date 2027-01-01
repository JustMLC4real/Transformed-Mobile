// The byte data of the default materials SlSceneManager registers (SlSceneManager_RegisterDefaultMaterials): each
// material description (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9 shader code
// that goes with it, each after its two sizes. The blobs are 16-aligned (the original pads 8 bytes after the sizes).
// Not const: they are writable.
#include "ATG/SumoLibraries/Sdk/SlSceneManager/Common/SlSceneManagerMaterials.h"

unsigned int _mrssaodepth_material_cpu_size = 0x1780;  // 0x00B192F0
unsigned int _mrssaodepth_material_gpu_size = 0x3C00;  // 0x00B192F4
// mrssaodepth.material
__declspec(align(16)) unsigned char _mrssaodepth_material_cpu_ptr[0x1780] =
{
#include "program_tables/g_SlDefaultMaterial_EB0D0557.inc"
};    // 0x00B19300

__declspec(align(16)) unsigned char _mrssaodepth_material_gpu_ptr[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_EB0D0557_Shaders.inc"
};    // 0x00B1AA80

unsigned int _nofxaa_material_cpu_size = 0x600;  // 0x00B1E680
unsigned int _nofxaa_material_gpu_size = 0x200;  // 0x00B1E684
// nofxaa.material
__declspec(align(16)) unsigned char _nofxaa_material_cpu_ptr[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_7054DDEE.inc"
};    // 0x00B1E690

__declspec(align(16)) unsigned char _nofxaa_material_gpu_ptr[512] =
{
#include "program_tables/g_SlDefaultMaterial_7054DDEE_Shaders.inc"
}; // 0x00B1EC90

unsigned int _downscaledepthbuffer_material_cpu_size = 0xB00;  // 0x00B1EE90
unsigned int _downscaledepthbuffer_material_gpu_size = 0x1300;  // 0x00B1EE94
// downscaledepthbuffer.material
__declspec(align(16)) unsigned char _downscaledepthbuffer_material_cpu_ptr[0xB00] =
{
#include "program_tables/g_SlDefaultMaterial_9750C0DE.inc"
};    // 0x00B1EEA0

__declspec(align(16)) unsigned char _downscaledepthbuffer_material_gpu_ptr[0x1300] =
{
#include "program_tables/g_SlDefaultMaterial_9750C0DE_Shaders.inc"
};    // 0x00B1F9A0

unsigned int _mrssao_material_cpu_size = 0x1780;  // 0x00B20CA0
unsigned int _mrssao_material_gpu_size = 0x3C00;  // 0x00B20CA4
// mrssao.material
__declspec(align(16)) unsigned char _mrssao_material_cpu_ptr[0x1780] =
{
#include "program_tables/g_SlDefaultMaterial_3717A506.inc"
};    // 0x00B20CB0

__declspec(align(16)) unsigned char _mrssao_material_gpu_ptr[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_3717A506_Shaders.inc"
};    // 0x00B22430

unsigned int _dof_material_cpu_size = 0xF00;  // 0x00B26030
unsigned int _dof_material_gpu_size = 0x1800;  // 0x00B26034
// dof.material
__declspec(align(16)) unsigned char _dof_material_cpu_ptr[0xF00] =
{
#include "program_tables/g_SlDefaultMaterial_151DF33B.inc"
};    // 0x00B26040

__declspec(align(16)) unsigned char _dof_material_gpu_ptr[0x1800] =
{
#include "program_tables/g_SlDefaultMaterial_151DF33B_Shaders.inc"
};    // 0x00B26F40

unsigned int _fog_material_cpu_size = 0x1080;  // 0x00B28740
unsigned int _fog_material_gpu_size = 0x1200;  // 0x00B28744
// fog.material
__declspec(align(16)) unsigned char _fog_material_cpu_ptr[0x1080] =
{
#include "program_tables/g_SlDefaultMaterial_6AF680CD.inc"
};    // 0x00B28750

__declspec(align(16)) unsigned char _fog_material_gpu_ptr[0x1200] =
{
#include "program_tables/g_SlDefaultMaterial_6AF680CD_Shaders.inc"
};    // 0x00B297D0

unsigned int _gbufferdepthclear_material_cpu_size = 0xD00;  // 0x00B2A9D0
unsigned int _gbufferdepthclear_material_gpu_size = 0x200;  // 0x00B2A9D4
// gbufferdepthclear.material
__declspec(align(16)) unsigned char _gbufferdepthclear_material_cpu_ptr[0xD00] =
{
#include "program_tables/g_SlDefaultMaterial_B6B50E15.inc"
};    // 0x00B2A9E0

__declspec(align(16)) unsigned char _gbufferdepthclear_material_gpu_ptr[512] =
{
#include "program_tables/g_SlDefaultMaterial_B6B50E15_Shaders.inc"
}; // 0x00B2B6E0

unsigned int _gbufferclear_material_cpu_size = 0xD00;  // 0x00B2B8E0
unsigned int _gbufferclear_material_gpu_size = 0x200;  // 0x00B2B8E4
// gbufferclear.material
__declspec(align(16)) unsigned char _gbufferclear_material_cpu_ptr[0xD00] =
{
#include "program_tables/g_SlDefaultMaterial_B3DF9A28.inc"
};    // 0x00B2B8F0

__declspec(align(16)) unsigned char _gbufferclear_material_gpu_ptr[512] =
{
#include "program_tables/g_SlDefaultMaterial_B3DF9A28_Shaders.inc"
}; // 0x00B2C5F0

unsigned int _copyrendertarget_material_cpu_size = 0x380;  // 0x00B2C7F0
unsigned int _copyrendertarget_material_gpu_size = 0x200;  // 0x00B2C7F4
__declspec(align(16)) unsigned char _copyrendertarget_material_cpu_ptr[0x380] =
{
#include "program_tables/g_SlDefaultMaterial_93C136F6.inc"
};    // 0x00B2C800

__declspec(align(16)) unsigned char _copyrendertarget_material_gpu_ptr[0x200] =
{
#include "program_tables/g_SlDefaultMaterial_93C136F6_Shaders.inc"
};    // 0x00B2CB80

unsigned int _sceneshadows_material_cpu_size = 0x2080;  // 0x00B2CD80
unsigned int _sceneshadows_material_gpu_size = 0x8000;  // 0x00B2CD84
// sceneshadows.material
__declspec(align(16)) unsigned char _sceneshadows_material_cpu_ptr[0x2080] =
{
#include "program_tables/g_SlDefaultMaterial_2FF83D02.inc"
};    // 0x00B2CD90

__declspec(align(16)) unsigned char _sceneshadows_material_gpu_ptr[0x8000] =
{
#include "program_tables/g_SlDefaultMaterial_2FF83D02_Shaders.inc"
};    // 0x00B2EE10

unsigned int _passthrough_material_cpu_size = 0x600;  // 0x00B36E10
unsigned int _passthrough_material_gpu_size = 0x200;  // 0x00B36E14
// passthrough.material
__declspec(align(16)) unsigned char _passthrough_material_cpu_ptr[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_1E6107AA.inc"
};    // 0x00B36E20

__declspec(align(16)) unsigned char _passthrough_material_gpu_ptr[512] =
{
#include "program_tables/g_SlDefaultMaterial_1E6107AA_Shaders.inc"
}; // 0x00B37420

unsigned int _tonemap_material_cpu_size = 0x600;  // 0x00B37620
unsigned int _tonemap_material_gpu_size = 0x300;  // 0x00B37624
// tonemap.material
__declspec(align(16)) unsigned char _tonemap_material_cpu_ptr[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_055F6F83.inc"
};    // 0x00B37630

__declspec(align(16)) unsigned char _tonemap_material_gpu_ptr[768] =
{
#include "program_tables/g_SlDefaultMaterial_055F6F83_Shaders.inc"
}; // 0x00B37C30

unsigned int _lightscattering_material_cpu_size = 0xF00;  // 0x00B37F30
unsigned int _lightscattering_material_gpu_size = 0x700;  // 0x00B37F34
// lightscattering.material
__declspec(align(16)) unsigned char _lightscattering_material_cpu_ptr[0xF00] =
{
#include "program_tables/g_SlDefaultMaterial_54B01685.inc"
};    // 0x00B37F40

__declspec(align(16)) unsigned char _lightscattering_material_gpu_ptr[0x700] =
{
#include "program_tables/g_SlDefaultMaterial_54B01685_Shaders.inc"
};    // 0x00B38E40

unsigned int _ssao_material_cpu_size = 0xE00;  // 0x00B39540
unsigned int _ssao_material_gpu_size = 0x1800;  // 0x00B39544
// ssao.material
__declspec(align(16)) unsigned char _ssao_material_cpu_ptr[0xE00] =
{
#include "program_tables/g_SlDefaultMaterial_ACA826A2.inc"
};    // 0x00B39550

__declspec(align(16)) unsigned char _ssao_material_gpu_ptr[0x1800] =
{
#include "program_tables/g_SlDefaultMaterial_ACA826A2_Shaders.inc"
};    // 0x00B3A350

unsigned int _deferredspotlight_material_cpu_size = 0x1280;  // 0x00B3BB50
unsigned int _deferredspotlight_material_gpu_size = 0x1A00;  // 0x00B3BB54
// deferredspotlight.material
__declspec(align(16)) unsigned char _deferredspotlight_material_cpu_ptr[0x1280] =
{
#include "program_tables/g_SlDefaultMaterial_F5D3E422.inc"
};    // 0x00B3BB60

__declspec(align(16)) unsigned char _deferredspotlight_material_gpu_ptr[0x1A00] =
{
#include "program_tables/g_SlDefaultMaterial_F5D3E422_Shaders.inc"
};    // 0x00B3CDE0

unsigned int _deferredpointlight_material_cpu_size = 0x1280;  // 0x00B3E7E0
unsigned int _deferredpointlight_material_gpu_size = 0x1900;  // 0x00B3E7E4
// deferredpointlight.material
__declspec(align(16)) unsigned char _deferredpointlight_material_cpu_ptr[0x1280] =
{
#include "program_tables/g_SlDefaultMaterial_7A6548FC.inc"
};    // 0x00B3E7F0

__declspec(align(16)) unsigned char _deferredpointlight_material_gpu_ptr[0x1900] =
{
#include "program_tables/g_SlDefaultMaterial_7A6548FC_Shaders.inc"
};    // 0x00B3FA70

unsigned int _deferreddirectionallight_material_cpu_size = 0x1700;  // 0x00B41370
unsigned int _deferreddirectionallight_material_gpu_size = 0x6600;  // 0x00B41374
// deferreddirectionallight.material
__declspec(align(16)) unsigned char _deferreddirectionallight_material_cpu_ptr[0x1700] =
{
#include "program_tables/g_SlDefaultMaterial_A7B1581C.inc"
};    // 0x00B41380

__declspec(align(16)) unsigned char _deferreddirectionallight_material_gpu_ptr[0x6600] =
{
#include "program_tables/g_SlDefaultMaterial_A7B1581C_Shaders.inc"
};    // 0x00B42A80

unsigned int _fxaa3_material_cpu_size = 0x600;  // 0x00B49080
unsigned int _fxaa3_material_gpu_size = 0x700;  // 0x00B49084
// fxaa3.material
__declspec(align(16)) unsigned char _fxaa3_material_cpu_ptr[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_82403B7D.inc"
};    // 0x00B49090

__declspec(align(16)) unsigned char _fxaa3_material_gpu_ptr[1792] =
{
#include "program_tables/g_SlDefaultMaterial_82403B7D_Shaders.inc"
}; // 0x00B49690

unsigned int _fxaa_material_cpu_size = 0x600;  // 0x00B49D90
unsigned int _fxaa_material_gpu_size = 0x700;  // 0x00B49D94
// fxaa.material
__declspec(align(16)) unsigned char _fxaa_material_cpu_ptr[0x600] =
{
#include "program_tables/g_SlDefaultMaterial_64B8A1D8.inc"
};    // 0x00B49DA0

__declspec(align(16)) unsigned char _fxaa_material_gpu_ptr[1792] =
{
#include "program_tables/g_SlDefaultMaterial_64B8A1D8_Shaders.inc"
}; // 0x00B4A3A0

unsigned int _scenepostprocess_material_cpu_size = 0x1B80;  // 0x00B4AAA0
unsigned int _scenepostprocess_material_gpu_size = 0x3C00;  // 0x00B4AAA4
// scenepostprocess.material
__declspec(align(16)) unsigned char _scenepostprocess_material_cpu_ptr[0x1B80] =
{
#include "program_tables/g_SlDefaultMaterial_15C3785E.inc"
};    // 0x00B4AAB0

__declspec(align(16)) unsigned char _scenepostprocess_material_gpu_ptr[0x3C00] =
{
#include "program_tables/g_SlDefaultMaterial_15C3785E_Shaders.inc"
};    // 0x00B4C630

unsigned int _downscale_material_cpu_size = 0xB80;  // 0x00B50230
unsigned int _downscale_material_gpu_size = 0x1200;  // 0x00B50234
// downscale.material
__declspec(align(16)) unsigned char _downscale_material_cpu_ptr[0xB80] =
{
#include "program_tables/g_SlDefaultMaterial_D5D76330.inc"
};    // 0x00B50240

__declspec(align(16)) unsigned char _downscale_material_gpu_ptr[0x1200] =
{
#include "program_tables/g_SlDefaultMaterial_D5D76330_Shaders.inc"
};    // 0x00B50DC0
