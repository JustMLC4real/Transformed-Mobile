// Replaces SlDxvk.cpp, which starts the DXVK that is linked into the PC version. Here the host's Direct3DCreate9 is
// DXVK already, and the game goes on to that when this gives nothing.
#include "ExternalLibraries/dxvk/SlDxvk.h"

IDirect3D9* SlDxvk_Direct3DCreate9(bool, bool)
{
	return 0;
}
