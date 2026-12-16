#pragma once
#include <string_view>

// Bounds shared by the C header converter and the sidecar reader.
inline constexpr int cAttachMaxCallArgs = 32;
inline constexpr int cAttachMaxRecordSize = 512;
inline constexpr int cAttachMaxArrayElements = 64;
inline constexpr int cAttachMaxVirtualSlot = 511;

// A canonical "#N" import key uses the 16-bit PE ordinal instead of a name.
inline unsigned cAttachImportOrdinal(std::string_view name) {
    if (name.size() < 2 || name.size() > 6 || name.front() != '#' || name[1] == '0') return 0;
    unsigned value = 0;
    for (const char digit : name.substr(1)) {
        if (digit < '0' || digit > '9') return 0;
        value = value * 10 + static_cast<unsigned>(digit - '0');
    }
    return value <= 0xffff ? value : 0;
}

inline bool cAttachMicrosoftSymbol(std::string_view name) {
    return name.size() > 2 && name.front() == '?' &&
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_?@$") ==
            std::string_view::npos;
}

inline constexpr int cAttachVectorBytes(std::string_view name) {
    if (name == "__m128" || name == "__m128d" || name == "__m128i") return 16;
    if (name == "__m256" || name == "__m256d" || name == "__m256i") return 32;
    return 0;
}

// Returns the position of the @@ suffix in a decorated __vectorcall export.
inline std::size_t cAttachVectorcallSuffix(std::string_view name) {
    const auto marker = name.find("@@");
    if (marker == std::string_view::npos || marker == 0 || marker + 2 == name.size() ||
        name.find_first_not_of("0123456789", marker + 2) != std::string_view::npos)
        return std::string_view::npos;
    return marker;
}
