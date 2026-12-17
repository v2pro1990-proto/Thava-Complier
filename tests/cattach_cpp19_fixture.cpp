#ifndef THAVA_CPP19_REFERENCE
#define THAVA_CPP19_BUILD
#endif
#include "cattach_cpp19_fixture.hpp"
#include <cstdio>
#include <new>
#include <utility>

#ifdef THAVA_CPP19_REFERENCE

int main() {
    using namespace lab;
    {
        Both both;
        Left* left = &both;
        Right* right = &both;
        std::printf("%d %d %d\n", right_offset(both), left->left(2), right->right(3));
        std::printf("%d %d %d\n", right->Right::right(3), (left->*left_pointer())(4), (both.*right_pointer())(5));

        Tracked source(7);
        const int copyResult = consume(source);
        std::printf("%d %d\n", copyResult, counts());
        const int moveResult = consume(std::move(source));
        std::printf("%d %d %d\n", moveResult, source.get(), counts());
        Tracked result = make(11);
        std::printf("%d %d\n", (result.*tracked_pointer())(), counts());
        Tracked changed = both.transform(result, 3);
        std::printf("%d %d\n", changed.get(), counts());
    }
    std::printf("%d\n", counts());

    {
        VirtualOwner object(70);
        Root* base = &object;
        std::printf("%d %d %d\n", base->query(5), base->Root::query(5), (object.*virtual_pointer())(5));
    }
    std::printf("%d\n", root_destructed());

    auto text = make_text("Thava C++ handles a nontrivial STL string");
    std::printf("%u\n", consume_text(text));
    return 0;
}

#else

namespace lab {
static int constructed, copied, moved, dropped, alive, roots;

Tracked::Tracked(int initial) noexcept : value(initial) { ++constructed; ++alive; }
Tracked::Tracked(const Tracked& other) noexcept : value(other.value) { ++copied; ++alive; }
Tracked::Tracked(Tracked&& other) noexcept : value(std::exchange(other.value, -1)) { ++moved; ++alive; }
Tracked::~Tracked() noexcept { ++dropped; --alive; }
int Tracked::get() const noexcept { return value; }
const TrackedPM& tracked_pointer() noexcept {
    static const TrackedPM member = &Tracked::get;
    return member;
}
Tracked make(int value) noexcept { return Tracked(value); }
int consume(Tracked item) noexcept { return item.get() * 2; }
int counts() noexcept { return 10000 * constructed + 1000 * copied + 100 * moved + 10 * dropped + alive; }

int Left::left(int arg) const noexcept { return value + arg; }
Left::~Left() noexcept = default;
int Right::right(int arg) const noexcept { return value + arg; }
Right::~Right() noexcept = default;
Both::Both() noexcept = default;
Both::~Both() noexcept = default;
int Both::left(int arg) const noexcept { return Left::left(arg) + 100; }
int Both::right(int arg) const noexcept { return Right::right(arg) + 200; }
Tracked Both::transform(Tracked item, int delta) const noexcept { return Tracked(item.get() + delta); }

const LeftPM& left_pointer() noexcept {
    static const LeftPM fn = &Left::left;
    return fn;
}
const BothPM& right_pointer() noexcept {
    static const BothPM fn = static_cast<BothPM>(&Right::right);
    return fn;
}
const BothPM& null_pointer() noexcept {
    static const BothPM fn = nullptr;
    return fn;
}
int right_offset(const Both& value) noexcept {
    return static_cast<int>(reinterpret_cast<const char*>(static_cast<const Right*>(&value)) -
                            reinterpret_cast<const char*>(&value));
}

Root::Root(int start) noexcept : value(start) {}
Root::~Root() noexcept { ++roots; }
int Root::query(int arg) const noexcept { return value + arg; }
VirtualOwner::VirtualOwner(int start) noexcept : Root(start) {}
VirtualOwner::~VirtualOwner() noexcept = default;
int VirtualOwner::query(int arg) const noexcept { return Root::query(arg) + 100; }
const VirtualPM& virtual_pointer() noexcept {
    static const VirtualPM fn = &VirtualOwner::query;
    return fn;
}
int root_destructed() noexcept { return roots; }

std::string make_text(const char* value) { return std::string(value); }
unsigned int consume_text(std::string value) noexcept { return static_cast<unsigned int>(value.size()); }

} // namespace lab

extern "C" void cpp19_copy_text(void* into, const void* source) {
    new (into) std::string(*static_cast<const std::string*>(source));
}
extern "C" void cpp19_drop_text(void* value) noexcept {
    static_cast<std::string*>(value)->~basic_string();
}

#endif
