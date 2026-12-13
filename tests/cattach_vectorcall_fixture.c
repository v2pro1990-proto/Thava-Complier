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

#endif
