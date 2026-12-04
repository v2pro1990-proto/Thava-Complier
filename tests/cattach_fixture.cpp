#include "cattach_fixture.hpp"

struct FixtureOpaque {};
static FixtureOpaque opaque;
static int delta = 3;

extern "C" {
FixtureInt fixture_signed(FixtureInt value) { return value - delta; }
unsigned long fixture_unsigned() { return 4000000000UL; }
float fixture_mixed(int a, float b, double c, const char* text, float e, double f) {
    return static_cast<float>(a + b + c + (text[0] == 'x' ? 10 : 0) + e + f);
}
const FixtureOpaque* fixture_pointer() { return &opaque; }
bool fixture_check(const FixtureOpaque* pointer, bool flag) { return pointer == &opaque && flag; }
void fixture_reset() { delta = 8; }
FixtureMode fixture_mode(FixtureMode mode) { return mode == FIXTURE_ON ? FIXTURE_OFF : FIXTURE_ON; }
FixtureWide fixture_wide(FixtureWide mode) { return mode == FIXTURE_WIDE ? mode : FIXTURE_WIDE; }
}
