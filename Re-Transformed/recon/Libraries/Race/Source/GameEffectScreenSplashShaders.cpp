// The user default materials ScreenSplashManager::CreateStaticData (GameEffectScreenSplash.cpp)
// registers: each a material description (the shader, its constant buffers and the material) and
// the D3D9 vertex and pixel shader code, with their sizes in front.
#include "GameEffectScreenSplashShaders.h"

// boatshadowshader.material
unsigned int g_BoatShadowShaderMaterial_Size = 0xC80;  // 0x00B712C0
unsigned int g_BoatShadowShaderMaterial_Size2 = 0x300;  // 0x00B712C4
__declspec(align(16)) unsigned char g_BoatShadowShaderMaterial_Data[0xC80] =
{
#include "program_tables/g_BoatShadowShaderMaterial_Data.inc"
};  // 0x00B712D0
__declspec(align(16)) unsigned char g_BoatShadowShaderMaterial_Data2[0x300] =
{
#include "program_tables/g_BoatShadowShaderMaterial_Data2.inc"
};  // 0x00B71F50

// minimaptrackshader.material
unsigned int g_MiniMapTrackShaderMaterial_Size = 0x1100;  // 0x00B6F4B0
unsigned int g_MiniMapTrackShaderMaterial_Size2 = 0xD00;  // 0x00B6F4B4
__declspec(align(16)) unsigned char g_MiniMapTrackShaderMaterial_Data[0x1100] =
{
#include "program_tables/g_MiniMapTrackShaderMaterial_Data.inc"
};  // 0x00B6F4C0
__declspec(align(16)) unsigned char g_MiniMapTrackShaderMaterial_Data2[0xD00] =
{
#include "program_tables/g_MiniMapTrackShaderMaterial_Data2.inc"
};  // 0x00B705C0

// asr2_screensplash.material
unsigned int g_ScreenSplashMaterial_Size = 0xA00;  // 0x00B6C780
unsigned int g_ScreenSplashMaterial_Size2 = 0xD00;  // 0x00B6C784
__declspec(align(16)) unsigned char g_ScreenSplashMaterial_Data[0xA00] =
{
#include "program_tables/g_ScreenSplashMaterial_Data.inc"
};  // 0x00B6C790
__declspec(align(16)) unsigned char g_ScreenSplashMaterial_Data2[0xD00] =
{
#include "program_tables/g_ScreenSplashMaterial_Data2.inc"
};  // 0x00B6D190

// asr2_screenfade.material
unsigned int g_ScreenFadeMaterial_Size = 0x600;  // 0x00B6BF70
unsigned int g_ScreenFadeMaterial_Size2 = 0x200;  // 0x00B6BF74
__declspec(align(16)) unsigned char g_ScreenFadeMaterial_Data[0x600] =
{
#include "program_tables/g_ScreenFadeMaterial_Data.inc"
};  // 0x00B6BF80
__declspec(align(16)) unsigned char g_ScreenFadeMaterial_Data2[0x200] =
{
#include "program_tables/g_ScreenFadeMaterial_Data2.inc"
};  // 0x00B6C580

// asr2_screenportal.material
unsigned int g_ScreenPortalMaterial_Size = 0x700;  // 0x00B6E7A0
unsigned int g_ScreenPortalMaterial_Size2 = 0x600;  // 0x00B6E7A4
__declspec(align(16)) unsigned char g_ScreenPortalMaterial_Data[0x700] =
{
#include "program_tables/g_ScreenPortalMaterial_Data.inc"
};  // 0x00B6E7B0
__declspec(align(16)) unsigned char g_ScreenPortalMaterial_Data2[0x600] =
{
#include "program_tables/g_ScreenPortalMaterial_Data2.inc"
};  // 0x00B6EEB0

// jumbomap.material
unsigned int g_JumboMapMaterial_Size = 0x600;  // 0x00B6DE90
unsigned int g_JumboMapMaterial_Size2 = 0x300;  // 0x00B6DE94
__declspec(align(16)) unsigned char g_JumboMapMaterial_Data[0x600] =
{
#include "program_tables/g_JumboMapMaterial_Data.inc"
};  // 0x00B6DEA0
__declspec(align(16)) unsigned char g_JumboMapMaterial_Data2[0x300] =
{
#include "program_tables/g_JumboMapMaterial_Data2.inc"
};  // 0x00B6E4A0
