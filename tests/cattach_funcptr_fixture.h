#pragma once
#include <stdint.h>

#ifdef THAVA_FUNCPTR_BUILD
#define FUNCPTR_API __declspec(dllexport)
#else
#define FUNCPTR_API __declspec(dllimport)
#endif

typedef struct FnResult {
    int64_t large;
    double real;
    int32_t tail;
} FnResult;

typedef double (*MixedFn)(int32_t a, float b, double c, int32_t d, float e, int32_t f);
typedef FnResult (*RecordFn)(FnResult source, int32_t delta);
typedef uint64_t (*TextFn)(const char *text, const void *context);
typedef void (*GenericFn)(void);

FUNCPTR_API MixedFn get_mixed(int32_t available);
FUNCPTR_API RecordFn get_record(void);
FUNCPTR_API TextFn get_text(void);
FUNCPTR_API GenericFn get_address(void);
FUNCPTR_API int32_t get_fetch_count(void);

#undef FUNCPTR_API
