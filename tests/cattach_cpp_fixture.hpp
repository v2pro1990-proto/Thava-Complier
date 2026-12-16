#pragma once
#include <stdint.h>
#include <immintrin.h>

extern "C" int32_t ord_c(int32_t value) noexcept;

#ifdef THAVA_CPP_BUILD
#define CPP_ABI __declspec(dllexport)
#else
#define CPP_ABI __declspec(dllimport)
#endif

namespace demo {

struct Packet {
    int64_t total;
    double value;
    int32_t state;
};

struct CppPair { __m128 first; __m128 second; };

CPP_ABI int32_t mix(int32_t a, int32_t b) noexcept;
CPP_ABI double mix(double a, float b) noexcept;
struct Tiny { int32_t value; };
CPP_ABI Packet update(Packet value, int32_t step) noexcept;
CPP_ABI int32_t read_tiny(Tiny value) noexcept;
CPP_ABI int32_t read(const int32_t& value) noexcept;
CPP_ABI __m128 __vectorcall blend(int32_t tag, __m128 value, float a, float b, float c, float d) noexcept;
CPP_ABI double tally(int32_t scale, ...) noexcept;
int32_t ord_cpp(int32_t value) noexcept;

class CPP_ABI Meter {
public:
    explicit Meter(int32_t start) noexcept;
    virtual int32_t score(int32_t delta) const noexcept;
    virtual double weight(double factor, double bias) const noexcept;
    virtual CppPair __vectorcall pairs(CppPair value, float bias) const noexcept;
    virtual ~Meter() noexcept;
    int32_t add(int32_t delta) noexcept;
    const int32_t& current() const noexcept;
    __m128 __vectorcall lanes(__m128 input, float a, float b, float c, float d) const noexcept;
    double tally(int32_t extra, ...) const noexcept;
    Tiny snapshot(int32_t delta) const noexcept;
    Packet report(int32_t delta, double factor) const noexcept;
    static int32_t alive() noexcept;

protected:
    int32_t value;
};

class CPP_ABI BoostMeter : public Meter {
public:
    explicit BoostMeter(int32_t start) noexcept;
    ~BoostMeter() noexcept override;
    int32_t score(int32_t delta) const noexcept override;
    double weight(double factor, double bias) const noexcept override;
    CppPair __vectorcall pairs(CppPair value, float bias) const noexcept override;
};

CPP_ABI int32_t unsupported_by_value(Meter value) noexcept;

} // namespace demo

#undef CPP_ABI
