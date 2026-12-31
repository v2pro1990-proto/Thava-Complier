#pragma once
#include <stdint.h>

#ifdef THAVA_NAMEDPTR_BUILD
#define NAMEDPTR_API __declspec(dllexport)
#else
#define NAMEDPTR_API __declspec(dllimport)
#endif

typedef double (*ScaleFn)(float value, int32_t factor);
typedef int32_t (*OtherFn)(int32_t value);
typedef void (*RawFn)(void);

typedef struct FnHolder {
    uint32_t tag;
    ScaleFn action;
} FnHolder;

NAMEDPTR_API ScaleFn named_get(void);
NAMEDPTR_API FnHolder named_holder(void);
NAMEDPTR_API double named_invoke(ScaleFn fn, float value, int32_t factor);
NAMEDPTR_API RawFn named_address(int32_t available);

#undef NAMEDPTR_API
