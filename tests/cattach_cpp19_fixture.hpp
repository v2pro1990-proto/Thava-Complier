#pragma once
#include <string>

#ifdef THAVA_CPP19_BUILD
#define CPP19_API __declspec(dllexport)
#else
#define CPP19_API __declspec(dllimport)
#endif

namespace lab {

class CPP19_API Tracked {
public:
    explicit Tracked(int initial) noexcept;
    Tracked(const Tracked& other) noexcept;
    Tracked(Tracked&& other) noexcept;
    ~Tracked() noexcept;
    int get() const noexcept;
private:
    int value;
};

CPP19_API Tracked make(int value) noexcept;
CPP19_API int consume(Tracked item) noexcept;
CPP19_API int counts() noexcept;
using TrackedPM = int (Tracked::*)() const noexcept;
CPP19_API const TrackedPM& tracked_pointer() noexcept;

struct CPP19_API Left {
    virtual int left(int arg) const noexcept;
    virtual ~Left() noexcept;
    int value = 10;
};

struct CPP19_API Right {
    virtual int right(int arg) const noexcept;
    virtual ~Right() noexcept;
    int value = 20;
};

struct CPP19_API Both : Left, Right {
    Both() noexcept;
    int left(int arg) const noexcept override;
    int right(int arg) const noexcept override;
    Tracked transform(Tracked item, int delta) const noexcept;
    ~Both() noexcept override;
};

using LeftPM = int (Left::*)(int) const noexcept;
using BothPM = int (Both::*)(int) const noexcept;
CPP19_API const LeftPM& left_pointer() noexcept;
CPP19_API const BothPM& right_pointer() noexcept;
CPP19_API const BothPM& null_pointer() noexcept;
CPP19_API int right_offset(const Both& value) noexcept;

struct CPP19_API Root {
    explicit Root(int start) noexcept;
    virtual int query(int arg) const noexcept;
    virtual ~Root() noexcept;
    int value;
};

struct CPP19_API VirtualOwner : virtual Root {
    explicit VirtualOwner(int start) noexcept;
    int query(int arg) const noexcept override;
    ~VirtualOwner() noexcept override;
};

using VirtualPM = int (VirtualOwner::*)(int) const noexcept;
CPP19_API const VirtualPM& virtual_pointer() noexcept;
CPP19_API int root_destructed() noexcept;
CPP19_API std::string make_text(const char* value);
CPP19_API unsigned int consume_text(std::string value) noexcept;

} // namespace lab

extern "C" {
CPP19_API void cpp19_copy_text(void* into, const void* source);
CPP19_API void cpp19_drop_text(void* value) noexcept;
}

#undef CPP19_API
