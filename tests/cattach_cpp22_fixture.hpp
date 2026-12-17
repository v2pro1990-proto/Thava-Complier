#pragma once

#ifdef THAVA_CPP22_REFERENCE
#define CPP22_API __declspec(dllimport)
#else
#define CPP22_API __declspec(dllexport)
#endif

namespace field_test {
struct Plain { int number = -17; double weight = 1.25; const int limit = 99; };
struct Left { virtual ~Left() = default; int number = 101; };
struct Right { virtual ~Right() = default; int number = 202; };
struct Both : Left, Right {};

using PlainField = int Plain::*;
using WeightField = double Plain::*;
using ConstField = const int Plain::*;
using BothField = int Both::*;
using Method = void (Left::*)();
}

extern "C" {
CPP22_API void* cpp22_plain() noexcept;
CPP22_API void* cpp22_both() noexcept;
CPP22_API const void* cpp22_number() noexcept;
CPP22_API const void* cpp22_weight() noexcept;
CPP22_API const void* cpp22_limit() noexcept;
CPP22_API const void* cpp22_right() noexcept;
CPP22_API const void* cpp22_left() noexcept;
CPP22_API const void* cpp22_null_plain() noexcept;
CPP22_API const void* cpp22_null_both() noexcept;
CPP22_API int cpp22_observe_plain() noexcept;
CPP22_API int cpp22_observe_right() noexcept;
CPP22_API double cpp22_observe_weight() noexcept;
}

#undef CPP22_API
