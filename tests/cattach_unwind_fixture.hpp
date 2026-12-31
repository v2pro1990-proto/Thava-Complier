#pragma once

#ifdef THAVA_UNWIND_REFERENCE
#define UNWIND_API __declspec(dllimport)
#else
#define UNWIND_API __declspec(dllexport)
#endif

using ThavaCallback = int (*)(int);

extern "C" {
UNWIND_API int unwind_raise(int mode, int a, int b, int c, int d, int e);
UNWIND_API int unwind_catch(ThavaCallback callback, int mode) noexcept;
UNWIND_API int unwind_trace() noexcept;
}

#undef UNWIND_API
