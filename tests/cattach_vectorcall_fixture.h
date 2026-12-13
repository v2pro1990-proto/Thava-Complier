#pragma once
#include <stdint.h>
#include <emmintrin.h>

#ifdef THAVA_VECTORCALL_BUILD
#define VECTORCALL_API __declspec(dllexport)
#else
#define VECTORCALL_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

VECTORCALL_API double __vectorcall vc_mixed(int a, float b, const int *c, double d,
                                         float e, double f, float g, int h, double i);
VECTORCALL_API double __vectorcall vc_spaced(float a, double b, float c, double d,
                                          int e, double f, float g);
VECTORCALL_API float __vectorcall vc_float(float a, float b);
VECTORCALL_API uint64_t __vectorcall vc_mask(uint64_t value);

typedef struct VcPair {
    __m128 first;
    __m128 second;
} VcPair;

typedef struct VcArray {
    __m128 values[4];
} VcArray;

VECTORCALL_API __m128 __vectorcall vc_add128(__m128 a, __m128 b);
VECTORCALL_API __m128d __vectorcall vc_addpd(__m128d a, __m128d b);
VECTORCALL_API __m128i __vectorcall vc_identity_i(__m128i a);
VECTORCALL_API VcPair __vectorcall vc_hva_mixed(int marker, __m128 lead, VcPair pair,
                                              __m128 next, double scalar);
VECTORCALL_API __m128 __vectorcall vc_spilled(__m128 a, __m128 b, __m128 c,
                                            __m128 d, __m128 e, VcPair pair, __m128 last);
VECTORCALL_API VcArray __vectorcall vc_array(__m128 input);
VECTORCALL_API __m128 __vectorcall vc_sum_array(VcArray input);

#ifdef __cplusplus
}
#endif

#undef VECTORCALL_API
