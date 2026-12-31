#ifndef THAVA_NAMEDPTR_REFERENCE
#define THAVA_NAMEDPTR_BUILD
#endif
#include "cattach_namedptr_fixture.h"
#include <stdio.h>
#include <string.h>

#ifdef THAVA_NAMEDPTR_REFERENCE
static double thava_scale(float value, int32_t factor) {
    return value * factor + 1.5;
}

int main(void) {
    FnHolder holder = named_holder();
    ScaleFn pointer = named_get();
    printf("%g\n", pointer(2.5f, 4));
    printf("%g\n", named_invoke(pointer, 2.5f, 2));
    printf("%g\n", named_invoke(thava_scale, 2.5f, 2));
    printf("%g\n", holder.action(2.5f, 3));
    RawFn address = named_address(1);
    memcpy(&pointer, &address, sizeof(pointer));
    holder.action = pointer;
    printf("%g\n", holder.action(3.5f, 4));
    return 0;
}
#else
static double scale(float value, int32_t factor) {
    return value * factor + 0.25;
}

static double shift(float value, int32_t factor) {
    return value + factor + 0.5;
}

ScaleFn named_get(void) {
    return scale;
}

FnHolder named_holder(void) {
    FnHolder result = {42, shift};
    return result;
}

double named_invoke(ScaleFn fn, float value, int32_t factor) {
    return fn(value, factor);
}

RawFn named_address(int32_t available) {
    ScaleFn function = available ? shift : NULL;
    RawFn address;
    memcpy(&address, &function, sizeof(address));
    return address;
}
#endif
