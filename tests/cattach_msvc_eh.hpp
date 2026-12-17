#pragma once

#ifdef THAVA_EH_REFERENCE
#define EH_API __declspec(dllimport)
#else
#define EH_API __declspec(dllexport)
#endif

using UnwindBridgeCallback = int (*)(int);

extern "C" {
EH_API int bridge_origin(int mode);
EH_API int bridge_relay(UnwindBridgeCallback callback, int mode);
EH_API int bridge_inner_catch(UnwindBridgeCallback callback, int mode) noexcept;
EH_API void bridge_mark(int digit) noexcept;
EH_API int bridge_trace() noexcept;
EH_API int bridge_uncaught() noexcept;
EH_API void bridge_reset() noexcept;
}
