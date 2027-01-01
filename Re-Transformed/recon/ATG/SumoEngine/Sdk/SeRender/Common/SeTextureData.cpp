// The byte data of the default colour grade texture SeTextureManager registers as a user default material
// (its render-thread create/delete tasks): the texture resource description (type hash of "SlTexture") and the DDS
// image. The sizes are defined with the registration code (SeTexture_Tasks.cpp); this file holds the bytes.
#include "SeTextureData.h"

unsigned char _defaultcolourgrading256_texture_cpu_ptr[0x180] =
{
#include "program_tables/g_SeDefaultColourGrade_Data.inc"
};  // 0x00BB7728

unsigned char _defaultcolourgrading256_texture_gpu_ptr[0x900] =
{
#include "program_tables/g_SeDefaultColourGrade_Data2.inc"
};  // 0x00BB78A8
