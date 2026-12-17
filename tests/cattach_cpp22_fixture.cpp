#include "cattach_cpp22_fixture.hpp"
#include <cstdio>

using namespace field_test;

#ifdef THAVA_CPP22_REFERENCE
template <class Member>
Member member(const void* storage) {
    return *static_cast<const Member*>(storage);
}

int main() {
    auto* plain = static_cast<Plain*>(cpp22_plain());
    auto* both = static_cast<Both*>(cpp22_both());
    const auto number = member<PlainField>(cpp22_number());
    const auto right = member<BothField>(cpp22_right());
    const auto left = member<BothField>(cpp22_left());
    const auto weight = member<WeightField>(cpp22_weight());
    std::printf("%d %d %d\n", plain->*number, both->*left, both->*right);
    plain->*number = -32;
    both->*right = 523;
    std::printf("%d %d %d\n", cpp22_observe_plain(), both->*left, cpp22_observe_right());
    std::printf("%.2f %d\n", plain->*weight, plain->*member<ConstField>(cpp22_limit()));
    plain->*weight = 6.75;
    std::printf("%.2f\n", cpp22_observe_weight());
    return member<PlainField>(cpp22_null_plain()) == nullptr &&
           member<BothField>(cpp22_null_both()) == nullptr ? 0 : 1;
}
#else
namespace {
Plain plain;
Both both;
const PlainField number = &Plain::number;
const WeightField weight = &Plain::weight;
const ConstField limit = &Plain::limit;
const BothField right = static_cast<BothField>(&Right::number);
const BothField left = static_cast<BothField>(&Left::number);
const PlainField null_plain = nullptr;
const BothField null_both = nullptr;
}

extern "C" void* cpp22_plain() noexcept { return &plain; }
extern "C" void* cpp22_both() noexcept { return &both; }
extern "C" const void* cpp22_number() noexcept { return &number; }
extern "C" const void* cpp22_weight() noexcept { return &weight; }
extern "C" const void* cpp22_limit() noexcept { return &limit; }
extern "C" const void* cpp22_right() noexcept { return &right; }
extern "C" const void* cpp22_left() noexcept { return &left; }
extern "C" const void* cpp22_null_plain() noexcept { return &null_plain; }
extern "C" const void* cpp22_null_both() noexcept { return &null_both; }
extern "C" int cpp22_observe_plain() noexcept { return plain.number; }
extern "C" int cpp22_observe_right() noexcept { return both.Right::number; }
extern "C" double cpp22_observe_weight() noexcept { return plain.weight; }
#endif
