#ifndef THAVA_CPP20_REFERENCE
#define THAVA_CPP20_BUILD
#endif
#include "cattach_cpp20_fixture.hpp"
#include <cstdio>

#ifdef THAVA_CPP20_REFERENCE
int main() {
    using namespace lab4;
    std::printf("%d %.2f\n", mix(17, 25), mix(3.5, 2.0));
    {
        Both both(5);
        const Left* left = &both;
        const Right* right = &both;
        std::printf("%d %d %d %d\n", alive(), right_offset(both), left->left(1), right->right(2));
        const Big dynamic = right->report(3);
        const Small small = both.small(4);
        const Big big = both.big(5);
        std::printf("%lld %lld %d %lld %lld\n", dynamic.a, dynamic.b, small.n, big.a, big.b);
        std::printf("%d\n", right->Right::right(2));
    }
    {
        VirtualOwner value(70);
        std::printf("%d %d\n", alive(), value.left(5));
    }
    std::printf("%d %d\n", alive(), destroyed());
    for (int i = 0; i < 4; ++i) {
        const int mode = i == 3 ? 0 : i;
        const int status = cpp20_try(mode);
        std::printf("%d %d %d\n", status, cpp20_cleaned(), cpp20_result());
    }
}
#else
#include "../tools/cattach_exception_guard.hpp"
#include <stdexcept>

namespace {
int live, dropped, cleaned, result;
struct Local {
    ~Local() { ++cleaned; }
};
void risky(int mode) {
    const Local local;
    if (mode == 1) throw std::runtime_error("test exception");
    if (mode == 2) throw 42;
    result += 10;
}
} // namespace

namespace lab4 {
int mix(int first, int second) noexcept { return first + second; }
double mix(double first, double second) noexcept { return first * second; }
int alive() noexcept { return live; }
int destroyed() noexcept { return dropped; }
int Left::left(int input) const noexcept { return n + input; }
Left::~Left() noexcept = default;
int Right::right(int input) const noexcept { return n + input; }
Big Right::report(int input) const noexcept { return {n, input}; }
Right::~Right() noexcept = default;
Both::Both(int delta) noexcept { Left::n += delta; Right::n += delta; ++live; }
Both::~Both() noexcept { --live; ++dropped; }
int Both::left(int input) const noexcept { return Left::left(input) + 100; }
int Both::right(int input) const noexcept { return Right::right(input) + 200; }
Big Both::report(int input) const noexcept { return {Right::n + 200, input}; }
Small Both::small(int input) const noexcept { return {Left::n + input}; }
Big Both::big(int input) const noexcept { return {Left::n, Right::n + input}; }
int right_offset(const Both& value) noexcept {
    return static_cast<int>(reinterpret_cast<const char*>(static_cast<const Right*>(&value)) -
                            reinterpret_cast<const char*>(&value));
}
VirtualOwner::VirtualOwner(int input) noexcept { n = input; ++live; }
VirtualOwner::~VirtualOwner() noexcept { --live; ++dropped; }
int VirtualOwner::left(int input) const noexcept { return n + input + 300; }
} // namespace lab4

extern "C" int cpp20_try(int mode) noexcept { return thava::cppGuard([mode] { risky(mode); }); }
extern "C" int cpp20_cleaned() noexcept { return cleaned; }
extern "C" int cpp20_result() noexcept { return result; }
#endif
