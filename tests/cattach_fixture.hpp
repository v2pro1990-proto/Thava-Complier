#pragma once

using FixtureInt = int;
struct FixtureOpaque;
enum FixtureMode : signed char { FIXTURE_OFF = -9, FIXTURE_ON = 7 };
enum FixtureWide : unsigned long { FIXTURE_WIDE = 4000000000UL };

#define FIXTURE_FLAG_BASE 0x20U
#define FIXTURE_FLAGS (FIXTURE_FLAG_BASE | (1U << 2))
#define FIXTURE_NEGATIVE (-5LL)
#define FIXTURE_LARGE (1ULL << 40)
#define FIXTURE_TOO_LARGE (1ULL << 63)
#define FIXTURE_TEXT "not an integer"
#define FIXTURE_FUNCTION(x) ((x) + 1)

extern "C" {
__declspec(dllexport) FixtureInt fixture_signed(FixtureInt value);
__declspec(dllexport) unsigned long fixture_unsigned();
__declspec(dllexport) float fixture_mixed(int a, float b, double c, const char* text, float e, double f);
__declspec(dllexport) const FixtureOpaque* fixture_pointer();
__declspec(dllexport) bool fixture_check(const FixtureOpaque* pointer, bool flag);
__declspec(dllexport) void fixture_reset();
__declspec(dllexport) FixtureMode fixture_mode(FixtureMode mode);
__declspec(dllexport) FixtureWide fixture_wide(FixtureWide mode);
__declspec(dllexport) unsigned long long fixture_u64(unsigned long long value);
__declspec(dllexport) decltype(sizeof(0)) fixture_size(int a, int b, int c, int d,
                                                  int e, int f, int g, int h, decltype(sizeof(0)) size);
int fixture_variadic(const char* format, ...);
}

int fixture_cpp_only(int);
