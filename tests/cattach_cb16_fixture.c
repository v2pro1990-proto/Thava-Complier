#ifndef THAVA_CB16_REFERENCE
#define THAVA_CB16_BUILD
#endif
#include "cattach_cb16_fixture.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <windows.h>

static int64_t shift(int64_t value) { return value + 100; }

static LeafFn choose(LeafFn leaf, int64_t value) { return value > 0 ? leaf : shift; }

static CallbackPair __vectorcall transform(int32_t delta, CallbackPair data, float a, float b, float c, float d) {
    data.first = _mm_add_ps(data.first, _mm_set_ps(d, c, b, a));
    data.second = _mm_add_ps(data.second, _mm_set1_ps((float)delta));
    return data;
}

#ifdef THAVA_CB16_REFERENCE

static int64_t worker_reference(int64_t value) { return value < 0 ? 11 : value + 100; }

int main(void) {
    const FactoryFn factory = cb16_get_factory();
    printf("%" PRId64 "\n", factory(shift, 1)(4));
    printf("%" PRId64 "\n", cb16_invoke_factory(choose, shift, 5));
    printf("%g\n", cb16_get_sum()(4, 1.5, 2.25, 3.75, 4.5));

    const CallbackPair pair = {_mm_set_ps(4, 3, 2, 1), _mm_set_ps(8, 7, 6, 5)};
    const CallbackPair direct = cb16_get_pair()(10, pair, 1, 2, 3, 4);
    const CallbackPair reverse = cb16_invoke_pair(transform, pair);
    float lanes[4], other[4];
    _mm_storeu_ps(lanes, direct.first);
    _mm_storeu_ps(other, direct.second);
    printf("%g %g %g\n", lanes[0], lanes[3], other[0]);
    _mm_storeu_ps(lanes, reverse.first);
    _mm_storeu_ps(other, reverse.second);
    printf("%g %g %g\n", lanes[0], lanes[3], other[0]);

    const int32_t present = cb16_set_worker(worker_reference);
    printf("%" PRId32 "\n", present);
    printf("%" PRId64 "\n", cb16_run_workers(20));
    printf("%" PRId32 "\n", cb16_set_worker(NULL));
    return 0;
}

#else

FactoryFn cb16_get_factory(void) { return choose; }

static double sum(int32_t count, ...) {
    double result = 0.0;
    va_list values;
    va_start(values, count);
    for (int32_t i = 0; i < count; ++i) result += va_arg(values, double);
    va_end(values);
    return result;
}

VariadicFn cb16_get_sum(void) { return sum; }

int64_t cb16_invoke_factory(FactoryFn factory, LeafFn leaf, int64_t value) {
    return factory(leaf, value)(value);
}

PairFn cb16_get_pair(void) { return transform; }

CallbackPair __vectorcall cb16_invoke_pair(PairFn fn, CallbackPair pair) {
    return fn(10, pair, 1, 2, 3, 4);
}

static LeafFn worker_callback;

int32_t cb16_set_worker(LeafFn fn) {
    worker_callback = fn;
    return fn != NULL;
}

typedef struct Worker {
    LeafFn callback;
    int64_t value;
    int64_t result;
    DWORD caller;
} Worker;

static DWORD WINAPI run_worker(LPVOID context) {
    Worker *const data = context;
    if (GetCurrentThreadId() == data->caller) return 1;
    data->result = data->callback(data->value);
    return 0;
}

int64_t cb16_run_workers(int64_t value) {
    if (!worker_callback) return -1;
    const DWORD caller = GetCurrentThreadId();
    Worker first = {worker_callback, value, 0, caller};
    Worker second = {worker_callback, -1, 0, caller};
    HANDLE workers[2] = {CreateThread(NULL, 0, run_worker, &first, 0, NULL),
                         CreateThread(NULL, 0, run_worker, &second, 0, NULL)};
    int healthy = 1;
    for (int i = 0; i < 2; ++i) {
        if (!workers[i]) {
            healthy = 0;
            continue;
        }
        DWORD code = 1;
        if (WaitForSingleObject(workers[i], INFINITE) != WAIT_OBJECT_0 ||
            !GetExitCodeThread(workers[i], &code) || code != 0)
            healthy = 0;
        CloseHandle(workers[i]);
    }
    return healthy ? first.result + second.result : -1;
}

#endif
