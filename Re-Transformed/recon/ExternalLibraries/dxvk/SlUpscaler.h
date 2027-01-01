#pragma once
// Not in the original game: what an upscaler would be given.

struct IDirect3DDevice9;
struct IDirect3DTexture9;
struct SlUpscalerContext;  // one view's earlier frames

// the values of the upscaler setting
enum SlUpscaler
{
	kSlUpscaler_Off,   // a smaller scene is only stretched, after the anti-aliasing
	kSlUpscaler_Count
};

struct SlUpscalerFrame
{
	IDirect3DTexture9* m_pColour;    // linear light, m_width by m_height as the next three
	IDirect3DTexture9* m_pDepth;     // R32F
	IDirect3DTexture9* m_pMotion;    // from where a pixel is to where it was, in the picture's widths and heights
	IDirect3DTexture9* m_pReactive;  // R16F, 0 to 1: how little of the earlier frames to use (what has no motion of its own)
	IDirect3DTexture9* m_pOutput;    // a 16-bit float render target
	unsigned int m_width;
	unsigned int m_height;
	unsigned int m_outputWidth;
	unsigned int m_outputHeight;
	float m_jitterX;                 // how far the picture is moved, in its pixels to the right and down
	float m_jitterY;
	float m_milliseconds;            // since the last frame
	float m_near;
	float m_far;
	float m_fovY;                    // radians
	bool m_reset;                    // nothing of the earlier frames is to be used
};

// The libraries themselves (FSR, DLSS, XeSS) are not in this version: none can be chosen, and the scene is only stretched.
inline void SlUpscaler_Choose(unsigned int) {}
inline bool SlUpscaler_IsWithoutDescriptorHeap() { return false; }
inline bool SlUpscaler_IsAvailable() { return false; }
inline bool SlUpscaler_Upscale(IDirect3DDevice9*, SlUpscalerContext*&, const SlUpscalerFrame&) { return false; }
inline void SlUpscaler_Release(SlUpscalerContext*& context) { context = 0; }
