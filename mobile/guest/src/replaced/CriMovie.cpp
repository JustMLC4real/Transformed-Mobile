// Replaces the movies' sound (CriSmpMvSoundPc.cpp) and their picture decoder for x86 (m2vamc, m2vaprd, dct/): the host
// plays the movies, and these do nothing.

// the decoder's tables
extern "C"
{
	void* g_mpvmc_Table[256];
	void* g_mpvmc_IdctTable[256];
}

struct CriSmpMvSound;
struct _criheap_struct;
_criheap_struct* g_criSmpMv_Heap;

CriSmpMvSound* criSmpMvSoundPc_Create()
{
	return 0;
}

void criSmpMvSoundPc_Initialize() {}

void criSmpMvSound_FinalizeDevice() {}

void criSmpMvSound_InitializeDevice() {}
