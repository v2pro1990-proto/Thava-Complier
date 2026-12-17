#include "cattach_msvc_eh.hpp"
#include <cstdio>
#include <stdexcept>

#ifdef THAVA_EH_REFERENCE
namespace {
struct Cleanup {
    int digit;
    ~Cleanup() { bridge_mark(digit); }
};

int leaf(int mode) {
    const Cleanup deferred{5};
    int (*volatile origin)(int) = bridge_origin;
    return origin(mode);
}

int middle(int mode) {
    const Cleanup first{6}, last{7};
    int (*volatile relay)(UnwindBridgeCallback, int) = bridge_relay;
    return relay(leaf, mode);
}
}

int main() {
    for (int mode = 0; mode != 5; ++mode) {
        bridge_reset();
        bool caught = false;
        try {
            const int result = middle(mode);
            std::printf("result %d %d\n", result, bridge_trace());
        } catch (...) {
            caught = true;
        }
        if (caught) bridge_mark(9);
        std::printf("done %d\n", bridge_trace());
    }
    bridge_reset();
    const int innerResult = bridge_inner_catch(leaf, 1);
    std::printf("inner %d %d\n", innerResult, bridge_trace());

    bridge_reset();
    {
        const Cleanup first{8}, last{7};
        int (*volatile origin)(int) = bridge_origin;
        try {
            try {
                origin(1);
            } catch (...) {}
            bridge_mark(5);
            origin(2);
        } catch (...) {}
        bridge_mark(6);
        std::printf("nested %d\n", bridge_trace());
    }
    std::printf("deferred %d\n", bridge_trace());
}
#else
namespace {
int trace;
struct Cleanup {
    int digit;
    ~Cleanup() { bridge_mark(digit); }
};
struct StandardError : std::runtime_error {
    StandardError() : std::runtime_error("MSVC test error") {}
    ~StandardError() override { bridge_mark(4); }
};
struct ForeignPayload {
    ~ForeignPayload() { bridge_mark(4); }
};
}

int bridge_origin(int mode) {
    const Cleanup local{1};
    if (mode == 1 || mode == 4) throw StandardError{};
    if (mode == 2) throw ForeignPayload{};
    if (mode == 3) throw 123;
    return 70;
}

int bridge_relay(UnwindBridgeCallback callback, int mode) {
    if (mode == 4) {
        try {
            const Cleanup local{2};
            return callback(mode);
        } catch (const std::runtime_error&) {
            bridge_mark(3);
            throw;
        }
    }
    const Cleanup local{2};
    return callback(mode);
}

int bridge_inner_catch(UnwindBridgeCallback callback, int mode) noexcept {
    try {
        const Cleanup local{2};
        return callback(mode);
    } catch (const std::runtime_error&) {
        bridge_mark(8);
        return 80;
    }
}

void bridge_mark(int digit) noexcept { trace = trace * 10 + digit; }
int bridge_trace() noexcept { return trace; }
int bridge_uncaught() noexcept { return std::uncaught_exceptions(); }
void bridge_reset() noexcept { trace = 0; }
#endif
