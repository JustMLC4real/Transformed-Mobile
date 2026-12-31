// The SSE2 intrinsics that the game uses, on ARM's NEON: whole numbers. See xmmintrin.h, which has the types and the
// functions that start with Sse.
#pragma once
#include "xmmintrin.h"

// One function a line, as a table.
// clang-format off

// ---- from numbers and memory, and back

SSE_FUNCTION __m128i _mm_setzero_si128() { return SseFromInts(vdupq_n_s32(0)); }
SSE_FUNCTION __m128i _mm_setr_epi32(int a, int b, int c, int d) { int32x4_t v = { a, b, c, d }; return SseFromInts(v); }
SSE_FUNCTION __m128i _mm_set_epi32(int d, int c, int b, int a) { return _mm_setr_epi32(a, b, c, d); }
SSE_FUNCTION __m128i _mm_loadl_epi64(const __m128i* from) { return SseFromInts(vreinterpretq_s32_s64(vcombine_s64(vld1_s64((const int64_t*)from), vdup_n_s64(0)))); }
SSE_FUNCTION int _mm_cvtsi128_si32(__m128i a) { return vgetq_lane_s32(a.v, 0); }

// ---- four numbers of 32 bits

SSE_FUNCTION __m128i _mm_add_epi32(__m128i a, __m128i b) { return SseFromInts(vaddq_s32(a.v, b.v)); }
SSE_FUNCTION __m128i _mm_cmpeq_epi32(__m128i a, __m128i b) { return SseFromInts(vreinterpretq_s32_u32(vceqq_s32(a.v, b.v))); }
SSE_FUNCTION __m128i _mm_and_si128(__m128i a, __m128i b) { return SseFromInts(vandq_s32(a.v, b.v)); }
SSE_FUNCTION __m128i _mm_or_si128(__m128i a, __m128i b) { return SseFromInts(vorrq_s32(a.v, b.v)); }

// ---- eight numbers of 16 bits

SSE_FUNCTION __m128i _mm_add_epi16(__m128i a, __m128i b) { return SseFromInts(vreinterpretq_s32_s16(vaddq_s16(vreinterpretq_s16_s32(a.v), vreinterpretq_s16_s32(b.v)))); }
SSE_FUNCTION __m128i _mm_srai_epi16(__m128i a, int bits) { return SseFromInts(vreinterpretq_s32_s16(vshlq_s16(vreinterpretq_s16_s32(a.v), vdupq_n_s16((short)-bits)))); }
SSE_FUNCTION __m128i _mm_packus_epi16(__m128i a, __m128i b) { return SseFromInts(vreinterpretq_s32_u8(vcombine_u8(vqmovun_s16(vreinterpretq_s16_s32(a.v)), vqmovun_s16(vreinterpretq_s16_s32(b.v))))); }

// ---- to and from numbers with a fraction

SSE_FUNCTION __m128 _mm_castsi128_ps(__m128i a) { return SseFromFloats(vreinterpretq_f32_s32(a.v)); }
SSE_FUNCTION __m128 _mm_cvtepi32_ps(__m128i a) { return SseFromFloats(vcvtq_f32_s32(a.v)); }

// clang-format on

// x86 gives 0x80000000 for NaN and for what is out of range, NEON the nearest number that fits
SSE_FUNCTION __m128i _mm_cvttps_epi32(__m128 a)
{
	uint32x4_t fits =
		vandq_u32(vcgeq_f32(a.v, vdupq_n_f32(-2147483648.0f)), vcltq_f32(a.v, vdupq_n_f32(2147483648.0f)));
	return SseFromInts(vbslq_s32(fits, vcvtq_s32_f32(a.v), vdupq_n_s32((int)0x80000000)));
}
