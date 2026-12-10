#pragma once

#include <string>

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
