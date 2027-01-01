/*
  Copyright (C) 2026 aubio-ledfx contributors

  This file is part of aubio.

  aubio is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  aubio is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with aubio.  If not, see <http://www.gnu.org/licenses/>.

*/

/** \file

  Private: the few vector operations that tempo/livebeat_net.h needs, for the
  one instruction set that the compiler's flags allow: AVX-512, AVX2 with FMA
  and F16C, SSE2, NEON, or plain C. VN is the number of floats in a vector vf,
  and MR how many tokens a kernel takes at once: as many sums as the registers
  hold. half_t is how a float is kept where memory counts: 16 bits where the
  instruction set converts them, else a float.

*/

#ifndef AUBIO_NN_SIMD_H
#define AUBIO_NN_SIMD_H
#include <stdint.h>
#include <string.h>
#if defined(_MSC_VER) && !defined(__clang__)
#define NN_INLINE static __forceinline
#define NN_RESTRICT __restrict
#define NN_UNROLL
#elif defined(__clang__)
#define NN_INLINE static inline __attribute__((always_inline))
#define NN_RESTRICT __restrict__
#define NN_UNROLL _Pragma("clang loop unroll(full)")
#else
#define NN_INLINE static inline __attribute__((always_inline))
#define NN_RESTRICT __restrict__
#define NN_UNROLL _Pragma("GCC unroll 16")
#endif
#if defined(__AVX512F__) && !defined(NN_NO_AVX512)
#include <immintrin.h>
#define VN 16
#define NN_ISA "avx512"
#define MR 8
typedef __m512 vf;
#define vload(p) _mm512_loadu_ps(p)
#define vstore(p, a) _mm512_storeu_ps(p, a)
#define vset(x) _mm512_set1_ps(x)
#define vadd(a, b) _mm512_add_ps(a, b)
#define vsub(a, b) _mm512_sub_ps(a, b)
#define vmul(a, b) _mm512_mul_ps(a, b)
#define vdiv(a, b) _mm512_div_ps(a, b)
#define vmax(a, b) _mm512_max_ps(a, b)
#define vfma(a, b, c) _mm512_fmadd_ps(a, b, c) /* a b + c */
#define vabs(a) _mm512_abs_ps(a)
#define vsum(a) _mm512_reduce_add_ps(a)
#define vhmax(a) _mm512_reduce_max_ps(a)
NN_INLINE vf vpow2(vf n) {
  return _mm512_castsi512_ps(_mm512_slli_epi32(
      _mm512_add_epi32(_mm512_cvtps_epi32(n), _mm512_set1_epi32(127)), 23));
}
NN_INLINE vf vround(vf x) { return _mm512_roundscale_ps(x, 0); }
typedef uint16_t half_t;
#define vloadh(p) _mm512_cvtph_ps(_mm256_loadu_si256((const __m256i *)(p)))
#define vstoreh(p, a) _mm256_storeu_si256((__m256i *)(p), _mm512_cvtps_ph(a, 0))
#elif defined(__AVX2__) && !defined(NN_NO_AVX2)
#include <immintrin.h>
#define VN 8
#define NN_ISA "avx2"
#define MR 4
typedef __m256 vf;
#define vload(p) _mm256_loadu_ps(p)
#define vstore(p, a) _mm256_storeu_ps(p, a)
#define vset(x) _mm256_set1_ps(x)
#define vadd(a, b) _mm256_add_ps(a, b)
#define vsub(a, b) _mm256_sub_ps(a, b)
#define vmul(a, b) _mm256_mul_ps(a, b)
#define vdiv(a, b) _mm256_div_ps(a, b)
#define vmax(a, b) _mm256_max_ps(a, b)
#define vfma(a, b, c) _mm256_fmadd_ps(a, b, c)
#define vabs(a) _mm256_andnot_ps(_mm256_set1_ps(-0.f), a)
NN_INLINE vf vpow2(vf n) {
  return _mm256_castsi256_ps(_mm256_slli_epi32(
      _mm256_add_epi32(_mm256_cvtps_epi32(n), _mm256_set1_epi32(127)), 23));
}
NN_INLINE vf vround(vf x) { return _mm256_round_ps(x, 8); }
typedef uint16_t half_t;
#define vloadh(p) _mm256_cvtph_ps(_mm_loadu_si128((const __m128i *)(p)))
#define vstoreh(p, a) _mm_storeu_si128((__m128i *)(p), _mm256_cvtps_ph(a, 0))
#elif defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define VN 4
#define NN_ISA "sse2"
#define MR 2
typedef __m128 vf;
#define vload(p) _mm_loadu_ps(p)
#define vstore(p, a) _mm_storeu_ps(p, a)
#define vset(x) _mm_set1_ps(x)
#define vadd(a, b) _mm_add_ps(a, b)
#define vsub(a, b) _mm_sub_ps(a, b)
#define vmul(a, b) _mm_mul_ps(a, b)
#define vdiv(a, b) _mm_div_ps(a, b)
#define vmax(a, b) _mm_max_ps(a, b)
#define vfma(a, b, c) _mm_add_ps(_mm_mul_ps(a, b), c)
#define vabs(a) _mm_andnot_ps(_mm_set1_ps(-0.f), a)
NN_INLINE vf vpow2(vf n) {
  return _mm_castsi128_ps(_mm_slli_epi32(
      _mm_add_epi32(_mm_cvtps_epi32(n), _mm_set1_epi32(127)), 23));
}
NN_INLINE vf vround(vf x) { return _mm_cvtepi32_ps(_mm_cvtps_epi32(x)); }
#elif defined(__ARM_NEON) || defined(_M_ARM64)
#include <arm_neon.h>
#define VN 4
typedef float32x4_t vf;
#define vload(p) vld1q_f32(p)
#define vstore(p, a) vst1q_f32(p, a)
#define vset(x) vdupq_n_f32(x)
#define vadd(a, b) vaddq_f32(a, b)
#define vsub(a, b) vsubq_f32(a, b)
#define vmul(a, b) vmulq_f32(a, b)
#define vmax(a, b) vmaxq_f32(a, b)
#define vabs(a) vabsq_f32(a)
#if defined(__aarch64__) || defined(_M_ARM64)
#define NN_ISA "neon64"
#define MR 4
#define vdiv(a, b) vdivq_f32(a, b)
#define vfma(a, b, c) vfmaq_f32(c, a, b)
NN_INLINE vf vround(vf x) { return vrndnq_f32(x); }
NN_INLINE vf vpow2(vf n) {
  return vreinterpretq_f32_s32(
      vshlq_n_s32(vaddq_s32(vcvtnq_s32_f32(n), vdupq_n_s32(127)), 23));
}
typedef uint16_t half_t;
#define vloadh(p) vcvt_f32_f16(vreinterpret_f16_u16(vld1_u16(p)))
#define vstoreh(p, a) vst1_u16(p, vreinterpret_u16_f16(vcvt_f16_f32(a)))
#else
#define NN_ISA "neon32"
#define MR 2
#define vfma(a, b, c) vmlaq_f32(c, a, b)
NN_INLINE vf vdiv(vf a, vf b) {
  vf r = vrecpeq_f32(b);
  r = vmulq_f32(r, vrecpsq_f32(b, r));
  r = vmulq_f32(r, vrecpsq_f32(b, r));
  return vmulq_f32(a, r);
}
NN_INLINE vf vround(vf x) {
  vf h = vbslq_f32(vdupq_n_u32(0x80000000u), x, vdupq_n_f32(.5f));
  return vcvtq_f32_s32(vcvtq_s32_f32(vaddq_f32(x, h)));
}
NN_INLINE vf vpow2(vf n) {
  return vreinterpretq_f32_s32(
      vshlq_n_s32(vaddq_s32(vcvtq_s32_f32(n), vdupq_n_s32(127)), 23));
}
#endif
#else /* plain C */
#include <math.h>
#define VN 1
#define NN_ISA "plain"
#define MR 1
typedef float vf;
#define vload(p) (*(p))
#define vstore(p, a) (*(p) = (a))
#define vset(x) (x)
#define vadd(a, b) ((a) + (b))
#define vsub(a, b) ((a) - (b))
#define vmul(a, b) ((a) * (b))
#define vdiv(a, b) ((a) / (b))
#define vmax(a, b) ((a) > (b) ? (a) : (b))
#define vfma(a, b, c) ((a) * (b) + (c))
#define vabs(a) fabsf(a)
#define vround(x) rintf(x)
#define vpow2(n) ldexpf(1.f, (int)(n))
#endif
#ifndef vloadh /* no half floats here */
typedef float half_t;
#define vloadh(p) vload(p)
#define vstoreh(p, a) vstore(p, a)
#endif
#ifndef vsum
NN_INLINE float vsum(vf a) {
  float t[VN], s = 0;
  int i;
  vstore(t, a);
  for (i = 0; i < VN; i++)
    s += t[i];
  return s;
}
NN_INLINE float vhmax(vf a) {
  float t[VN], s;
  int i;
  vstore(t, a);
  s = t[0];
  for (i = 1; i < VN; i++)
    s = t[i] > s ? t[i] : s;
  return s;
}
#endif
#endif
