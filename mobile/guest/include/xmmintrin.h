// The SSE intrinsics that the game uses, on ARM's NEON; those of SSE2 are in emmintrin.h. Each gives what an x86
// processor gives, also for NaN and out of range, except where a comment says otherwise.
#pragma once
#include <arm_neon.h>

// ---- the types, with the members that Visual C++ gives them (the game uses m128_f32)

union alignas(16) __m128
{
	float m128_f32[4];
	unsigned int m128_u32[4];
	int m128_i32[4];
	unsigned char m128_u8[16];
	unsigned long long m128_u64[2];
	float32x4_t v;
};

union alignas(16) __m128i
{
	signed char m128i_i8[16];
	int m128i_i32[4];
	unsigned int m128i_u32[4];
	short m128i_i16[8];
	unsigned char m128i_u8[16];
	long long m128i_i64[2];
	int32x4_t v;
};

union __m64
{
	unsigned long long m64_u64;
	float m64_f32[2];
	int m64_i32[2];
	short m64_i16[4];
	int16x4_t v;
};

// One function a line from here on, as a table.
// clang-format off
#define SSE_FUNCTION static inline __attribute__((always_inline))

// ---- between the types of NEON and those above. A mask is what a comparison gives: all bits of a number, or none

SSE_FUNCTION __m128 SseFromFloats(float32x4_t v) { __m128 result; result.v = v; return result; }
SSE_FUNCTION __m128 SseFromMask(uint32x4_t v) { return SseFromFloats(vreinterpretq_f32_u32(v)); }
SSE_FUNCTION uint32x4_t SseBits(__m128 a) { return vreinterpretq_u32_f32(a.v); }
SSE_FUNCTION __m128i SseFromInts(int32x4_t v) { __m128i result; result.v = v; return result; }
SSE_FUNCTION float SseLowest(__m128 a) { return vgetq_lane_f32(a.v, 0); }
SSE_FUNCTION __m128 SseWithLowest(__m128 a, float lowest) { return SseFromFloats(vsetq_lane_f32(lowest, a.v, 0)); }

// ---- from numbers and memory, and back

SSE_FUNCTION __m128 _mm_setzero_ps() { return SseFromFloats(vdupq_n_f32(0)); }
SSE_FUNCTION __m128 _mm_set1_ps(float all) { return SseFromFloats(vdupq_n_f32(all)); }
SSE_FUNCTION __m128 _mm_setr_ps(float a, float b, float c, float d) { float32x4_t v = { a, b, c, d }; return SseFromFloats(v); }
SSE_FUNCTION __m128 _mm_set_ps(float d, float c, float b, float a) { return _mm_setr_ps(a, b, c, d); }
SSE_FUNCTION __m128 _mm_set_ss(float lowest) { return SseFromFloats(vsetq_lane_f32(lowest, vdupq_n_f32(0), 0)); }
SSE_FUNCTION __m128 _mm_load_ps(const float* from) { return SseFromFloats(vld1q_f32(from)); }
SSE_FUNCTION __m128 _mm_loadu_ps(const float* from) { return SseFromFloats(vld1q_f32(from)); }
SSE_FUNCTION __m128 _mm_load_ss(const float* from) { return _mm_set_ss(*from); }
SSE_FUNCTION __m128 _mm_load1_ps(const float* from) { return SseFromFloats(vld1q_dup_f32(from)); }
SSE_FUNCTION void _mm_store_ps(float* to, __m128 a) { vst1q_f32(to, a.v); }
SSE_FUNCTION void _mm_storeu_ps(float* to, __m128 a) { vst1q_f32(to, a.v); }
SSE_FUNCTION void _mm_store_ss(float* to, __m128 a) { *to = vgetq_lane_f32(a.v, 0); }
SSE_FUNCTION float _mm_cvtss_f32(__m128 a) { return vgetq_lane_f32(a.v, 0); }

// ---- sums on all four numbers

SSE_FUNCTION __m128 _mm_add_ps(__m128 a, __m128 b) { return SseFromFloats(vaddq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_sub_ps(__m128 a, __m128 b) { return SseFromFloats(vsubq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_mul_ps(__m128 a, __m128 b) { return SseFromFloats(vmulq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_div_ps(__m128 a, __m128 b) { return SseFromFloats(vdivq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_sqrt_ps(__m128 a) { return SseFromFloats(vsqrtq_f32(a.v)); }
// (x86 takes the second when either is NaN or both are zero, NEON's own minimum and maximum don't)
SSE_FUNCTION __m128 _mm_min_ps(__m128 a, __m128 b) { return SseFromFloats(vbslq_f32(vcltq_f32(a.v, b.v), a.v, b.v)); }
SSE_FUNCTION __m128 _mm_max_ps(__m128 a, __m128 b) { return SseFromFloats(vbslq_f32(vcgtq_f32(a.v, b.v), a.v, b.v)); }

// ---- sums on the lowest number; the other three are those of a

SSE_FUNCTION __m128 _mm_add_ss(__m128 a, __m128 b) { return SseWithLowest(a, SseLowest(a) + SseLowest(b)); }
SSE_FUNCTION __m128 _mm_sub_ss(__m128 a, __m128 b) { return SseWithLowest(a, SseLowest(a) - SseLowest(b)); }
SSE_FUNCTION __m128 _mm_mul_ss(__m128 a, __m128 b) { return SseWithLowest(a, SseLowest(a) * SseLowest(b)); }
SSE_FUNCTION __m128 _mm_sqrt_ss(__m128 a) { return SseWithLowest(a, __builtin_sqrtf(SseLowest(a))); }
SSE_FUNCTION __m128 _mm_move_ss(__m128 a, __m128 b) { return SseWithLowest(a, SseLowest(b)); }

// ---- 1 / a and 1 / root a. x86 estimates these to 12 bits; the exact value here is within that, and also gives infinity
// for zero

SSE_FUNCTION __m128 _mm_rcp_ps(__m128 a) { return SseFromFloats(vdivq_f32(vdupq_n_f32(1), a.v)); }
SSE_FUNCTION __m128 _mm_rsqrt_ps(__m128 a) { return SseFromFloats(vdivq_f32(vdupq_n_f32(1), vsqrtq_f32(a.v))); }
SSE_FUNCTION __m128 _mm_rsqrt_ss(__m128 a) { return SseWithLowest(a, 1.0f / __builtin_sqrtf(SseLowest(a))); }

// ---- bits and comparisons

SSE_FUNCTION __m128 _mm_and_ps(__m128 a, __m128 b) { return SseFromMask(vandq_u32(SseBits(a), SseBits(b))); }
SSE_FUNCTION __m128 _mm_andnot_ps(__m128 a, __m128 b) { return SseFromMask(vbicq_u32(SseBits(b), SseBits(a))); }
SSE_FUNCTION __m128 _mm_or_ps(__m128 a, __m128 b) { return SseFromMask(vorrq_u32(SseBits(a), SseBits(b))); }
SSE_FUNCTION __m128 _mm_xor_ps(__m128 a, __m128 b) { return SseFromMask(veorq_u32(SseBits(a), SseBits(b))); }
SSE_FUNCTION __m128 _mm_cmpeq_ps(__m128 a, __m128 b) { return SseFromMask(vceqq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_cmplt_ps(__m128 a, __m128 b) { return SseFromMask(vcltq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_cmple_ps(__m128 a, __m128 b) { return SseFromMask(vcleq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_cmpgt_ps(__m128 a, __m128 b) { return SseFromMask(vcgtq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_cmpge_ps(__m128 a, __m128 b) { return SseFromMask(vcgeq_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_cmplt_ss(__m128 a, __m128 b) { return SseFromMask(vsetq_lane_u32(SseLowest(a) < SseLowest(b) ? 0xFFFFFFFFu : 0u, SseBits(a), 0)); }
// (the four signs as the lowest four bits of a number)
SSE_FUNCTION int _mm_movemask_ps(__m128 a) { const int32x4_t places = { 0, 1, 2, 3 }; return (int)vaddvq_u32(vshlq_u32(vshrq_n_u32(SseBits(a), 31), places)); }

// ---- other orders of the numbers

SSE_FUNCTION __m128 _mm_unpacklo_ps(__m128 a, __m128 b) { return SseFromFloats(vzip1q_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_unpackhi_ps(__m128 a, __m128 b) { return SseFromFloats(vzip2q_f32(a.v, b.v)); }
SSE_FUNCTION __m128 _mm_movehl_ps(__m128 a, __m128 b) { return SseFromFloats(vcombine_f32(vget_high_f32(b.v), vget_high_f32(a.v))); }
SSE_FUNCTION __m128 _mm_movelh_ps(__m128 a, __m128 b) { return SseFromFloats(vcombine_f32(vget_low_f32(a.v), vget_low_f32(b.v))); }
#define _MM_SHUFFLE(z, y, x, w) (((z) << 6) | ((y) << 4) | ((x) << 2) | (w))
#define _mm_shuffle_ps(a, b, order) SseFromFloats(__builtin_shufflevector((a).v, (b).v, \
	(order) & 3, ((order) >> 2) & 3, (((order) >> 4) & 3) + 4, (((order) >> 6) & 3) + 4))
#define _MM_TRANSPOSE4_PS(row0, row1, row2, row3) \
	do \
	{ \
		__m128 t0_ = _mm_unpacklo_ps(row0, row1), t1_ = _mm_unpackhi_ps(row0, row1); \
		__m128 t2_ = _mm_unpacklo_ps(row2, row3), t3_ = _mm_unpackhi_ps(row2, row3); \
		(row0) = _mm_movelh_ps(t0_, t2_); \
		(row1) = _mm_movehl_ps(t2_, t0_); \
		(row2) = _mm_movelh_ps(t1_, t3_); \
		(row3) = _mm_movehl_ps(t3_, t1_); \
	} while (0)

// ---- while waiting for another thread

#ifdef __x86_64__ // (a simulator)
SSE_FUNCTION void _mm_pause() { __asm__ volatile("pause"); }
#else
SSE_FUNCTION void _mm_pause() { __asm__ volatile("yield"); }
#endif

// clang-format on

#include "emmintrin.h"
