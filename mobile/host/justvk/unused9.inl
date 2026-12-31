// The methods of IDirect3DDevice9 that the game never calls; made out of d3d9.h. Part of the class in device9.h.
HRESULT SetCursorProperties(UINT, UINT, IDirect3DSurface9*) override { return Refuse("SetCursorProperties"); }
void SetCursorPosition(int, int, DWORD) override { Refuse("SetCursorPosition"); }
WINBOOL ShowCursor(WINBOOL) override { Refuse("ShowCursor"); return 0; }
HRESULT CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**) override { return Refuse("CreateAdditionalSwapChain"); }
HRESULT GetRasterStatus(UINT, D3DRASTER_STATUS*) override { return Refuse("GetRasterStatus"); }
HRESULT SetDialogBoxMode(WINBOOL) override { return Refuse("SetDialogBoxMode"); }
void SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP*) override { Refuse("SetGammaRamp"); }
void GetGammaRamp(UINT, D3DGAMMARAMP*) override { Refuse("GetGammaRamp"); }
HRESULT UpdateSurface(IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const POINT*) override { return Refuse("UpdateSurface"); }
HRESULT GetFrontBufferData(UINT, IDirect3DSurface9*) override { return Refuse("GetFrontBufferData"); }
HRESULT SetTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX*) override { return Refuse("SetTransform"); }
HRESULT GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX*) override { return Refuse("GetTransform"); }
HRESULT MultiplyTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX*) override { return Refuse("MultiplyTransform"); }
HRESULT SetMaterial(const D3DMATERIAL9*) override { return Refuse("SetMaterial"); }
HRESULT GetMaterial(D3DMATERIAL9*) override { return Refuse("GetMaterial"); }
HRESULT SetLight(DWORD, const D3DLIGHT9*) override { return Refuse("SetLight"); }
HRESULT GetLight(DWORD, D3DLIGHT9*) override { return Refuse("GetLight"); }
HRESULT LightEnable(DWORD, WINBOOL) override { return Refuse("LightEnable"); }
HRESULT GetLightEnable(DWORD, WINBOOL*) override { return Refuse("GetLightEnable"); }
HRESULT SetClipPlane(DWORD, const float*) override { return Refuse("SetClipPlane"); }
HRESULT GetClipPlane(DWORD, float*) override { return Refuse("GetClipPlane"); }
HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9**) override { return Refuse("CreateStateBlock"); }
HRESULT BeginStateBlock() override { return Refuse("BeginStateBlock"); }
HRESULT EndStateBlock(IDirect3DStateBlock9**) override { return Refuse("EndStateBlock"); }
HRESULT SetClipStatus(const D3DCLIPSTATUS9*) override { return Refuse("SetClipStatus"); }
HRESULT GetClipStatus(D3DCLIPSTATUS9*) override { return Refuse("GetClipStatus"); }
HRESULT GetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD*) override { return Refuse("GetTextureStageState"); }
HRESULT SetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) override { return Refuse("SetTextureStageState"); }
HRESULT ValidateDevice(DWORD*) override { return Refuse("ValidateDevice"); }
HRESULT SetPaletteEntries(UINT, const PALETTEENTRY*) override { return Refuse("SetPaletteEntries"); }
HRESULT GetPaletteEntries(UINT, PALETTEENTRY*) override { return Refuse("GetPaletteEntries"); }
HRESULT SetCurrentTexturePalette(UINT) override { return Refuse("SetCurrentTexturePalette"); }
HRESULT GetCurrentTexturePalette(UINT*) override { return Refuse("GetCurrentTexturePalette"); }
HRESULT SetSoftwareVertexProcessing(WINBOOL) override { return Refuse("SetSoftwareVertexProcessing"); }
WINBOOL GetSoftwareVertexProcessing() override { Refuse("GetSoftwareVertexProcessing"); return 0; }
HRESULT SetNPatchMode(float) override { return Refuse("SetNPatchMode"); }
float GetNPatchMode() override { Refuse("GetNPatchMode"); return 0; }
HRESULT ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer9*, IDirect3DVertexDeclaration9*, DWORD) override { return Refuse("ProcessVertices"); }
HRESULT GetFVF(DWORD*) override { return Refuse("GetFVF"); }
HRESULT SetVertexShaderConstantI(UINT, const int*, UINT) override { return Refuse("SetVertexShaderConstantI"); }
HRESULT GetVertexShaderConstantI(UINT, int*, UINT) override { return Refuse("GetVertexShaderConstantI"); }
HRESULT SetVertexShaderConstantB(UINT, const WINBOOL*, UINT) override { return Refuse("SetVertexShaderConstantB"); }
HRESULT GetVertexShaderConstantB(UINT, WINBOOL*, UINT) override { return Refuse("GetVertexShaderConstantB"); }
HRESULT SetPixelShaderConstantI(UINT, const int*, UINT) override { return Refuse("SetPixelShaderConstantI"); }
HRESULT GetPixelShaderConstantI(UINT, int*, UINT) override { return Refuse("GetPixelShaderConstantI"); }
HRESULT SetPixelShaderConstantB(UINT, const WINBOOL*, UINT) override { return Refuse("SetPixelShaderConstantB"); }
HRESULT GetPixelShaderConstantB(UINT, WINBOOL*, UINT) override { return Refuse("GetPixelShaderConstantB"); }
HRESULT DrawRectPatch(UINT, const float*, const D3DRECTPATCH_INFO*) override { return Refuse("DrawRectPatch"); }
HRESULT DrawTriPatch(UINT, const float*, const D3DTRIPATCH_INFO*) override { return Refuse("DrawTriPatch"); }
HRESULT DeletePatch(UINT) override { return Refuse("DeletePatch"); }
