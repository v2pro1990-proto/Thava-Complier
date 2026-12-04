#pragma once

using FixtureInt = int;
struct FixtureOpaque;

extern "C" {
__declspec(dllexport) FixtureInt fixture_signed(FixtureInt value);
__declspec(dllexport) unsigned long fixture_unsigned();
__declspec(dllexport) float fixture_mixed(int a, float b, double c, const char* text, float e, double f);
__declspec(dllexport) const FixtureOpaque* fixture_pointer();
__declspec(dllexport) bool fixture_check(const FixtureOpaque* pointer, bool flag);
__declspec(dllexport) void fixture_reset();
int fixture_variadic(const char* format, ...);
}

int fixture_cpp_only(int);
