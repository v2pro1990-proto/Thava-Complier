#pragma once

#include <string>
#include "runtime_data.hpp"

// Common Controls manifest shared by Windows targets.
inline constexpr char windowsControlsDependency[] =
    "type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' "
    "processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'";

inline const std::string& windowsControlsManifest() {
    static const std::string manifest =
        "<?xml version='1.0' encoding='UTF-8' standalone='yes'?>"
        "<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'>"
        "<dependency><dependentAssembly><assemblyIdentity " +
        std::string(windowsControlsDependency) +
        "/></dependentAssembly></dependency></assembly>";
    return manifest;
}

// Windows dialog imports for native code generation.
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
