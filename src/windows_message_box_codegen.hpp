#pragma once

#include "windows_message_box_data.hpp"

namespace windows_message_box {
struct Import { const char* library; const char* name; };

inline constexpr Import mainImports[] = {
    {"user32.dll", "MessageBoxA"}, {"user32.dll", "MessageBoxW"},
    {"kernel32.dll", "MultiByteToWideChar"}, {"msvcrt.dll", "malloc"}, {"msvcrt.dll", "free"},
    {"user32.dll", "SetWindowsHookExW"}, {"user32.dll", "UnhookWindowsHookEx"},
    {"kernel32.dll", "GetCurrentThreadId"},
};

inline constexpr Import iconImports[] = {
    {"user32.dll", "GetClassNameW"}, {"user32.dll", "LoadIconW"},
    {"user32.dll", "GetWindowLongW"}, {"user32.dll", "SetWindowLongW"},
    {"user32.dll", "SendMessageW"}, {"user32.dll", "SetWindowPos"},
    {"user32.dll", "CallNextHookEx"},
};
}
