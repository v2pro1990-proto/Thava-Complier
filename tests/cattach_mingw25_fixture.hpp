#pragma once

#ifdef THAVA_MINGW25_REFERENCE
#define ABI25 __declspec(dllimport)
#else
#define ABI25 __declspec(dllexport)
#endif

namespace gnu25 {
struct Tiny { int n; };
struct Pair { long long a, b; };
using LeafFn = long long (*)(long long);
using FactoryFn = LeafFn (*)(LeafFn, long long);
using TinyFn = Tiny (*)(Tiny);
using PairFn = Pair (*)(Pair, int);
using VariadicFn = double (*)(int, ...);

struct Small {
    int value;
    ABI25 explicit Small(int value);
    ABI25 Small(const Small& other);
    ABI25 Small(Small&& other);
};
ABI25 Small make_small(int value);
ABI25 int consume_small(Small value);

struct Prefix { long long padding; };
struct Owner {
    int bias;
    ABI25 int mix(int seed, ...) const;
};
using Slots = int[3];
using ConstSlots = const int[3];
struct Fields { Pair point; Slots slots; ConstSlots fixed; };
struct Derived : Prefix, Owner, Fields {};
using MemberFn = int (Derived::*)(int, ...) const;
using PairField = Pair Derived::*;
using SlotsField = Slots Derived::*;
using FixedField = ConstSlots Derived::*;
}

extern "C" {
ABI25 gnu25::LeafFn g25_leaf();
ABI25 gnu25::FactoryFn g25_factory();
ABI25 gnu25::VariadicFn g25_variadic();
ABI25 long long g25_invoke(gnu25::FactoryFn factory, gnu25::LeafFn fn, long long value);
ABI25 long long g25_worker(gnu25::LeafFn fn, long long value);
ABI25 gnu25::Tiny g25_tiny(gnu25::TinyFn fn, gnu25::Tiny value);
ABI25 gnu25::Pair g25_pair(gnu25::PairFn fn, gnu25::Pair value, int increment);
ABI25 int g25_small_value(const gnu25::Small* value);
ABI25 int g25_copies();
ABI25 gnu25::Derived* g25_owner();
ABI25 const void* g25_member();
ABI25 const void* g25_point(int mode);
ABI25 const void* g25_slots();
ABI25 const void* g25_fixed();
ABI25 const int* g25_array_input();
ABI25 int g25_array_sum(const int* values);
}
#undef ABI25
