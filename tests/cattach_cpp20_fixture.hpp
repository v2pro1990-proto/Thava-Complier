#pragma once

#ifdef THAVA_CPP20_BUILD
#define CPP20_API __declspec(dllexport)
#else
#define CPP20_API __declspec(dllimport)
#endif

namespace lab4 {
struct Small { int n; };
struct Big { long long a, b; };

CPP20_API int mix(int first, int second) noexcept;
CPP20_API double mix(double first, double second) noexcept;
CPP20_API int alive() noexcept;
CPP20_API int destroyed() noexcept;

struct CPP20_API Left {
    virtual int left(int input) const noexcept;
    virtual ~Left() noexcept;
    int n = 10;
};
struct CPP20_API Right {
    virtual int right(int input) const noexcept;
    virtual Big report(int input) const noexcept;
    virtual ~Right() noexcept;
    int n = 20;
};
struct CPP20_API Both : Left, Right {
    explicit Both(int delta) noexcept;
    ~Both() noexcept override;
    int left(int input) const noexcept override;
    int right(int input) const noexcept override;
    Big report(int input) const noexcept override;
    Small small(int input) const noexcept;
    Big big(int input) const noexcept;
};
CPP20_API int right_offset(const Both&) noexcept;

struct CPP20_API VirtualOwner : virtual Left {
    explicit VirtualOwner(int input) noexcept;
    ~VirtualOwner() noexcept override;
    int left(int input) const noexcept override;
};
} // namespace lab4

extern "C" {
CPP20_API int cpp20_try(int mode) noexcept;
CPP20_API int cpp20_cleaned() noexcept;
CPP20_API int cpp20_result() noexcept;
}
#undef CPP20_API
