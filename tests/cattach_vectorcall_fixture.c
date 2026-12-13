#ifndef THAVA_VECTORCALL_REFERENCE
#define THAVA_VECTORCALL_BUILD
#endif
#include "cattach_vectorcall_fixture.h"

#ifdef THAVA_VECTORCALL_REFERENCE
#include <inttypes.h>
#include <stdio.h>

int main(void) {
    const int payload = 3;
    printf("%.10g\n", vc_mixed(1, 2.5f, &payload, 4.25, 5.5f, 6.5, 7.5f, 8, 9.5));
    printf("%.10g\n", vc_spaced(1.0f, 2.0, 3.0f, 4.0, 5, 6.0, 7.0f));
    printf("%.10g\n", vc_float(1.5f, 3.0f));
    printf("%" PRIu64 "\n", vc_mask(UINT64_MAX - 1));
    const __m128 a = _mm_setr_ps(1, 2, 3, 4);
    const __m128 b = _mm_setr_ps(10, 20, 30, 40);
    const __m128 sum = vc_add128(a, b);
    const __m128d doubles = vc_addpd(_mm_setr_pd(1.25, 2.5), _mm_setr_pd(3.5, 4.25));
    const __m128i integers = vc_identity_i(_mm_set_epi64x(123, -1));
    const VcPair pair = {a, b};
    const VcPair mixed = vc_hva_mixed(7, b, pair, b, 1.25);
    const __m128 spilled = vc_spilled(a, a, a, a, a, pair, b);
    const VcArray array = vc_array(a);
    const __m128 total = vc_sum_array(vc_array(a));
    printf("%.10g\n%.10g\n", sum.m128_f32[1], sum.m128_f32[3]);
    printf("%.10g\n%.10g\n", doubles.m128d_f64[0], doubles.m128d_f64[1]);
    printf("%" PRIu64 "\n%" PRIu64 "\n", integers.m128i_u64[0], integers.m128i_u64[1]);
    printf("%.10g\n%.10g\n", mixed.first.m128_f32[2], mixed.second.m128_f32[3]);
    printf("%.10g\n%.10g\n%.10g\n", spilled.m128_f32[0],
           array.values[2].m128_f32[2], total.m128_f32[3]);
    return 0;
}

#else

double __vectorcall vc_mixed(int a, float b, const int *c, double d,
                            float e, double f, float g, int h, double i) {
    return a + b * 2 + *c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8 + i * 9;
}

double __vectorcall vc_spaced(float a, double b, float c, double d, int e, double f, float g) {
    return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g;
}

float __vectorcall vc_float(float a, float b) {
    return a + b;
}

uint64_t __vectorcall vc_mask(uint64_t value) {
    return value | UINT64_C(1);
}

__m128 __vectorcall vc_add128(__m128 a, __m128 b) {
    return _mm_add_ps(a, b);
}

__m128d __vectorcall vc_addpd(__m128d a, __m128d b) {
    return _mm_add_pd(a, b);
}

__m128i __vectorcall vc_identity_i(__m128i a) {
    return a;
}

VcPair __vectorcall vc_hva_mixed(int marker, __m128 lead, VcPair pair,
                                __m128 next, double scalar) {
    if (marker != 7 || scalar != 1.25) {
        VcPair zero = {_mm_setzero_ps(), _mm_setzero_ps()};
        return zero;
    }
    VcPair result = {_mm_add_ps(pair.first, lead), _mm_add_ps(pair.second, next)};
    return result;
}

__m128 __vectorcall vc_spilled(__m128 a, __m128 b, __m128 c, __m128 d,
                              __m128 e, VcPair pair, __m128 last) {
    return _mm_add_ps(_mm_add_ps(_mm_add_ps(a, b), _mm_add_ps(c, d)),
                      _mm_add_ps(e, _mm_add_ps(_mm_add_ps(pair.first, pair.second), last)));
}

VcArray __vectorcall vc_array(__m128 input) {
    const __m128 twice = _mm_add_ps(input, input);
    VcArray result = {{input, twice, _mm_add_ps(twice, input), _mm_add_ps(twice, twice)}};
    return result;
}

__m128 __vectorcall vc_sum_array(VcArray input) {
    return _mm_add_ps(_mm_add_ps(input.values[0], input.values[1]),
                      _mm_add_ps(input.values[2], input.values[3]));
}

#endif
