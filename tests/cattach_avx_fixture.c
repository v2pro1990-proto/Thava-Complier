#ifndef THAVA_AVX_REFERENCE
#define THAVA_AVX_BUILD
#endif
#include "cattach_avx_fixture.h"

#ifdef THAVA_AVX_REFERENCE
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static float lane(__m256 value, int i) {
    float lanes[8];
    _mm256_storeu_ps(lanes, value);
    return lanes[i];
}

int main(void) {
    const __m256 a = _mm256_setr_ps(1, 2, 3, 4, 5, 6, 7, 8);
    const __m256 b = _mm256_setr_ps(10, 20, 30, 40, 50, 60, 70, 80);
    const __m128 low = _mm_setr_ps(1, 2, 3, 4);
    const VcWidePair pair = {a, b};
    const VcWidePair mixed = avx_mix(7, low, pair, b, 1.25);
    const VcWideQuad quad = avx_quad(a);
    const __m256d dbl = avx_add_d(_mm256_setr_pd(1.25, 2.5, 3.5, 4.25),
                                 _mm256_setr_pd(3.5, 4.25, 5.25, 6.5));
    const uint64_t input[] = {UINT64_MAX, 123, UINT64_C(0x8000000000000000), 456};
    __m256i bits;
    memcpy(&bits, input, sizeof(bits));
    bits = avx_bits(bits);
    uint64_t result[4];
    memcpy(result, &bits, sizeof(result));
    double doubles[4];
    _mm256_storeu_pd(doubles, dbl);
    printf("%.10g\n", lane(avx_add(a, b), 7));
    printf("%.10g\n%.10g\n", doubles[0], doubles[3]);
    printf("%" PRIu64 "\n%" PRIu64 "\n", result[0], result[2]);
    printf("%.10g\n%.10g\n", lane(mixed.first, 6), lane(mixed.second, 7));
    printf("%.10g\n", lane(avx_spill(a, a, a, a, a, pair, b), 7));
    printf("%.10g\n%.10g\n", lane(quad.values[3], 5), lane(avx_fold(avx_quad(a)), 7));
    const __m128 cascade = avx_cascade(quad, b, low, pair, pair, 2.0);
    printf("%.10g\n", cascade.m128_f32[0]);
    printf("%.10g\n", lane(avx_get_add()(a, b), 7));
    printf("%.10g\n", lane(avx_call_add(avx_add, a, b), 7));
    return 0;
}

#else

__m256 __vectorcall avx_add(__m256 a, __m256 b) {
    return _mm256_add_ps(a, b);
}

WideVecFn avx_get_add(void) { return avx_add; }

__m256 __vectorcall avx_call_add(WideVecFn fn, __m256 a, __m256 b) {
    return fn(a, b);
}

__m256d __vectorcall avx_add_d(__m256d a, __m256d b) {
    return _mm256_add_pd(a, b);
}

__m256i __vectorcall avx_bits(__m256i a) {
    return a;
}

VcWidePair __vectorcall avx_mix(int marker, __m128 low, VcWidePair pair,
                               __m256 high, double scalar) {
    const float bias = (float)marker + _mm_cvtss_f32(low) + (float)scalar;
    VcWidePair result = {_mm256_add_ps(pair.first, _mm256_set1_ps(bias)),
                         _mm256_add_ps(pair.second, high)};
    return result;
}

__m256 __vectorcall avx_spill(__m256 a, __m256 b, __m256 c, __m256 d,
                             __m256 e, VcWidePair pair, __m256 last) {
    return _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(a, b), _mm256_add_ps(c, d)),
                         _mm256_add_ps(e, _mm256_add_ps(_mm256_add_ps(pair.first, pair.second), last)));
}

VcWideQuad __vectorcall avx_quad(__m256 input) {
    const __m256 twice = _mm256_add_ps(input, input);
    VcWideQuad result = {{input, twice, _mm256_add_ps(twice, input), _mm256_add_ps(twice, twice)}};
    return result;
}

__m256 __vectorcall avx_fold(VcWideQuad input) {
    return _mm256_add_ps(_mm256_add_ps(input.values[0], input.values[1]),
                         _mm256_add_ps(input.values[2], input.values[3]));
}

__m128 __vectorcall avx_cascade(VcWideQuad spilled, __m256 hi, __m128 low,
                                VcWidePair pair, VcWidePair tail, double scalar) {
    const __m256 combined = _mm256_add_ps(spilled.values[3], _mm256_add_ps(pair.second, tail.first));
    return _mm_add_ps(low, _mm_add_ps(_mm_set1_ps((float)scalar),
           _mm256_extractf128_ps(_mm256_add_ps(combined, hi), 1)));
}
#endif
