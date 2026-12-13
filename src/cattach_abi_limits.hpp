#pragma once
#include <string_view>

// Bounds shared by the C header converter and the sidecar reader.
inline constexpr int cAttachMaxCallArgs = 32;
inline constexpr int cAttachMaxRecordSize = 512;
inline constexpr int cAttachMaxArrayElements = 64;

inline bool cAttachVector128Name(std::string_view name) {
    return name == "__m128" || name == "__m128d" || name == "__m128i";
}

// Returns the position of the @@ suffix in a decorated __vectorcall export.
inline std::size_t cAttachVectorcallSuffix(std::string_view name) {
    const auto marker = name.find("@@");
    if (marker == std::string_view::npos || marker == 0 || marker + 2 == name.size() ||
        name.find_first_not_of("0123456789", marker + 2) != std::string_view::npos)
        return std::string_view::npos;
    return marker;
}
