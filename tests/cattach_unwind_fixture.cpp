#include "cattach_unwind_fixture.hpp"
#include <cstdio>
#include <initializer_list>

#ifdef THAVA_UNWIND_REFERENCE
int callback(int mode) {
    // A pointer-typed call can throw with MSVC /EHsc.
    int (*volatile origin)(int, int, int, int, int, int) = unwind_raise;
    return origin(mode, 10, 20, 30, 40, 50) + 1;
}

int main() {
    for (int mode : {1, 2, 0, 1, 0}) {
        const int result = unwind_catch(callback, mode);
        std::printf("%d %d\n", result, unwind_trace());
    }
}
#else
#include <windows.h>

namespace {
int trace;
struct Cleanup {
    int digit;
    ~Cleanup() { trace = trace * 10 + digit; }
};
struct Payload {
    int value;
};
}

extern "C" int unwind_raise(int mode, int a, int b, int c, int d, int e) {
    const Cleanup inner{1};
    const int sum = a + b + c + d + e;
    if (mode == 1) throw Payload{sum};
    if (mode == 2) throw sum + 1;
    return sum;
}

extern "C" int unwind_catch(ThavaCallback callback, int mode) noexcept {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    trace = 0;
    // Keep a local live across the call and across the exception dispatcher.
    volatile int cookie = 1000;
    try {
        const Cleanup outer{2};
        return callback(mode);
    } catch (const Payload& payload) {
        return cookie + payload.value;
    } catch (int value) {
        return 2 * cookie + value;
    } catch (...) {
        return -1;
    }
}

extern "C" int unwind_trace() noexcept { return trace; }
#endif
