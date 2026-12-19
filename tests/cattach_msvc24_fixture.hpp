#pragma once

#include <immintrin.h>

#ifdef THAVA_MSVC24_REFERENCE
#define ABI24 __declspec(dllimport)
#else
#define ABI24 __declspec(dllexport)
#endif

namespace msvc24 {

struct Small {
    int value;
    ABI24 explicit Small(int n);
    ABI24 Small(const Small& other);
};
struct VectorPair { __m128 first, second; };
struct Owner {
    ABI24 int __vectorcall vector(__m128 value, int a, double b, int c) const noexcept;
    ABI24 Small __vectorcall value(VectorPair pair, Small item, __m128 tail, double scale) const noexcept;
    ABI24 int variadic(int tag, ...) const noexcept;
    int bias;
};
using VectorMember = int (__vectorcall Owner::*)(__m128, int, double, int) const noexcept;
using ValueMember = Small (__vectorcall Owner::*)(VectorPair, Small, __m128, double) const noexcept;
using VariadicMember = int (Owner::*)(int, ...) const noexcept;

ABI24 Small small_out(int value);
ABI24 int small_in(Small value);

struct Root { int base; };
struct Prefix { long long padding; };
struct ShortPrefix { int gap; };
struct VirtualOwner : ShortPrefix, virtual Root { int own; };
using VirtualField = int VirtualOwner::*;
static_assert(sizeof(VirtualField) == 8);

struct GeneralOwner;
using GeneralField = int GeneralOwner::*;
static_assert(sizeof(GeneralField) == 12);
struct GeneralOwner : Prefix, virtual Root { int own; };

struct Point { int x, y; };
using Slots = int[3];
using ConstSlots = const int[3];
struct Fields {
    Point point;
    Slots slots;
    ConstSlots read_only;
};
using PointField = Point Fields::*;
using SlotsField = Slots Fields::*;
using ConstSlotsField = ConstSlots Fields::*;

}

extern "C" {
ABI24 const msvc24::Owner* abi24_owner();
ABI24 const void* abi24_vector();
ABI24 const void* abi24_value();
ABI24 const void* abi24_variadic();
ABI24 int abi24_small_get(const void* storage);
ABI24 int abi24_copies();
ABI24 msvc24::VirtualOwner* abi24_virtual_owner();
ABI24 msvc24::GeneralOwner* abi24_general_owner();
ABI24 const void* abi24_virtual_field(int mode);
ABI24 const void* abi24_general_field(int mode);
ABI24 msvc24::Fields* abi24_fields();
ABI24 const void* abi24_point();
ABI24 const void* abi24_slots();
ABI24 const void* abi24_const_slots();
ABI24 const void* abi24_array_input();
ABI24 int abi24_array_sum(const void* storage);
}
