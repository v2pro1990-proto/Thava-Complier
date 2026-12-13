#pragma once
#include <stdint.h>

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

#ifdef __cplusplus
}
#endif

#undef VECTORCALL_API
