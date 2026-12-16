#ifndef THAVA_CPP_REFERENCE
#define THAVA_CPP_BUILD
#endif
#include "cattach_cpp_fixture.hpp"
#include <cstdio>
#include <inttypes.h>
#include <new>

#ifdef THAVA_CPP_REFERENCE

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
    object->~BoostMeter();
    std::printf("%" PRId32 "\n", Meter::alive());
    return 0;
}

#else

namespace demo {

static int32_t instances = 0;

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

int32_t unsupported_by_value(Meter value) noexcept { return value.current(); }

} // namespace demo

#endif
