// ----------------------------------------------------------------
// File: v128.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/base.h>
#include "numericlimits.h"

#if defined F_CPU_SIMD_EMULATED
#	undef F_CPU_SIMD_SSE
#	undef F_CPU_SIMD_NEON
#	include <framework/base/math/math.h>
#elif defined F_CPU_SIMD_SSE
#	include <smmintrin.h> // SSE4.1
#	if defined __FMA__ || defined __AVX2__
#		include <immintrin.h> // FMA
#	endif
#elif defined F_CPU_SIMD_NEON
#	include <arm_neon.h> // AArch64
#endif

// Prevent undefined behavior due to ODR violations in unit tests which mix different SIMD modes
#if defined F_CPU_SIMD_EMULATED
	inline namespace v128Emu {
#else
	inline namespace v128Native {
#endif

// ----------------------------------------------------------------
// Class:		v128
// Description:	128-bit SIMD vector abstraction
//				Provides a unified interface for SIMD operations and
//				supports both float32 and int32 types. There is also
//				an emulated path for reference.
// ----------------------------------------------------------------
class alignas(16) v128
{
private:
#if defined F_CPU_SIMD_SSE
	__m128 m;

public:
	F_INLINE v128() = default;
	F_INLINE v128(__m128 v) : m(v) {}
#elif defined F_CPU_SIMD_NEON
	float32x4_t m;

public:
	F_INLINE v128() = default;
	F_INLINE v128(float32x4_t v) : m(v) {}
#else
	union
	{
		float32 f32[4];
		int32 i32[4];
	} u;

public:
	F_INLINE constexpr v128() = default;
	F_INLINE constexpr explicit v128(float32 f) { u.f32[0] = u.f32[1] = u.f32[2] = u.f32[3] = f; }
	F_INLINE constexpr explicit v128(int32 i) { u.i32[0] = u.i32[1] = u.i32[2] = u.i32[3] = i; }
	F_INLINE constexpr v128(float32 x, float32 y, float32 z, float32 w) { u.f32[0] = x; u.f32[1] = y; u.f32[2] = z; u.f32[3] = w; }
	F_INLINE constexpr v128(int32 x, int32 y, int32 z, int32 w) { u.i32[0] = x; u.i32[1] = y; u.i32[2] = z; u.i32[3] = w; }
#endif

	// Create a vector with all elements set to zero
	F_INLINE static v128 Zero()
	{
#if defined F_CPU_SIMD_SSE
		return _mm_setzero_ps();
#elif defined F_CPU_SIMD_NEON
		return vdupq_n_f32(0.0f);
#else
		return v128(0.0f);
#endif
	}

	// Create a vector with all elements set to the same float value
	F_INLINE static v128 Scalar(float32 f)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_set1_ps(f);
#elif defined F_CPU_SIMD_NEON
		return vdupq_n_f32(f);
#else
		return v128(f);
#endif
	}

	// Create a vector with all elements set to the same 32-bit integer value (reinterpreted as float)
	F_INLINE static v128 Scalar_i32(int i)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_set1_epi32(i));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vdupq_n_s32(i));
#else
		return v128(i);
#endif
	}

	// Create a vector with all elements set to positive infinity
	F_INLINE static v128 Inf() { return Scalar(FNumericLimits<float32>::GetInf()); }

	// Create a vector with all elements set to negative infinity
	F_INLINE static v128 NegInf() { return Scalar(FNumericLimits<float32>::GetNegInf()); }

	// Load four float values into a vector
	F_INLINE static v128 Load(float32 x, float32 y, float32 z, float32 w)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_setr_ps(x, y, z, w);
#elif defined F_CPU_SIMD_NEON
		alignas(16) const float32 v[4] = { x, y, z, w };
		return vld1q_f32(v);
#else
		return v128(x, y, z, w);
#endif
	}

	// Load four 32-bit integer values into a vector (reinterpreted as float)
	F_INLINE static v128 Load_i32(int32 x, int32 y, int32 z, int32 w)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_setr_epi32(x, y, z, w));
#elif defined F_CPU_SIMD_NEON
		alignas(16) const int32 v[4] = { x, y, z, w };
		return vreinterpretq_f32_s32(vld1q_s32(v));
#else
		return v128(x, y, z, w);
#endif
	}

	// Load four float values from aligned memory
	F_INLINE static v128 Load(const float32* p)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_load_ps(p);
#elif defined F_CPU_SIMD_NEON
		return vld1q_f32(p);
#else
		return v128(p[0], p[1], p[2], p[3]);
#endif
	}

	// Load four 32-bit integers from aligned memory (reinterpreted as float)
	F_INLINE static v128 Load_i32(const int32* p)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_load_si128(reinterpret_cast<const __m128i*>(p)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vld1q_s32(p));
#else
		return v128(p[0], p[1], p[2], p[3]);
#endif
	}

	// Load four unsigned bytes and zero-extend into 32-bit integer lanes (reinterpreted as float)
	F_INLINE static v128 Load_u8_i32(const uint8* p)
	{
#if defined F_CPU_SIMD_SSE
		const uint32 Packed = uint32(p[0]) | (uint32(p[1]) << 8) | (uint32(p[2]) << 16) | (uint32(p[3]) << 24);
		return _mm_castsi128_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128(int32(Packed))));
#elif defined F_CPU_SIMD_NEON
		const uint32 Packed = uint32(p[0]) | (uint32(p[1]) << 8) | (uint32(p[2]) << 16) | (uint32(p[3]) << 24);
		const uint8x8_t Bytes = vreinterpret_u8_u32(vdup_n_u32(Packed));
		const uint16x4_t W16 = vget_low_u16(vmovl_u8(Bytes));
		return vreinterpretq_f32_u32(vmovl_u16(W16));
#else
		return v128(int32(p[0]), int32(p[1]), int32(p[2]), int32(p[3]));
#endif
	}

	// Load four unsigned bytes and widen into float lanes (0..255 as float)
	F_INLINE static v128 Load_u8_f32(const uint8* p)
	{
#if defined F_CPU_SIMD_SSE
		const uint32 Packed = uint32(p[0]) | (uint32(p[1]) << 8) | (uint32(p[2]) << 16) | (uint32(p[3]) << 24);
		return _mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128(int32(Packed))));
#elif defined F_CPU_SIMD_NEON
		const uint32 Packed = uint32(p[0]) | (uint32(p[1]) << 8) | (uint32(p[2]) << 16) | (uint32(p[3]) << 24);
		const uint8x8_t Bytes = vreinterpret_u8_u32(vdup_n_u32(Packed));
		const uint16x4_t W16 = vget_low_u16(vmovl_u8(Bytes));
		return vcvtq_f32_s32(vreinterpretq_s32_u32(vmovl_u16(W16)));
#else
		return v128(float32(p[0]), float32(p[1]), float32(p[2]), float32(p[3]));
#endif
	}

	// Store four float values to aligned memory
	F_INLINE static void Store(const v128 v, float32* p)
	{
#if defined F_CPU_SIMD_SSE
		_mm_store_ps(p, v.m);
#elif defined F_CPU_SIMD_NEON
		vst1q_f32(p, v.m);
#else
		p[0] = v.u.f32[0];
		p[1] = v.u.f32[1];
		p[2] = v.u.f32[2];
		p[3] = v.u.f32[3];
#endif
	}

	// Store four 32-bit integers to aligned memory (reinterpreted from float)
	F_INLINE static void Store_i32(const v128 v, int32* p)
	{
#if defined F_CPU_SIMD_SSE
		_mm_store_si128(reinterpret_cast<__m128i*>(p), _mm_castps_si128(v.m));
#elif defined F_CPU_SIMD_NEON
		vst1q_s32(p, vreinterpretq_s32_f32(v.m));
#else
		p[0] = v.u.i32[0];
		p[1] = v.u.i32[1];
		p[2] = v.u.i32[2];
		p[3] = v.u.i32[3];
#endif
	}

	// Insert float element at compile-time index
	template <uint i>
	F_INLINE static v128 Insert(const v128 v, float32 f)
	{
#if defined F_CPU_SIMD_SSE
		// _mm_insert_ps: src (bits 6-7), dst (bits 4-5), zero_mask (bits 0-3)
		return _mm_insert_ps(v.m, _mm_set_ss(f), i << 4);
#elif defined F_CPU_SIMD_NEON
		return vsetq_lane_f32(f, v.m, i);
#else
		v128 r = v;
		r.u.f32[i] = f;
		return r;
#endif
	}

	// Insert integer element at compile-time index (reinterpreted as float)
	template <uint i>
	F_INLINE static v128 Insert_i32(const v128 v, int32 n)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_insert_epi32(_mm_castps_si128(v.m), n, i));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vsetq_lane_s32(n, vreinterpretq_s32_f32(v.m), i));
#else
		v128 r = v;
		r.u.i32[i] = n;
		return r;
#endif
	}

	// Extract float element i from vector
	template <uint i>
	F_INLINE static float32 Extract(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		if constexpr (i == 0) return _mm_cvtss_f32(v.m);
		else if constexpr (i == 1) return _mm_cvtss_f32(_mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(0, 0, 0, 1)));
		else if constexpr (i == 2) return _mm_cvtss_f32(_mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(0, 0, 0, 2)));
		else return _mm_cvtss_f32(_mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(0, 0, 0, 3)));
#elif defined F_CPU_SIMD_NEON
		return vgetq_lane_f32(v.m, i);
#else
		return v.u.f32[i];
#endif
	}

	// Extract integer element i from vector (reinterpreted from float)
	template <uint i>
	F_INLINE static int32 Extract_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		const __m128i vi = _mm_castps_si128(v.m);
		if constexpr (i == 0) return _mm_cvtsi128_si32(vi);
		else if constexpr (i == 1) return _mm_extract_epi32(vi, 1);
		else if constexpr (i == 2) return _mm_extract_epi32(vi, 2);
		else return _mm_extract_epi32(vi, 3);
#elif defined F_CPU_SIMD_NEON
		return vgetq_lane_s32(vreinterpretq_s32_f32(v.m), i);
#else
		return v.u.i32[i];
#endif
	}

	// Arithmetic

	// Element-wise negation (-v)
	F_INLINE static v128 Negate(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_xor_ps(v.m, _mm_castsi128_ps(_mm_set1_epi32(0x80000000)));
#elif defined F_CPU_SIMD_NEON
		return vnegq_f32(v.m);
#else
		return v128(-v.u.f32[0], -v.u.f32[1], -v.u.f32[2], -v.u.f32[3]);
#endif
	}

	// Element-wise negation (-v) with per-lane enable mask
	template <bool x, bool y, bool z, bool w>
	F_INLINE static v128 Negate(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_xor_ps(v.m, _mm_castsi128_ps(_mm_setr_epi32(x ? 0x80000000 : 0, y ? 0x80000000 : 0, z ? 0x80000000 : 0, w ? 0x80000000 : 0)));
#elif defined F_CPU_SIMD_NEON
		uint32x4_t mask = vdupq_n_u32(0);
		if constexpr (x) mask = vsetq_lane_u32(0x80000000u, mask, 0);
		if constexpr (y) mask = vsetq_lane_u32(0x80000000u, mask, 1);
		if constexpr (z) mask = vsetq_lane_u32(0x80000000u, mask, 2);
		if constexpr (w) mask = vsetq_lane_u32(0x80000000u, mask, 3);
		return vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(v.m), mask));
#else
		return v128(
			x ? -v.u.f32[0] : v.u.f32[0],
			y ? -v.u.f32[1] : v.u.f32[1],
			z ? -v.u.f32[2] : v.u.f32[2],
			w ? -v.u.f32[3] : v.u.f32[3]
		);
#endif
	}

	// Element-wise negation for integers (-v)
	F_INLINE static v128 Negate_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_sub_epi32(_mm_setzero_si128(), _mm_castps_si128(v.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vnegq_s32(vreinterpretq_s32_f32(v.m)));
#else
		return v128(-v.u.i32[0], -v.u.i32[1], -v.u.i32[2], -v.u.i32[3]);
#endif
	}

	// Element-wise negation for integers (-v) with per-lane enable mask
	template <bool x, bool y, bool z, bool w>
	F_INLINE static v128 Negate_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		const __m128i Mask = _mm_setr_epi32(x ? -1 : 0, y ? -1 : 0, z ? -1 : 0, w ? -1 : 0);
		return _mm_castsi128_ps(_mm_sub_epi32(_mm_xor_si128(_mm_castps_si128(v.m), Mask), Mask));
#elif defined F_CPU_SIMD_NEON
		int32x4_t mask = vdupq_n_s32(0);
		if constexpr (x) mask = vsetq_lane_s32(-1, mask, 0);
		if constexpr (y) mask = vsetq_lane_s32(-1, mask, 1);
		if constexpr (z) mask = vsetq_lane_s32(-1, mask, 2);
		if constexpr (w) mask = vsetq_lane_s32(-1, mask, 3);
		return vreinterpretq_f32_s32(vsubq_s32(veorq_s32(vreinterpretq_s32_f32(v.m), mask), mask));
#else
		return v128(
			x ? -v.u.i32[0] : v.u.i32[0],
			y ? -v.u.i32[1] : v.u.i32[1],
			z ? -v.u.i32[2] : v.u.i32[2],
			w ? -v.u.i32[3] : v.u.i32[3]
		);
#endif
	}

	// Element-wise addition of two vectors
	F_INLINE static v128 Add(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_add_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vaddq_f32(v0.m, v1.m);
#else
		return v128(v0.u.f32[0] + v1.u.f32[0], v0.u.f32[1] + v1.u.f32[1], v0.u.f32[2] + v1.u.f32[2], v0.u.f32[3] + v1.u.f32[3]);
#endif
	}

	// Element-wise addition of two integer vectors
	F_INLINE static v128 Add_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_add_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vaddq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] + v1.u.i32[0], v0.u.i32[1] + v1.u.i32[1], v0.u.i32[2] + v1.u.i32[2], v0.u.i32[3] + v1.u.i32[3]);
#endif
	}

	// Element-wise subtraction of two vectors
	F_INLINE static v128 Sub(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_sub_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vsubq_f32(v0.m, v1.m);
#else
		return v128(v0.u.f32[0] - v1.u.f32[0], v0.u.f32[1] - v1.u.f32[1], v0.u.f32[2] - v1.u.f32[2], v0.u.f32[3] - v1.u.f32[3]);
#endif
	}

	// Element-wise subtraction of two integer vectors
	F_INLINE static v128 Sub_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_sub_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vsubq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] - v1.u.i32[0], v0.u.i32[1] - v1.u.i32[1], v0.u.i32[2] - v1.u.i32[2], v0.u.i32[3] - v1.u.i32[3]);
#endif
	}

	// Element-wise multiplication of two vectors
	F_INLINE static v128 Mul(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_mul_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vmulq_f32(v0.m, v1.m);
#else
		return v128(v0.u.f32[0] * v1.u.f32[0], v0.u.f32[1] * v1.u.f32[1], v0.u.f32[2] * v1.u.f32[2], v0.u.f32[3] * v1.u.f32[3]);
#endif
	}

	// Element-wise multiplication of two integer vectors
	F_INLINE static v128 Mul_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_mullo_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vmulq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] * v1.u.i32[0], v0.u.i32[1] * v1.u.i32[1], v0.u.i32[2] * v1.u.i32[2], v0.u.i32[3] * v1.u.i32[3]);
#endif
	}

	// Element-wise division of two vectors
	F_INLINE static v128 Div(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_div_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vdivq_f32(v0.m, v1.m);
#else
		return v128(v0.u.f32[0] / v1.u.f32[0], v0.u.f32[1] / v1.u.f32[1], v0.u.f32[2] / v1.u.f32[2], v0.u.f32[3] / v1.u.f32[3]);
#endif
	}

	// Multiply-add: element-wise (v0 * v1) + v3
	F_INLINE static v128 MulAdd(const v128 v0, const v128 v1, const v128 v3)
	{
#if defined F_CPU_SIMD_SSE
#	if defined __FMA__ || defined __AVX2__
		return _mm_fmadd_ps(v0.m, v1.m, v3.m);
#	else
		return _mm_add_ps(_mm_mul_ps(v0.m, v1.m), v3.m);
#	endif
#elif defined F_CPU_SIMD_NEON
		return vfmaq_f32(v3.m, v0.m, v1.m);
#else
		return v128(v0.u.f32[0] * v1.u.f32[0] + v3.u.f32[0], v0.u.f32[1] * v1.u.f32[1] + v3.u.f32[1], v0.u.f32[2] * v1.u.f32[2] + v3.u.f32[2], v0.u.f32[3] * v1.u.f32[3] + v3.u.f32[3]);
#endif
	}

	// Negated multiply-add: element-wise v3 - (v0 * v1)
	F_INLINE static v128 NegMulAdd(const v128 v0, const v128 v1, const v128 v3)
	{
#if defined F_CPU_SIMD_SSE
#	if defined __FMA__ || defined __AVX2__
		return _mm_fnmadd_ps(v0.m, v1.m, v3.m);
#	else
		return _mm_sub_ps(v3.m, _mm_mul_ps(v0.m, v1.m));
#	endif
#elif defined F_CPU_SIMD_NEON
		return vfmsq_f32(v3.m, v0.m, v1.m);
#else
		return v128(v3.u.f32[0] - v0.u.f32[0] * v1.u.f32[0], v3.u.f32[1] - v0.u.f32[1] * v1.u.f32[1], v3.u.f32[2] - v0.u.f32[2] * v1.u.f32[2], v3.u.f32[3] - v0.u.f32[3] * v1.u.f32[3]);
#endif
	}

	// Horizontal add: adds adjacent pairs (x+y, z+w, x+y, z+w)
	F_INLINE static v128 HAdd(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_hadd_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vpaddq_f32(v0.m, v1.m);
#else
		return v128(v0.u.f32[0] + v0.u.f32[1], v0.u.f32[2] + v0.u.f32[3], v1.u.f32[0] + v1.u.f32[1], v1.u.f32[2] + v1.u.f32[3]);
#endif
	}

	// Horizontal add for integers: adds adjacent pairs (x+y, z+w, x+y, z+w)
	F_INLINE static v128 HAdd_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_hadd_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vpaddq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] + v0.u.i32[1], v0.u.i32[2] + v0.u.i32[3], v1.u.i32[0] + v1.u.i32[1], v1.u.i32[2] + v1.u.i32[3]);
#endif
	}

	// Horizontal sum: adds all four components (x+y+z+w, x+y+z+w, x+y+z+w, x+y+z+w)
	F_INLINE static v128 HSum(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		const __m128 PartialSum = _mm_hadd_ps(v.m, v.m);
		return _mm_hadd_ps(PartialSum, PartialSum);
#elif defined F_CPU_SIMD_NEON
		return vdupq_n_f32(vaddvq_f32(v.m));
#else
		return v128(v.u.f32[0] + v.u.f32[1] + v.u.f32[2] + v.u.f32[3]);
#endif
	}

	// Horizontal sum for integers: adds all four components (x+y+z+w, x+y+z+w, x+y+z+w, x+y+z+w)
	F_INLINE static v128 HSum_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		const __m128i PartialSum = _mm_hadd_epi32(_mm_castps_si128(v.m), _mm_castps_si128(v.m));
		return _mm_castsi128_ps(_mm_hadd_epi32(PartialSum, PartialSum));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vdupq_n_s32(vaddvq_s32(vreinterpretq_s32_f32(v.m))));
#else
		return v128(v.u.i32[0] + v.u.i32[1] + v.u.i32[2] + v.u.i32[3]);
#endif
	}

	// 3-element dot product (result in x component only)
	F_INLINE static v128 Dot3(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_dp_ps(v0.m, v1.m, 0x7F);
#elif defined F_CPU_SIMD_NEON
		return vdupq_n_f32(vaddvq_f32(vsetq_lane_f32(0.0f, vmulq_f32(v0.m, v1.m), 3)));
#else
		return v128(v0.u.f32[0] * v1.u.f32[0] + v0.u.f32[1] * v1.u.f32[1] + v0.u.f32[2] * v1.u.f32[2]);
#endif
	}

	// 4-element dot product (result in x component only)
	F_INLINE static v128 Dot4(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_dp_ps(v0.m, v1.m, 0xFF);
#elif defined F_CPU_SIMD_NEON
		return vdupq_n_f32(vaddvq_f32(vmulq_f32(v0.m, v1.m)));
#else
		return v128(v0.u.f32[0] * v1.u.f32[0] + v0.u.f32[1] * v1.u.f32[1] + v0.u.f32[2] * v1.u.f32[2] + v0.u.f32[3] * v1.u.f32[3]);
#endif
	}

	// Element-wise reciprocal (1/x)
	F_INLINE static v128 Rcp(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_div_ps(_mm_set1_ps(1.0f), v.m);
#elif defined F_CPU_SIMD_NEON
		return vdivq_f32(vdupq_n_f32(1.0f), v.m);
#else
		return v128(1.0f / v.u.f32[0], 1.0f / v.u.f32[1], 1.0f / v.u.f32[2], 1.0f / v.u.f32[3]);
#endif
	}

	// Element-wise reciprocal estimate (1/x, fast but less accurate)
	F_INLINE static v128 RcpEst(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_rcp_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		const float32x4_t Est = vrecpeq_f32(v.m);
		return vmulq_f32(Est, vrecpsq_f32(Est, v.m));
#else
		return v128(FMath::Rcp(v.u.f32[0]), FMath::Rcp(v.u.f32[1]), FMath::Rcp(v.u.f32[2]), FMath::Rcp(v.u.f32[3]));
#endif
	}

	// Element-wise square (x*x)
	F_INLINE static v128 Square(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_mul_ps(v.m, v.m);
#elif defined F_CPU_SIMD_NEON
		return vmulq_f32(v.m, v.m);
#else
		return v128(FMath::Square(v.u.f32[0]), FMath::Square(v.u.f32[1]), FMath::Square(v.u.f32[2]), FMath::Square(v.u.f32[3]));
#endif
	}

	// Element-wise square root
	F_INLINE static v128 Sqrt(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_sqrt_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		return vsqrtq_f32(v.m);
#else
		return v128(FMath::Sqrt(v.u.f32[0]), FMath::Sqrt(v.u.f32[1]), FMath::Sqrt(v.u.f32[2]), FMath::Sqrt(v.u.f32[3]));
#endif
	}

	// Element-wise reciprocal square root (1/sqrt(x))
	F_INLINE static v128 SqrtRcp(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		// _mm_rsqrt_ps: ~12-bit precision, +1 N-R iteration: ~24-bit precision
		const __m128 x0 = _mm_rsqrt_ps(v.m);
		// Newton-Raphson refinement: x1 = x0 * (1.5 - 0.5 * v * x0 * x0)
		return _mm_mul_ps(x0, _mm_sub_ps(_mm_set1_ps(1.5f), _mm_mul_ps(_mm_mul_ps(v.m, _mm_set1_ps(0.5f)), _mm_mul_ps(x0, x0))));
#elif defined F_CPU_SIMD_NEON
		// vsqrtq_f32 + vdivq_f32: full 32-bit precision
		return vdivq_f32(vdupq_n_f32(1.0f), vsqrtq_f32(v.m));
#else
		return v128(FMath::SqrtRcp(v.u.f32[0]), FMath::SqrtRcp(v.u.f32[1]), FMath::SqrtRcp(v.u.f32[2]), FMath::SqrtRcp(v.u.f32[3]));
#endif
	}

	// Element-wise reciprocal square root estimate (1/sqrt(x), fast but less accurate)
	F_INLINE static v128 SqrtRcpEst(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		// ~12-bit precision
		return _mm_rsqrt_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		// vrsqrteq_f32: ~8-bit precision, +1 N-R iteration: ~16-bit precision
		const float32x4_t Est = vrsqrteq_f32(v.m);
		return vmulq_f32(Est, vrsqrtsq_f32(v.m, vmulq_f32(Est, Est)));
#else
		return v128(FMath::SqrtRcp(v.u.f32[0]), FMath::SqrtRcp(v.u.f32[1]), FMath::SqrtRcp(v.u.f32[2]), FMath::SqrtRcp(v.u.f32[3]));
#endif
	}

	// Element-wise absolute value
	F_INLINE static v128 Abs(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_andnot_ps(_mm_set1_ps(-0.0f), v.m);
#elif defined F_CPU_SIMD_NEON
		return vabsq_f32(v.m);
#else
		return v128(FMath::Abs(v.u.f32[0]), FMath::Abs(v.u.f32[1]), FMath::Abs(v.u.f32[2]), FMath::Abs(v.u.f32[3]));
#endif
	}

	// Element-wise absolute value
	F_INLINE static v128 Abs_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_abs_epi32(_mm_castps_si128(v.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vabsq_s32(vreinterpretq_s32_f32(v.m)));
#else
		return v128(FMath::Abs(v.u.i32[0]), FMath::Abs(v.u.i32[1]), FMath::Abs(v.u.i32[2]), FMath::Abs(v.u.i32[3]));
#endif
	}

	// Element-wise minimum of two vectors
	F_INLINE static v128 Min(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_min_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vminq_f32(v0.m, v1.m);
#else
		return v128(FMin(v0.u.f32[0], v1.u.f32[0]), FMin(v0.u.f32[1], v1.u.f32[1]), FMin(v0.u.f32[2], v1.u.f32[2]), FMin(v0.u.f32[3], v1.u.f32[3])
		);
#endif
	}

	// Element-wise maximum of two vectors
	F_INLINE static v128 Max(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_max_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vmaxq_f32(v0.m, v1.m);
#else
		return v128(FMax(v0.u.f32[0], v1.u.f32[0]), FMax(v0.u.f32[1], v1.u.f32[1]), FMax(v0.u.f32[2], v1.u.f32[2]), FMax(v0.u.f32[3], v1.u.f32[3]));
#endif
	}

	// Element-wise minimum of two integer vectors
	F_INLINE static v128 Min_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_min_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vminq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(FMin(v0.u.i32[0], v1.u.i32[0]), FMin(v0.u.i32[1], v1.u.i32[1]), FMin(v0.u.i32[2], v1.u.i32[2]), FMin(v0.u.i32[3], v1.u.i32[3]));
#endif
	}

	// Element-wise maximum of two integer vectors
	F_INLINE static v128 Max_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_max_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vmaxq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(FMax(v0.u.i32[0], v1.u.i32[0]), FMax(v0.u.i32[1], v1.u.i32[1]), FMax(v0.u.i32[2], v1.u.i32[2]), FMax(v0.u.i32[3], v1.u.i32[3]));
#endif
	}

	// Element-wise clamp between two vectors
	F_INLINE static v128 Clamp(const v128 v, const v128 Min, const v128 Max)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_min_ps(_mm_max_ps(v.m, Min.m), Max.m);
#elif defined F_CPU_SIMD_NEON
		return vminq_f32(vmaxq_f32(v.m, Min.m), Max.m);
#else
		return v128(
			FClamp(v.u.f32[0], Min.u.f32[0], Max.u.f32[0]),
			FClamp(v.u.f32[1], Min.u.f32[1], Max.u.f32[1]),
			FClamp(v.u.f32[2], Min.u.f32[2], Max.u.f32[2]),
			FClamp(v.u.f32[3], Min.u.f32[3], Max.u.f32[3])
		);
#endif
	}

	// Element-wise clamp between two integer vectors
	F_INLINE static v128 Clamp_i32(const v128 v, const v128 Min, const v128 Max)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_min_epi32(_mm_max_epi32(_mm_castps_si128(v.m), _mm_castps_si128(Min.m)), _mm_castps_si128(Max.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vminq_s32(vmaxq_s32(vreinterpretq_s32_f32(v.m), vreinterpretq_s32_f32(Min.m)), vreinterpretq_s32_f32(Max.m)));
#else
		return v128(
			FClamp(v.u.i32[0], Min.u.i32[0], Max.u.i32[0]),
			FClamp(v.u.i32[1], Min.u.i32[1], Max.u.i32[1]),
			FClamp(v.u.i32[2], Min.u.i32[2], Max.u.i32[2]),
			FClamp(v.u.i32[3], Min.u.i32[3], Max.u.i32[3])
		);
#endif
	}

	// Element-wise Floor (round toward -infinity)
	F_INLINE static v128 Floor(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_floor_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		return vrndmq_f32(v.m);
#else
		return v128(FMath::Floor(v.u.f32[0]), FMath::Floor(v.u.f32[1]), FMath::Floor(v.u.f32[2]), FMath::Floor(v.u.f32[3]));
#endif
	}

	// Element-wise Ceil (round toward +infinity)
	F_INLINE static v128 Ceil(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_ceil_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		return vrndpq_f32(v.m);
#else
		return v128(FMath::Ceil(v.u.f32[0]), FMath::Ceil(v.u.f32[1]), FMath::Ceil(v.u.f32[2]), FMath::Ceil(v.u.f32[3]));
#endif
	}

	// Element-wise Trunc (round toward zero)
	F_INLINE static v128 Trunc(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_round_ps(v.m, _MM_FROUND_TRUNC);
#elif defined F_CPU_SIMD_NEON
		return vrndq_f32(v.m);
#else
		return v128(FMath::Trunc(v.u.f32[0]), FMath::Trunc(v.u.f32[1]), FMath::Trunc(v.u.f32[2]), FMath::Trunc(v.u.f32[3]));
#endif
	}

	// Element-wise Round (round to nearest integer, ties to even)
	F_INLINE static v128 Round(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_round_ps(v.m, _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
#elif defined F_CPU_SIMD_NEON
		return vrndnq_f32(v.m);
#else
		return v128(FMath::RoundToNearestEven(v.u.f32[0]), FMath::RoundToNearestEven(v.u.f32[1]), FMath::RoundToNearestEven(v.u.f32[2]), FMath::RoundToNearestEven(v.u.f32[3]));
#endif
	}

	// Returns true if any elements sign bit is set (e.g. true from comparison)
	F_INLINE static bool Any(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_movemask_ps(v.m) != 0;
#elif defined F_CPU_SIMD_NEON
		return vmaxvq_u32(vshrq_n_u32(vreinterpretq_u32_f32(v.m), 31)) != 0;
#else
		return ((v.u.i32[0] | v.u.i32[1] | v.u.i32[2] | v.u.i32[3]) & 0x80000000) != 0;
#endif
	}

	// Returns true if all elements sign bits are set (e.g. true from comparison)
	F_INLINE static bool All(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return (_mm_movemask_ps(v.m) & 0xF) == 0xF;
#elif defined F_CPU_SIMD_NEON
		return vminvq_u32(vshrq_n_u32(vreinterpretq_u32_f32(v.m), 31)) != 0;
#else
		return ((v.u.i32[0] & v.u.i32[1] & v.u.i32[2] & v.u.i32[3]) & 0x80000000) != 0;
#endif
	}

	// Element-wise equality comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareEQ(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmpeq_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vceqq_f32(v0.m, v1.m));
#else
		return v128(
			v0.u.f32[0] == v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] == v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] == v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] == v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise equality comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareEQ_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_cmpeq_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vceqq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(
			v0.u.i32[0] == v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] == v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] == v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] == v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise inequality comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareNEQ(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmpneq_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vmvnq_u32(vceqq_f32(v0.m, v1.m)));
#else
		return v128(
			v0.u.f32[0] != v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] != v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] != v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] != v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise inequality comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareNEQ_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_xor_si128(_mm_cmpeq_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)), _mm_set1_epi32(0xFFFFFFFF)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vmvnq_u32(vceqq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m))));
#else
		return v128(
			v0.u.i32[0] != v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] != v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] != v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] != v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise greater-than-or-equal comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareGE(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmpge_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcgeq_f32(v0.m, v1.m));
#else
		return v128(
			v0.u.f32[0] >= v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] >= v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] >= v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] >= v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise greater-than-or-equal comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareGE_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_xor_si128(_mm_cmplt_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)), _mm_set1_epi32(0xFFFFFFFF)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcgeq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(
			v0.u.i32[0] >= v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] >= v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] >= v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] >= v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise greater-than comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareG(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmpgt_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcgtq_f32(v0.m, v1.m));
#else
		return v128(
			v0.u.f32[0] > v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] > v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] > v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] > v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise greater-than comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareG_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcgtq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(
			v0.u.i32[0] > v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] > v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] > v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] > v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise less-than-or-equal comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareLE(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmple_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcleq_f32(v0.m, v1.m));
#else
		return v128(
			v0.u.f32[0] <= v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] <= v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] <= v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] <= v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise less-than-or-equal comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareLE_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_xor_si128(_mm_cmpgt_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)), _mm_set1_epi32(0xFFFFFFFF)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcleq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(
			v0.u.i32[0] <= v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] <= v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] <= v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] <= v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise less-than comparison (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareL(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cmplt_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcltq_f32(v0.m, v1.m));
#else
		return v128(
			v0.u.f32[0] < v1.u.f32[0] ? ~0 : 0,
			v0.u.f32[1] < v1.u.f32[1] ? ~0 : 0,
			v0.u.f32[2] < v1.u.f32[2] ? ~0 : 0,
			v0.u.f32[3] < v1.u.f32[3] ? ~0 : 0
		);
#endif
	}

	// Element-wise less-than comparison for integers (returns 0xFFFFFFFF if true, 0 if false)
	F_INLINE static v128 CompareL_i32(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_cmplt_epi32(_mm_castps_si128(v0.m), _mm_castps_si128(v1.m)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vcltq_s32(vreinterpretq_s32_f32(v0.m), vreinterpretq_s32_f32(v1.m)));
#else
		return v128(
			v0.u.i32[0] < v1.u.i32[0] ? ~0 : 0,
			v0.u.i32[1] < v1.u.i32[1] ? ~0 : 0,
			v0.u.i32[2] < v1.u.i32[2] ? ~0 : 0,
			v0.u.i32[3] < v1.u.i32[3] ? ~0 : 0
		);
#endif
	}

	// Shuffle one vector
	template<uint i0, uint i1, uint i2, uint i3>
	F_INLINE static v128 Shuffle1(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(i3, i2, i1, i0));
#elif defined F_CPU_SIMD_NEON
		return __builtin_shufflevector(v.m, v.m, i0, i1, i2, i3);
#else
		return v128(v.u.f32[i0], v.u.f32[i1], v.u.f32[i2], v.u.f32[i3]);
#endif
	}

	// Shuffle two vectors
	template<uint i0, uint i1, uint i2, uint i3>
	F_INLINE static v128 Shuffle2(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v0.m, v1.m, _MM_SHUFFLE(i3, i2, i1, i0));
#elif defined F_CPU_SIMD_NEON
		return __builtin_shufflevector(v0.m, v1.m, i0, i1, 4 + i2, 4 + i3);
#else
		return v128(v0.u.f32[i0], v0.u.f32[i1], v1.u.f32[i2], v1.u.f32[i3]);
#endif
	}

	// Rotate vector right by 1 element: (x,y,z,w) -> (w,x,y,z)
	F_INLINE static v128 RotateR(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(2, 1, 0, 3));
#elif defined F_CPU_SIMD_NEON
		return vextq_f32(v.m, v.m, 3);
#else
		return v128(v.u.f32[3], v.u.f32[0], v.u.f32[1], v.u.f32[2]);
#endif
	}

	// Rotate vector right by 2 elements: (x,y,z,w) -> (z,w,x,y)
	F_INLINE static v128 RotateR2(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(1, 0, 3, 2));
#elif defined F_CPU_SIMD_NEON
		return vextq_f32(v.m, v.m, 2);
#else
		return v128(v.u.f32[2], v.u.f32[3], v.u.f32[0], v.u.f32[1]);
#endif
	}

	// Rotate vector left by 1 element: (x,y,z,w) -> (y,z,w,x)
	F_INLINE static v128 RotateL(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(0, 3, 2, 1));
#elif defined F_CPU_SIMD_NEON
		return vextq_f32(v.m, v.m, 1);
#else
		return v128(v.u.f32[1], v.u.f32[2], v.u.f32[3], v.u.f32[0]);
#endif
	}

	// Rotate vector left by 2 elements: (x,y,z,w) -> (z,w,x,y)
	F_INLINE static v128 RotateL2(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(1, 0, 3, 2));
#elif defined F_CPU_SIMD_NEON
		return vextq_f32(v.m, v.m, 2);
#else
		return v128(v.u.f32[2], v.u.f32[3], v.u.f32[0], v.u.f32[1]);
#endif
	}

	// Broadcast element i to all elements of the vector
	template <uint i>
	F_INLINE static v128 Splat(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		if constexpr (i == 0) return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(0, 0, 0, 0));
		else if constexpr (i == 1) return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(1, 1, 1, 1));
		else if constexpr (i == 2) return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(2, 2, 2, 2));
		else return _mm_shuffle_ps(v.m, v.m, _MM_SHUFFLE(3, 3, 3, 3));
#elif defined F_CPU_SIMD_NEON
		if constexpr (i == 0) return vdupq_laneq_f32(v.m, 0);
		else if constexpr (i == 1) return vdupq_laneq_f32(v.m, 1);
		else if constexpr (i == 2) return vdupq_laneq_f32(v.m, 2);
		else return vdupq_laneq_f32(v.m, 3);
#else
		if constexpr (i == 0) return v128(v.u.f32[0]);
		else if constexpr (i == 1) return v128(v.u.f32[1]);
		else if constexpr (i == 2) return v128(v.u.f32[2]);
		else return v128(v.u.f32[3]);
#endif
	}

	// Duplicate low elements: (x, y, z, w) -> (x, x, z, z)
	F_INLINE static v128 DupLow(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_moveldup_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		return vtrn1q_f32(v.m, v.m);
#else
		return v128(v.u.f32[0], v.u.f32[0], v.u.f32[2], v.u.f32[2]);
#endif
	}

	// Duplicate high elements: (x, y, z, w) -> (y, y, w, w)
	F_INLINE static v128 DupHigh(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_movehdup_ps(v.m);
#elif defined F_CPU_SIMD_NEON
		return vtrn2q_f32(v.m, v.m);
#else
		return v128(v.u.f32[1], v.u.f32[1], v.u.f32[3], v.u.f32[3]);
#endif
	}

	// Concatenate low halves: (l.x, l.y, h.x, h.y)
	F_INLINE static v128 ConcatLow(const v128 l, const v128 h)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_movelh_ps(l.m, h.m);
#elif defined F_CPU_SIMD_NEON
		return vcombine_f32(vget_low_f32(l.m), vget_low_f32(h.m));
#else
		return v128(l.u.f32[0], l.u.f32[1], h.u.f32[0], h.u.f32[1]);
#endif
	}

	// Concatenate high halves: (l.z, l.w, h.z, h.w)
	F_INLINE static v128 ConcatHigh(const v128 l, const v128 h)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_movehl_ps(h.m, l.m);
#elif defined F_CPU_SIMD_NEON
		return vcombine_f32(vget_high_f32(l.m), vget_high_f32(h.m));
#else
		return v128(l.u.f32[2], l.u.f32[3], h.u.f32[2], h.u.f32[3]);
#endif
	}

	// Interleave low elements: (l.x, h.x, l.y, h.y)
	F_INLINE static v128 InterleaveLow(const v128 l, const v128 h)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_unpacklo_ps(l.m, h.m);
#elif defined F_CPU_SIMD_NEON
		return vzip1q_f32(l.m, h.m);
#else
		return v128(l.u.f32[0], h.u.f32[0], l.u.f32[1], h.u.f32[1]);
#endif
	}

	// Interleave high elements: (l.z, h.z, l.w, h.w)
	F_INLINE static v128 InterleaveHigh(const v128 l, const v128 h)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_unpackhi_ps(l.m, h.m);
#elif defined F_CPU_SIMD_NEON
		return vzip2q_f32(l.m, h.m);
#else
		return v128(l.u.f32[2], h.u.f32[2], l.u.f32[3], h.u.f32[3]);
#endif
	}

	// Bitwise NOT of a vector
	F_INLINE static v128 Not(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_xor_ps(v.m, _mm_castsi128_ps(_mm_set1_epi32(0xFFFFFFFF)));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vmvnq_u32(vreinterpretq_u32_f32(v.m)));
#else
		return v128(~v.u.i32[0], ~v.u.i32[1], ~v.u.i32[2], ~v.u.i32[3]);
#endif
	}

	// Bitwise AND of two vectors
	F_INLINE static v128 And(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_and_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(v0.m), vreinterpretq_u32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] & v1.u.i32[0], v0.u.i32[1] & v1.u.i32[1], v0.u.i32[2] & v1.u.i32[2], v0.u.i32[3] & v1.u.i32[3]);
#endif
	}

	// Bitwise OR of two vectors
	F_INLINE static v128 Or(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_or_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vorrq_u32(vreinterpretq_u32_f32(v0.m), vreinterpretq_u32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] | v1.u.i32[0], v0.u.i32[1] | v1.u.i32[1], v0.u.i32[2] | v1.u.i32[2], v0.u.i32[3] | v1.u.i32[3]);
#endif
	}

	// Bitwise XOR of two vectors
	F_INLINE static v128 Xor(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_xor_ps(v0.m, v1.m);
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(veorq_u32(vreinterpretq_u32_f32(v0.m), vreinterpretq_u32_f32(v1.m)));
#else
		return v128(v0.u.i32[0] ^ v1.u.i32[0], v0.u.i32[1] ^ v1.u.i32[1], v0.u.i32[2] ^ v1.u.i32[2], v0.u.i32[3] ^ v1.u.i32[3]);
#endif
	}

	// Shift vector left by n bytes (element-wise bit shift, not byte shuffle)
	template <uint nBytes> requires (nBytes <= 16)
	F_INLINE static v128 ShiftLeftByte(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_slli_si128(_mm_castps_si128(v.m), nBytes));
#elif defined F_CPU_SIMD_NEON
		if constexpr (nBytes == 0)
			return v;
		else if constexpr (nBytes >= 16)
			return Zero();
		else
			return vreinterpretq_f32_u8(vextq_u8(vdupq_n_u8(0), vreinterpretq_u8_f32(v.m), 16 - nBytes));
#else
		v128 r;
		const uint8* pSrc = reinterpret_cast<const uint8*>(&v.u.i32[0]);
		uint8* pDst = reinterpret_cast<uint8*>(&r.u.i32[0]);

		for (uint i = 0; i < 16; i++)
			pDst[i] = i < nBytes ? 0 : pSrc[i - nBytes];

		return r;
#endif
	}

	// Shift each 32-bit integer lane left by nBits
	template <uint nBits> requires (nBits < 32)
	F_INLINE static v128 ShiftLeft_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_slli_epi32(_mm_castps_si128(v.m), nBits));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vshlq_n_s32(vreinterpretq_s32_f32(v.m), nBits));
#else
		return v128(v.u.i32[0] << nBits, v.u.i32[1] << nBits, v.u.i32[2] << nBits, v.u.i32[3] << nBits);
#endif
	}

	// Shift each 32-bit integer lane right by nBits (logical / unsigned)
	template <uint nBits> requires (nBits < 32)
	F_INLINE static v128 ShiftRight_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_srli_epi32(_mm_castps_si128(v.m), nBits));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_u32(vshrq_n_u32(vreinterpretq_u32_f32(v.m), nBits));
#else
		return v128(int32(uint32(v.u.i32[0]) >> nBits), int32(uint32(v.u.i32[1]) >> nBits), int32(uint32(v.u.i32[2]) >> nBits), int32(uint32(v.u.i32[3]) >> nBits));
#endif
	}

	// Select elements from v0 or v1 based on Mask (MSB of each component)
	// Mask is typically the result of a Comparison (0xFFFFFFFF or 0x00000000)
	F_INLINE static v128 Select(const v128 v0, const v128 v1, const v128 Mask)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_blendv_ps(v0.m, v1.m, Mask.m);
#elif defined F_CPU_SIMD_NEON
		return vbslq_f32(vreinterpretq_u32_f32(Mask.m), v1.m, v0.m);
#else
		return Or(And(v1, Mask), And(v0, Not(Mask)));
#endif
	}

	// Select elements from v0 or v1 based on compile-time mask
	// Template parameters are treated as indices for v0 and v1, 0 = v0 and 1 = v1
	template <uint x, uint y, uint z, uint w>
	F_INLINE static v128 Select(const v128 v0, const v128 v1)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_blend_ps(v0.m, v1.m, (x ? 0b0001 : 0) | (y ? 0b0010 : 0) | (z ? 0b0100 : 0) | (w ? 0b1000 : 0));
#elif defined F_CPU_SIMD_NEON
		uint32x4_t mask = vdupq_n_u32(0);
		if constexpr (x) mask = vsetq_lane_u32(0xFFFFFFFFu, mask, 0);
		if constexpr (y) mask = vsetq_lane_u32(0xFFFFFFFFu, mask, 1);
		if constexpr (z) mask = vsetq_lane_u32(0xFFFFFFFFu, mask, 2);
		if constexpr (w) mask = vsetq_lane_u32(0xFFFFFFFFu, mask, 3);
		return vbslq_f32(mask, v1.m, v0.m);
#else
		return v128(x ? v1.u.f32[0] : v0.u.f32[0], y ? v1.u.f32[1] : v0.u.f32[1], z ? v1.u.f32[2] : v0.u.f32[2], w ? v1.u.f32[3] : v0.u.f32[3]);
#endif
	}

	// Replace W component of v with W component of w (keep X,Y,Z from v)
	F_INLINE static v128 ReplaceW(const v128 v, const v128 w)
	{
		return Select<0,0,0,1>(v, w);
	}

	// Pack four floats to four signed 8-bit integers with saturation, return as uint32
	F_INLINE static uint32 Pack_int8(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		__m128i iv;
		iv = _mm_cvttps_epi32(v.m);
		iv = _mm_packs_epi32(iv, iv);
		iv = _mm_packs_epi16(iv, iv);
		return _mm_cvtsi128_si32(iv);
#elif defined F_CPU_SIMD_NEON
		const int16x4_t iv16 = vqmovn_s32(vcvtq_s32_f32(v.m));
		return vget_lane_u32(vreinterpret_u32_s8(vqmovn_s16(vcombine_s16(iv16, iv16))), 0);
#else
		uint32 Packed = 0;
		Packed |= uint8(int(FClamp(v.u.f32[0], -128.0f, 127.0f)));
		Packed |= uint8(int(FClamp(v.u.f32[1], -128.0f, 127.0f))) << 8;
		Packed |= uint8(int(FClamp(v.u.f32[2], -128.0f, 127.0f))) << 16;
		Packed |= uint8(int(FClamp(v.u.f32[3], -128.0f, 127.0f))) << 24;
		return Packed;
#endif
	}

	// Pack four floats to four unsigned 8-bit integers with saturation, return as uint32
	F_INLINE static uint32 Pack_uint8(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		__m128i iv;
		iv = _mm_cvttps_epi32(v.m);
		iv = _mm_packus_epi32(iv, iv);
		iv = _mm_packus_epi16(iv, iv);
		return _mm_cvtsi128_si32(iv);
#elif defined F_CPU_SIMD_NEON
		const uint16x4_t uv16 = vqmovun_s32(vcvtq_s32_f32(v.m));
		return vget_lane_u32(vreinterpret_u32_u8(vqmovn_u16(vcombine_u16(uv16, uv16))), 0);
#else
		uint32 Packed = 0;
		Packed |= uint32(FClamp(v.u.f32[0], 0.0f, 255.0f));
		Packed |= uint32(FClamp(v.u.f32[1], 0.0f, 255.0f)) << 8;
		Packed |= uint32(FClamp(v.u.f32[2], 0.0f, 255.0f)) << 16;
		Packed |= uint32(FClamp(v.u.f32[3], 0.0f, 255.0f)) << 24;
		return Packed;
#endif
	}

	// Convert four floats to four 32-bit integers using truncation
	F_INLINE static v128 Cast_i32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_castsi128_ps(_mm_cvttps_epi32(v.m));
#elif defined F_CPU_SIMD_NEON
		return vreinterpretq_f32_s32(vcvtq_s32_f32(v.m));
#else
		return v128(int32(v.u.f32[0]), int32(v.u.f32[1]), int32(v.u.f32[2]), int32(v.u.f32[3]));
#endif
	}

	// Convert four 32-bit integers to four floats
	F_INLINE static v128 Cast_f32(const v128 v)
	{
#if defined F_CPU_SIMD_SSE
		return _mm_cvtepi32_ps(_mm_castps_si128(v.m));
#elif defined F_CPU_SIMD_NEON
		return vcvtq_f32_s32(vreinterpretq_s32_f32(v.m));
#else
		return v128(float32(v.u.i32[0]), float32(v.u.i32[1]), float32(v.u.i32[2]), float32(v.u.i32[3]));
#endif
	}

};

} // End of namespace
