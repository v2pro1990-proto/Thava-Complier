#pragma once
#include <stdint.h>
#include <immintrin.h>

#ifdef THAVA_CB16_BUILD
#define CB16_API __declspec(dllexport)
#else
#define CB16_API __declspec(dllimport)
#endif

typedef int64_t (*LeafFn)(int64_t);
typedef LeafFn (*FactoryFn)(LeafFn, int64_t);
typedef double (*VariadicFn)(int32_t count, ...);
typedef struct CallbackPair { __m128 first; __m128 second; } CallbackPair;
typedef CallbackPair (__vectorcall *PairFn)(int32_t, CallbackPair, float, float, float, float);

CB16_API FactoryFn cb16_get_factory(void);
CB16_API VariadicFn cb16_get_sum(void);
CB16_API int64_t cb16_invoke_factory(FactoryFn factory, LeafFn leaf, int64_t value);
CB16_API PairFn cb16_get_pair(void);
CB16_API CallbackPair __vectorcall cb16_invoke_pair(PairFn fn, CallbackPair pair);
CB16_API int32_t cb16_set_worker(LeafFn fn);
CB16_API int64_t cb16_run_workers(int64_t value);
#undef CB16_API
