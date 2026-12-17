#pragma once
#include "cattach_cpp19_fixture.hpp"

#ifdef _MSC_VER
#include <immintrin.h>
#endif

#ifdef THAVA_CPP23_REFERENCE
#define CPP23_API __declspec(dllimport)
#else
#define CPP23_API __declspec(dllexport)
#endif

namespace combo {
struct CPP23_API Left {
    virtual ~Left() noexcept;
    int marker = 10;
};
struct CPP23_API Right {
    virtual lab::Tracked calculate(lab::Tracked item, int delta) const noexcept;
    virtual ~Right() noexcept;
    int marker = 20;
};

#ifdef _MSC_VER
struct ComboPair { __m128 first, second; };
CPP23_API lab::Tracked __vectorcall free_value(__m128 vector, lab::Tracked item, double extra, int tail) noexcept;
#endif

struct CPP23_API Owner : Left, Right {
    explicit Owner(int initial) noexcept;
    lab::Tracked calculate(lab::Tracked item, int delta) const noexcept override;
    ~Owner() noexcept override;
#ifdef _MSC_VER
    lab::Tracked __vectorcall blend(lab::Tracked item, ComboPair pair, double extra, int tail) const noexcept;
#endif
    int bias;
};
using Member = lab::Tracked (Owner::*)(lab::Tracked, int) const noexcept;
CPP23_API const Member& member_pointer() noexcept;
CPP23_API const Member& null_pointer() noexcept;
}
#undef CPP23_API
