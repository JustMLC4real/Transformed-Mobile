// The byte data of the user default material the movie player registers (the frame quad): the material description
// (magic 0x0E905CF4: the shader, its constant buffers and the material) and the D3D9 vertex and
// pixel shader code. The sizes are defined with the registration code; this file holds the bytes.
// Not const: they are writable.
#include "MoviePlayer2Shaders.h"

// the byte counts the registration passes
unsigned int g_MoviePlayer2_MaterialDataSize = 0xC00u;  // 0x00BBC150
unsigned int g_MoviePlayer2_MaterialData2Size = 0x200u;  // 0x00BBC154

// movie.material
__declspec(align(16)) unsigned char g_MoviePlayer2_MaterialData[0xC00] =
{
#include "program_tables/g_MoviePlayer2_MaterialData.inc"
};  // 0x00BBC160

__declspec(align(16)) unsigned char g_MoviePlayer2_MaterialData2[0x200] =
{
#include "program_tables/g_MoviePlayer2_MaterialData2.inc"
};  // 0x00BBCD60
