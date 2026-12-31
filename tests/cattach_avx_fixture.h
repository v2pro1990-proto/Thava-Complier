#pragma once
#include <immintrin.h>

#ifdef THAVA_AVX_BUILD
#define AVX_API __declspec(dllexport)
#else
#define AVX_API __declspec(dllimport)
#endif

typedef struct VcWidePair {
    __m256 first;
    __m256 second;
} VcWidePair;

typedef struct VcWideQuad {
    __m256 values[4];
} VcWideQuad;

AVX_API __m256 __vectorcall avx_add(__m256 a, __m256 b);
AVX_API __m256d __vectorcall avx_add_d(__m256d a, __m256d b);
AVX_API __m256i __vectorcall avx_bits(__m256i a);
AVX_API VcWidePair __vectorcall avx_mix(int marker, __m128 low, VcWidePair pair,
                                     __m256 high, double scalar);
AVX_API __m256 __vectorcall avx_spill(__m256 a, __m256 b, __m256 c, __m256 d,
                                   __m256 e, VcWidePair pair, __m256 last);
AVX_API VcWideQuad __vectorcall avx_quad(__m256 input);
AVX_API __m256 __vectorcall avx_fold(VcWideQuad input);
AVX_API __m128 __vectorcall avx_cascade(VcWideQuad spilled, __m256 hi, __m128 low,
                                       VcWidePair pair, VcWidePair tail, double scalar);
typedef __m256 (__vectorcall *WideVecFn)(__m256, __m256);
AVX_API WideVecFn avx_get_add(void);
AVX_API __m256 __vectorcall avx_call_add(WideVecFn fn, __m256 a, __m256 b);
#undef AVX_API
