#pragma once
#include <string_view>
#include <charconv>
#include <cstdint>
#include <optional>

// Bounds shared by the C header converter and the sidecar reader.
inline constexpr int cAttachMaxCallArgs = 64;
inline constexpr int cAttachMaxRecordSize = 512;
inline constexpr int cAttachMaxArrayElements = 64;
inline constexpr int cAttachMaxExtendedRecordSize = 1024;
inline constexpr int cAttachMaxExtendedRecordAlignment = 64;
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

struct CAttachThisAdjustment {
    std::int32_t offset = 0;
    std::int32_t vbptr = -1;
    std::int32_t vbtable = 0;
    std::int32_t vtable = 0;
};

enum class CAttachMemberPointer { None, Single, Multiple, Virtual, General, Itanium };

inline bool cAttachParseInt(std::string_view value, std::int32_t& out) {
    if (value.empty()) return false;
    const auto* end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, out);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

inline std::optional<CAttachThisAdjustment> cAttachParseThis(std::string_view value) {
    CAttachThisAdjustment result;
    const auto first = value.find(':');
    if (first == std::string_view::npos) {
        if (cAttachParseInt(value, result.offset)) return result;
        return std::nullopt;
    }
    const auto last = value.find(':', first + 1);
    if (value.substr(0, first) == "vtable") {
        if (last == std::string_view::npos ||
            !cAttachParseInt(value.substr(first + 1, last - first - 1), result.vtable) ||
            result.vtable >= -16 || result.vtable % 8 != 0 ||
            !cAttachParseInt(value.substr(last + 1), result.offset)) return std::nullopt;
        return result;
    }
    if (last == std::string_view::npos ||
        !cAttachParseInt(value.substr(0, first), result.vbptr) || result.vbptr < 0 ||
        !cAttachParseInt(value.substr(first + 1, last - first - 1), result.vbtable) ||
        result.vbtable <= 0 || result.vbtable % 4 != 0 ||
        !cAttachParseInt(value.substr(last + 1), result.offset)) return std::nullopt;
    return result;
}

inline CAttachMemberPointer cAttachParseMember(std::string_view name, std::int32_t& vbptr) {
    vbptr = 0;
    if (name == "single") return CAttachMemberPointer::Single;
    if (name == "multiple") return CAttachMemberPointer::Multiple;
    if (name == "itanium") return CAttachMemberPointer::Itanium;
    if (name == "general") return CAttachMemberPointer::General;
    if (name.substr(0, 8) == "virtual:" && cAttachParseInt(name.substr(8), vbptr) && vbptr >= 0)
        return CAttachMemberPointer::Virtual;
    return CAttachMemberPointer::None;
}

inline bool cAttachMicrosoftSymbol(std::string_view name) {
    return name.size() > 2 && name.front() == '?' &&
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_?@$") ==
            std::string_view::npos;
}

inline bool cAttachItaniumSymbol(std::string_view name) {
    return name.size() > 2 && name.substr(0, 2) == "_Z" &&
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") ==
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
