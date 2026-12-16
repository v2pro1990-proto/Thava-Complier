#ifndef THAVA_CPP_REFERENCE
#define THAVA_CPP_BUILD
#endif
#include "cattach_cpp_fixture.hpp"
#include <cstdio>
#include <cstdarg>
#include <inttypes.h>
#include <new>

#ifdef THAVA_CPP_REFERENCE

static void print_vector(__m128 value) {
    float lanes[4];
    _mm_storeu_ps(lanes, value);
    std::printf("%g %g %g %g\n", lanes[0], lanes[1], lanes[2], lanes[3]);
}

int main() {
    using namespace demo;
    std::printf("%" PRId32 "\n", mix(20, 22));
    std::printf("%g\n", mix(4.5, 2.5f));
    const Packet result = update({INT64_C(10000000000), 1.5, 7}, 5);
    std::printf("%" PRId64 " %g %" PRId32 "\n", result.total, result.value, result.state);

    alignas(BoostMeter) unsigned char storage[sizeof(BoostMeter)]{};
    BoostMeter* const object = new (storage) BoostMeter(40);
    Meter* const base = object;
    std::printf("%" PRId32 " %" PRId32 "\n", Meter::alive(), base->add(2));
    std::printf("%" PRId32 "\n", read(base->current()));
    std::printf("%" PRId32 "\n", read_tiny(base->snapshot(8)));
    const Packet report = base->report(5, 0.5);
    std::printf("%" PRId64 " %g %" PRId32 "\n", report.total, report.value, report.state);
    std::printf("%" PRId32 " %g %" PRId32 "\n",
                base->score(7), base->weight(2.0, 0.5), base->Meter::score(7));
    const __m128 vector = _mm_setr_ps(1, 2, 3, 4);
    print_vector(blend(10, vector, 1, 2, 3, 4));
    print_vector(base->lanes(vector, 1, 2, 3, 4));
    const CppPair pair = base->pairs({vector, vector}, 1.5f);
    print_vector(pair.first);
    print_vector(pair.second);
    std::printf("%g %g\n", tally(2, 1.5f, 2.25, 3.75, 4.5, 5),
                base->tally(3, 1.5f, 2.25, 3.75, 4.5, 2));
    std::printf("%" PRId32 " %" PRId32 "\n", ord_c(9), ord_cpp(9));
    object->~BoostMeter();
    std::printf("%" PRId32 "\n", Meter::alive());
    return 0;
}

#else

extern "C" int32_t ord_c(int32_t value) noexcept { return value + 7; }

namespace demo {

static int32_t instances = 0;
int32_t ord_cpp(int32_t value) noexcept { return value * 3; }

static double sum_args(va_list& ap) noexcept {
    double result = 0;
    for (int i = 0; i < 4; ++i) result += va_arg(ap, double);
    return result;
}

double tally(int32_t scale, ...) noexcept {
    va_list ap;
    va_start(ap, scale);
    const double sum = sum_args(ap);
    const double result = sum * scale + va_arg(ap, int);
    va_end(ap);
    return result;
}

__m128 __vectorcall blend(int32_t tag, __m128 value, float a, float b, float c, float d) noexcept {
    return _mm_add_ps(value, _mm_add_ps(_mm_set1_ps(static_cast<float>(tag)), _mm_setr_ps(a, b, c, d)));
}

int32_t mix(int32_t a, int32_t b) noexcept { return a + b; }
double mix(double a, float b) noexcept { return a * b; }

Packet update(Packet value, int32_t step) noexcept {
    value.total += step;
    value.value *= step;
    value.state -= step;
    return value;
}

int32_t read(const int32_t& value) noexcept { return value; }
int32_t read_tiny(Tiny value) noexcept { return value.value; }

Meter::Meter(int32_t start) noexcept : value(start) { ++instances; }
Meter::~Meter() noexcept { --instances; }
int32_t Meter::add(int32_t delta) noexcept { return value += delta; }
const int32_t& Meter::current() const noexcept { return value; }
__m128 __vectorcall Meter::lanes(__m128 input, float a, float b, float c, float d) const noexcept {
    return blend(value, input, a, b, c, d);
}
double Meter::tally(int32_t extra, ...) const noexcept {
    va_list ap;
    va_start(ap, extra);
    const double sum = sum_args(ap);
    const double result = sum + va_arg(ap, int) + value + extra;
    va_end(ap);
    return result;
}
CppPair __vectorcall Meter::pairs(CppPair input, float bias) const noexcept {
    return {_mm_add_ps(input.first, _mm_set1_ps(static_cast<float>(value))),
            _mm_add_ps(input.second, _mm_set1_ps(bias))};
}
Tiny Meter::snapshot(int32_t delta) const noexcept { return {value + delta}; }
Packet Meter::report(int32_t delta, double factor) const noexcept {
    return {value + delta, value * factor, delta};
}
int32_t Meter::alive() noexcept { return instances; }
int32_t Meter::score(int32_t delta) const noexcept { return value + delta; }
double Meter::weight(double factor, double bias) const noexcept { return value * factor + bias; }

BoostMeter::BoostMeter(int32_t start) noexcept : Meter(start) {}
BoostMeter::~BoostMeter() noexcept = default;
int32_t BoostMeter::score(int32_t delta) const noexcept { return Meter::score(delta) + 100; }
double BoostMeter::weight(double factor, double bias) const noexcept {
    return Meter::weight(factor, bias) + 0.25;
}

CppPair __vectorcall BoostMeter::pairs(CppPair input, float bias) const noexcept {
    auto pair = Meter::pairs(input, bias);
    pair.first = _mm_add_ps(pair.first, _mm_set1_ps(100));
    return pair;
}

int32_t unsupported_by_value(Meter value) noexcept { return value.current(); }

} // namespace demo

#endif
