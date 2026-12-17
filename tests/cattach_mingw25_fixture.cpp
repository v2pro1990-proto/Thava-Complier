#include "cattach_mingw25_fixture.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>

using namespace gnu25;

#ifdef THAVA_MINGW25_REFERENCE
namespace {
long long double_value(long long value) { return value * 2; }
LeafFn pick(LeafFn fn, long long value) { return value > 0 ? fn : double_value; }
Tiny tiny(Tiny v) { return {v.n + 5}; }
Pair pair(Pair v, int n) { return {v.a + n, v.b * n}; }
}

int main() {
    auto leaf = g25_leaf();
    std::printf("%lld %lld %lld %lld %.2f\n", leaf(5), g25_factory()(leaf, 3)(7),
                g25_invoke(pick, leaf, 11), g25_worker(double_value, 9),
                g25_variadic()(4, 1.5, 2.25, 3.75, 4.75));
    const Tiny a = g25_tiny(tiny, {8});
    const Pair b = g25_pair(pair, {13, 17}, 3);
    std::printf("%d %lld %lld\n", a.n, b.a, b.b);

    Small value = make_small(29);
    const int copied = consume_small(value);
    const int moved = consume_small(std::move(value));
    std::printf("%d %d %d %d\n", copied, moved, g25_small_value(&value), g25_copies());

    Derived* object = g25_owner();
    const auto method = *static_cast<const MemberFn*>(g25_member());
    if (static_cast<const void*>(object) == static_cast<const void*>(static_cast<Owner*>(object))) return 2;
    std::printf("%d\n", (object->*method)(7, 11, 2.5, 13, 3.5));
    const auto point = *static_cast<const PairField*>(g25_point(0));
    const auto slots = *static_cast<const SlotsField*>(g25_slots());
    const auto fixed = *static_cast<const FixedField*>(g25_fixed());
    Pair saved = object->*point;
    (object->*point) = {37, 41};
    std::printf("%lld %lld %lld %lld\n", saved.a, saved.b, (object->*point).a, (object->*point).b);
    std::printf("%d %d\n", g25_array_sum(object->*slots), g25_array_sum(object->*fixed));
    std::memcpy(object->*slots, g25_array_input(), sizeof(Slots));
    std::printf("%d\n", g25_array_sum(object->*slots));
    return 0;
}
#else
#include <windows.h>

namespace {
int copies = 0;
Derived object{{101}, {31}, {{2, 3}, {5, 7, 11}, {13, 17, 19}}};
const int inputs[]{23, 29, 31};
long long add(long long value) { return value + 100; }
LeafFn choose(LeafFn leaf, long long value) { return value > 0 ? leaf : add; }

double sum(int count, ...) {
    va_list args;
    va_start(args, count);
    double result = 0;
    for (int i = 0; i < count; ++i) result += va_arg(args, double);
    va_end(args);
    return result;
}

struct Worker { LeafFn fn; long long value, result; DWORD caller; };
DWORD WINAPI run_worker(void* context) {
    auto& state = *static_cast<Worker*>(context);
    if (GetCurrentThreadId() == state.caller) return 1;
    state.result = state.fn(state.value);
    return 0;
}
}

static_assert(sizeof(Small) == 4 && std::is_trivially_destructible_v<Small>);
Small::Small(int n) : value(n) {}
Small::Small(const Small& other) : value(other.value + 2) { ++copies; }
Small::Small(Small&& other) : value(other.value + 3) { other.value = -1; }
Small gnu25::make_small(int value) { return Small(value); }
int gnu25::consume_small(Small value) { return value.value * 2; }

int Owner::mix(int seed, ...) const {
    va_list args;
    va_start(args, seed);
    const int a = va_arg(args, int);
    const double b = va_arg(args, double);
    const int c = va_arg(args, int);
    const double d = va_arg(args, double);
    va_end(args);
    return bias + seed + 2 * a + static_cast<int>(2 * b) + 3 * c + static_cast<int>(4 * d);
}

LeafFn g25_leaf() { return add; }
FactoryFn g25_factory() { return choose; }
VariadicFn g25_variadic() { return sum; }
long long g25_invoke(FactoryFn factory, LeafFn leaf, long long value) { return factory(leaf, value)(value); }
long long g25_worker(LeafFn fn, long long value) {
    Worker state{fn, value, 0, GetCurrentThreadId()};
    const HANDLE thread = CreateThread(nullptr, 0, run_worker, &state, 0, nullptr);
    if (!thread) return -1;
    const DWORD wait = WaitForSingleObject(thread, INFINITE);
    DWORD code = 1;
    const BOOL completed = GetExitCodeThread(thread, &code);
    CloseHandle(thread);
    return wait == WAIT_OBJECT_0 && completed && code == 0 ? state.result : -1;
}
Tiny g25_tiny(TinyFn fn, Tiny value) { return fn(value); }
Pair g25_pair(PairFn fn, Pair value, int increment) { return fn(value, increment); }
int g25_small_value(const Small* value) { return value->value; }
int g25_copies() { return copies; }
Derived* g25_owner() { return &object; }
const void* g25_member() { static constexpr MemberFn p = &Owner::mix; return &p; }
const void* g25_point(int mode) {
    static constexpr PairField point = &Fields::point, empty = nullptr;
    return mode == 0 ? &point : &empty;
}
const void* g25_slots() { static constexpr SlotsField p = &Fields::slots; return &p; }
const void* g25_fixed() { static constexpr FixedField p = &Fields::fixed; return &p; }
const int* g25_array_input() { return inputs; }
int g25_array_sum(const int* values) { return values[0] + values[1] + values[2]; }
#endif
