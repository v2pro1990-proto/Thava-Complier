#include "cattach_msvc24_fixture.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <type_traits>

using namespace msvc24;

#ifdef THAVA_MSVC24_REFERENCE
int main() {
    const Owner* owner = abi24_owner();
    const auto vector = *static_cast<const VectorMember*>(abi24_vector());
    const auto variadic = *static_cast<const VariadicMember*>(abi24_variadic());
    std::printf("%d %d\n", (owner->*vector)(_mm_setr_ps(2, 3, 5, 7), 11, 4.5, 13),
                (owner->*variadic)(17, 19, 2.5, 23));
    Small initial = small_out(29);
    const int result = small_in(initial);
    std::printf("%d %d %d\n", abi24_small_get(&initial), result, abi24_copies());
    const auto value = *static_cast<const ValueMember*>(abi24_value());
    const VectorPair pair{_mm_setr_ps(2, 3, 5, 7), _mm_setr_ps(11, 13, 17, 19)};
    const Small composed = (owner->*value)(pair, initial, _mm_setr_ps(41, 43, 47, 53), 2.5);
    std::printf("%d %d\n", abi24_small_get(&composed), abi24_copies());

    auto* v = abi24_virtual_owner();
    auto* g = abi24_general_owner();
    const auto vo = *static_cast<const VirtualField*>(abi24_virtual_field(0));
    const auto vb = *static_cast<const VirtualField*>(abi24_virtual_field(1));
    const auto go = *static_cast<const GeneralField*>(abi24_general_field(0));
    const auto gb = *static_cast<const GeneralField*>(abi24_general_field(1));
    if (v->*vb != v->base || g->*gb != g->base) return 2;
    std::printf("%d %d %d %d\n", v->*vo, v->*vb, g->*go, g->*gb);
    v->*vo = 59;
    g->*gb = 61;
    std::printf("%d %d\n", v->own, g->base);

    auto* fields = abi24_fields();
    const auto point = *static_cast<const PointField*>(abi24_point());
    const auto slots = *static_cast<const SlotsField*>(abi24_slots());
    const auto read_only = *static_cast<const ConstSlotsField*>(abi24_const_slots());
    Point copy = fields->*point;
    (fields->*point) = {67, 71};
    std::printf("%d %d %d %d\n", copy.x, copy.y, (fields->*point).x, (fields->*point).y);
    std::printf("%d %d\n", abi24_array_sum(fields->*slots), abi24_array_sum(fields->*read_only));
    std::memcpy(fields->*slots, abi24_array_input(), sizeof(Slots));
    std::printf("%d\n", abi24_array_sum(fields->*slots));
    return 0;
}
#else
namespace {
int copies = 0;
Owner owner{31};
VirtualOwner virtual_owner{};
GeneralOwner general_owner{};
Fields fields{{2, 3}, {5, 7, 11}, {13, 17, 19}};
const int inputs[]{23, 29, 31};

// MSVC cannot express conversion through a virtual base in C++ source.
// Exercise nonzero vbtable displacement with its native PMD representation.
template<class Member, size_t N>
Member virtual_field(const int (&words)[N]) {
    static_assert(sizeof(Member) == sizeof(words));
    Member member;
    std::memcpy(&member, words, sizeof(member));
    return member;
}
}

int __vectorcall Owner::vector(__m128 value, int a, double b, int c) const noexcept {
    float lanes[4];
    _mm_storeu_ps(lanes, value);
    return bias + 2 * static_cast<int>(lanes[1]) + 3 * a + static_cast<int>(2 * b) + 7 * c;
}

Small __vectorcall Owner::value(VectorPair pair, Small item, __m128 tail, double scale) const noexcept {
    return Small(bias + item.value + 2 * static_cast<int>(_mm_cvtss_f32(pair.first)) +
                 3 * static_cast<int>(_mm_cvtss_f32(pair.second)) + 5 * static_cast<int>(_mm_cvtss_f32(tail)) +
                 static_cast<int>(2 * scale));
}

int Owner::variadic(int tag, ...) const noexcept {
    va_list args;
    va_start(args, tag);
    const int a = va_arg(args, int);
    const double b = va_arg(args, double);
    const int c = va_arg(args, int);
    va_end(args);
    return bias + tag + 2 * a + static_cast<int>(2 * b) + 3 * c;
}

static_assert(sizeof(Small) == sizeof(int) && std::is_trivially_destructible_v<Small>);
Small::Small(int n) : value(n) {}
Small::Small(const Small& other) : value(other.value + 2) { ++copies; }
Small msvc24::small_out(int value) { return Small(value); }
int msvc24::small_in(Small value) { return value.value * 2; }

const Owner* abi24_owner() { return &owner; }
const void* abi24_vector() { static const VectorMember member = &Owner::vector; return &member; }
const void* abi24_value() { static const ValueMember member = &Owner::value; return &member; }
const void* abi24_variadic() { static const VariadicMember member = &Owner::variadic; return &member; }
int abi24_small_get(const void* storage) { return static_cast<const Small*>(storage)->value; }
int abi24_copies() { return copies; }
VirtualOwner* abi24_virtual_owner() { virtual_owner.own = 37; virtual_owner.base = 41; return &virtual_owner; }
GeneralOwner* abi24_general_owner() { general_owner.own = 43; general_owner.base = 47; return &general_owner; }
const void* abi24_virtual_field(int mode) {
    static const VirtualField own = &VirtualOwner::own, empty = nullptr;
    static const int base_words[]{0, 4};
    static const auto base = virtual_field<VirtualField>(base_words);
    return mode == 0 ? &own : mode == 1 ? &base : &empty;
}
const void* abi24_general_field(int mode) {
    static const GeneralField own = &GeneralOwner::own, empty = nullptr;
    static const int base_words[]{0, 8, 4};
    static const auto base = virtual_field<GeneralField>(base_words);
    return mode == 0 ? &own : mode == 1 ? &base : &empty;
}
Fields* abi24_fields() { return &fields; }
const void* abi24_point() { static const PointField p = &Fields::point; return &p; }
const void* abi24_slots() { static const SlotsField p = &Fields::slots; return &p; }
const void* abi24_const_slots() { static const ConstSlotsField p = &Fields::read_only; return &p; }
const void* abi24_array_input() { return inputs; }
int abi24_array_sum(const void* storage) {
    const auto* values = static_cast<const int*>(storage);
    return values[0] + values[1] + values[2];
}
#endif
