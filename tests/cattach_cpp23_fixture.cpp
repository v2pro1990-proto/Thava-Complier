#ifndef THAVA_CPP23_REFERENCE
#define THAVA_CPP19_BUILD
#endif
#include "cattach_cpp23_fixture.hpp"
#include <cstdio>

#ifdef THAVA_CPP23_REFERENCE
int main() {
    using namespace lab;
    using namespace combo;
    {
        Owner owner(50);
        Tracked source(7);
        Tracked member = (owner.*member_pointer())(source, 5);
        std::printf("%d %d\n", member.get(), counts());
#ifdef _MSC_VER
        Tracked free = free_value(_mm_setr_ps(1, 2, 3, 4), source, 2.5, 11);
        std::printf("%d %d\n", free.get(), counts());
        const ComboPair pair{_mm_setr_ps(3, 4, 5, 6), _mm_setr_ps(7, 8, 9, 10)};
        Tracked method = owner.blend(source, pair, 2.5, 9);
        std::printf("%d %d\n", method.get(), counts());
#endif
    }
    std::printf("%d\n", lab::counts());
}
#else
namespace combo {

Left::~Left() noexcept = default;
Right::~Right() noexcept = default;
lab::Tracked Right::calculate(lab::Tracked item, int delta) const noexcept {
    return lab::Tracked(item.get() + delta + marker);
}
Owner::Owner(int initial) noexcept : bias(initial) {}
Owner::~Owner() noexcept = default;
lab::Tracked Owner::calculate(lab::Tracked item, int delta) const noexcept {
    return lab::Tracked(item.get() + delta + Right::marker + bias);
}
const Member& member_pointer() noexcept {
    static const Member pmf = static_cast<Member>(&Right::calculate);
    return pmf;
}
const Member& null_pointer() noexcept {
    static const Member pmf = nullptr;
    return pmf;
}
#ifdef _MSC_VER
lab::Tracked __vectorcall free_value(__m128 vector, lab::Tracked item, double extra, int tail) noexcept {
    return lab::Tracked(item.get() + static_cast<int>(_mm_cvtss_f32(vector) * 10) +
                        static_cast<int>(extra * 10) + tail);
}
lab::Tracked __vectorcall Owner::blend(lab::Tracked item, ComboPair pair, double extra, int tail) const noexcept {
    return lab::Tracked(bias + item.get() + static_cast<int>(_mm_cvtss_f32(pair.first) * 10) +
                        static_cast<int>(_mm_cvtss_f32(pair.second) * 100) +
                        static_cast<int>(extra * 10) + tail);
}
#endif
}
#endif
