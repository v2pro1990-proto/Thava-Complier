#pragma once

#include "../src/cattach_abi_limits.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct CAttachPEExports {
    std::set<std::string> names;
    std::set<std::string> data;
    std::set<std::string> writableData;
    std::map<std::string, std::pair<std::int32_t, std::uint32_t>> staticTls;
    bool importsGnuTlsResolver = false;
    std::uint32_t timestamp = 0, imageSize = 0, catchBegin = 0, catchEnd = 0;
    std::set<unsigned> functionOrdinals;
    std::map<std::string, std::uint32_t> functions;
    std::map<std::string, std::vector<std::uint32_t>> virtualTables;
};

class CAttachPE {
    std::vector<unsigned char> bytes;
    std::size_t sections = 0;
    std::uint16_t count = 0;
    std::uint32_t headerSize = 0;

    [[noreturn]] static void invalid() {
        throw std::runtime_error("malformed PE DLL or export table");
    }

    void check(std::size_t pos, std::size_t size) const {
        if (pos > bytes.size() || size > bytes.size() - pos) invalid();
    }

    std::uint32_t read(std::size_t pos, unsigned width) const {
        check(pos, width);
        std::uint32_t value = 0;
        for (unsigned i = 0; i < width; ++i)
            value |= std::uint32_t(bytes[pos + i]) << (8 * i);
        return value;
    }

    std::uint64_t read64(std::size_t pos) const {
        return read(pos, 4) | (std::uint64_t(read(pos + 4, 4)) << 32);
    }

    // Resolve an RVA to a file offset and the available contiguous file bytes.
    std::pair<std::size_t, std::size_t> region(std::uint32_t rva) const {
        if (!rva) invalid();
        if (rva < headerSize) return {rva, headerSize - rva};
        for (unsigned i = 0; i < count; ++i) {
            const auto section = sections + i * 40;
            const auto address = read(section + 12, 4);
            const auto size = read(section + 16, 4);
            const auto raw = read(section + 20, 4);
            if (rva < address || rva - address >= size) continue;
            check(raw, size);
            const auto delta = rva - address;
            return {std::size_t(raw) + delta, size - delta};
        }
        invalid();
    }

    std::size_t table(std::uint32_t rva, std::uint32_t entries, unsigned width) const {
        if (!rva) invalid();
        const auto [pos, available] = region(rva);
        if (entries > available / width) invalid();
        return pos;
    }

    std::uint32_t sectionFlags(std::uint32_t rva) const {
        for (unsigned i = 0; i < count; ++i) {
            const auto section = sections + i * 40;
            const auto address = read(section + 12, 4);
            const auto size = std::max(read(section + 8, 4), read(section + 16, 4));
            if (rva < address || rva - address >= size) continue;
            return read(section + 36, 4);
        }
        return 0;
    }

    std::string_view stringAt(std::uint32_t rva, std::size_t prefix = 0) const {
        const auto [pos, available] = region(rva);
        if (prefix >= available) invalid();
        const auto* data = reinterpret_cast<const char*>(bytes.data() + pos + prefix);
        const std::string_view field(data, available - prefix);
        const auto zero = field.find('\0');
        if (zero == std::string_view::npos) invalid();
        return field.substr(0, zero);
    }

    bool importsGnuTlsResolver(std::uint32_t importRva, std::uint32_t importSize) const {
        if (!importRva || importSize < 20) return false;
        const auto imports = table(importRva, importSize, 1);
        for (std::size_t offset = 0; offset <= importSize - 20; offset += 20) {
            const auto entry = imports + offset;
            const auto name = read(entry + 12, 4);
            if (!name) break;
            if (stringAt(name) != "libgcc_s_seh-1.dll") continue;
            auto lookup = read(entry, 4);
            if (!lookup) lookup = read(entry + 16, 4);
            const auto [start, available] = region(lookup);
            for (std::size_t i = 0; i < available / 8; ++i) {
                const auto thunk = read64(start + 8 * i);
                if (!thunk) break;
                if (thunk <= UINT32_MAX && stringAt(static_cast<std::uint32_t>(thunk), 2) == "__emutls_get_address")
                    return true;
            }
        }
        return false;
    }

    bool sameMappedSections(const CAttachPE& other) const {
        struct Section { std::uint32_t address, extent, raw, length, flags; };
        const auto mapped = [](const CAttachPE& pe) {
            std::vector<Section> result;
            for (unsigned i = 0; i < pe.count; ++i) {
                const auto h = pe.sections + i * 40;
                const auto flags = pe.read(h + 36, 4);
                const auto extent = pe.read(h + 8, 4);
                if (!(flags & 0xe0000000) || (flags & 0x02000000) || !extent) continue;
                result.push_back({pe.read(h + 12, 4), extent, pe.read(h + 20, 4),
                                  std::min(extent, pe.read(h + 16, 4)), flags});
            }
            return result;
        };
        const auto left = mapped(*this);
        const auto right = mapped(other);
        if (left.size() != right.size()) return false;
        for (std::size_t i = 0; i < left.size(); ++i) {
            const auto& a = left[i];
            const auto& b = right[i];
            if (a.address != b.address || a.extent != b.extent || a.length != b.length || a.flags != b.flags)
                return false;
            check(a.raw, a.length);
            other.check(b.raw, b.length);
            if (!std::equal(bytes.begin() + a.raw, bytes.begin() + a.raw + a.length,
                            other.bytes.begin() + b.raw)) return false;
        }
        return true;
    }

    void readPrivateCatch(std::size_t pe, CAttachPEExports& exports) const {
        const auto symbols = std::size_t(read(pe + 12, 4));
        const auto entries = std::size_t(read(pe + 16, 4));
        if (!symbols || !entries) return;
        if (symbols > bytes.size() || entries > (bytes.size() - symbols) / 18) invalid();
        const auto strings = symbols + 18 * entries;
        const auto stringSize = read(strings, 4);
        if (stringSize < 4) invalid();
        check(strings, stringSize);
        for (std::size_t i = 0; i < entries;) {
            const auto entry = symbols + i * 18;
            const auto aux = read(entry + 17, 1);
            if (aux >= entries - i) invalid();
            i += 1 + aux;
            const auto section = read(entry + 12, 2);
            if (!section || section > count || read(entry + 14, 2) != 0x20 || read(entry, 4)) continue;
            const auto offset = read(entry + 4, 4);
            if (offset < 4 || offset >= stringSize) invalid();
            const auto* text = reinterpret_cast<const char*>(bytes.data() + strings + offset);
            std::string_view name(text, stringSize - offset);
            const auto nul = name.find('\0');
            if (nul == std::string_view::npos) invalid();
            name = name.substr(0, nul);
            if (name != "__cxa_begin_catch" && name != "__cxa_end_catch") continue;
            const auto header = sections + (section - 1) * 40;
            const auto address = read(header + 12, 4);
            const auto displacement = read(entry + 8, 4);
            if (address >= exports.imageSize || displacement >= exports.imageSize - address ||
                displacement >= std::max(read(header + 8, 4), read(header + 16, 4)) ||
                !(read(header + 36, 4) & 0x20000000)) invalid();
            auto& target = name == "__cxa_begin_catch" ? exports.catchBegin : exports.catchEnd;
            if (target && target != address + displacement) invalid();
            target = address + displacement;
        }
    }

public:
    CAttachPEExports readExports(const std::filesystem::path& dll, bool arm64, bool inspectVirtualTables = false,
                                 bool inspectTls = false, bool inspectPrivateCatch = false,
                                 const std::filesystem::path& privateSymbols = {}) {
        std::ifstream stream(dll, std::ios::binary);
        if (!stream) throw std::runtime_error("cannot open DLL");
        bytes.assign(std::istreambuf_iterator<char>(stream), {});
        if (stream.bad() || read(0, 2) != 0x5a4d) invalid();
        const std::size_t pe = read(0x3c, 4);
        check(pe, 24);
        if (read(pe, 4) != 0x00004550 || !(read(pe + 22, 2) & 0x2000)) invalid();
        if (read(pe + 4, 2) != (arm64 ? 0xaa64u : 0x8664u))
            throw std::runtime_error(arm64 ? "expected a Windows ARM64 DLL" : "expected a Windows x64 DLL");
        count = static_cast<std::uint16_t>(read(pe + 6, 2));
        const auto optSize = read(pe + 20, 2);
        const auto opt = pe + 24;
        check(opt, optSize);
        if (optSize < 112 || read(opt, 2) != 0x20b) invalid();
        sections = opt + optSize;
        check(sections, 40 * count);
        headerSize = read(opt + 60, 4);
        check(0, headerSize);
        if (read(opt + 108, 4) == 0) return {};
        if (optSize < 120) invalid();
        const auto exportRva = read(opt + 112, 4);
        const auto exportSize = read(opt + 116, 4);
        if (!exportRva && !exportSize) return {};
        if (exportSize < 40) invalid();
        const auto directory = table(exportRva, 40, 1);
        const auto addresses = read(directory + 20, 4);
        const auto names = read(directory + 24, 4);
        if (!names && !addresses) return {};
        if (!addresses) invalid();
        const auto addressTable = table(read(directory + 28, 4), addresses, 4);
        const auto nameTable = names ? table(read(directory + 32, 4), names, 4) : 0;
        const auto ordinalTable = names ? table(read(directory + 36, 4), names, 2) : 0;
        CAttachPEExports exports;
        if (inspectPrivateCatch) {
            exports.timestamp = read(pe + 8, 4);
            exports.imageSize = read(opt + 56, 4);
            if (privateSymbols.empty()) {
                readPrivateCatch(pe, exports);
            } else {
                CAttachPE companion;
                const auto named = companion.readExports(privateSymbols, arm64, false, false, true);
                // Stripping can rewrite the PE timestamp and remove debug sections.
                if (!sameMappedSections(companion))
                    throw std::runtime_error("private symbol DLL does not match the stripped DLL image");
                exports.catchBegin = named.catchBegin;
                exports.catchEnd = named.catchEnd;
            }
        }
        constexpr std::uint32_t readable = 0x40000000;
        constexpr std::uint32_t writable = 0x80000000;
        constexpr std::uint32_t executable = 0x20000000;
        const auto imageBase = read64(opt + 24);
        std::uint64_t tlsStart = 0, tlsSize = 0, tlsIndex = 0;
        const auto directoryCount = read(opt + 108, 4);
        if (inspectTls && directoryCount > 1 && optSize >= 128)
            exports.importsGnuTlsResolver = importsGnuTlsResolver(read(opt + 120, 4), read(opt + 124, 4));
        if (inspectTls && directoryCount > 9 && optSize >= 192 && read(opt + 188, 4) >= 40) {
            const auto tls = table(read(opt + 184, 4), 40, 1);
            const auto rawStart = read64(tls);
            const auto rawEnd = read64(tls + 8);
            const auto index = read64(tls + 16);
            if (rawStart < imageBase || rawStart - imageBase > UINT32_MAX || rawEnd < rawStart ||
                rawEnd - rawStart > UINT32_MAX || index < imageBase || index - imageBase > UINT32_MAX)
                invalid();
            tlsStart = rawStart - imageBase;
            tlsSize = rawEnd - rawStart + read(tls + 32, 4);
            tlsIndex = index - imageBase;
            if (tlsSize > UINT32_MAX || !(sectionFlags(static_cast<std::uint32_t>(tlsIndex)) & writable))
                invalid();
        }
        const auto ordinalBase = read(directory + 16, 4);
        if (ordinalBase <= 0xffff) {
            const auto slots = std::min(addresses, 0x10000u - ordinalBase);
            for (std::size_t i = 0; i < slots; ++i) {
                const auto address = read(addressTable + 4 * i, 4);
                const auto ordinal = ordinalBase + static_cast<unsigned>(i);
                const bool forwarded = address >= exportRva && address - exportRva < exportSize;
                if (ordinal && address && (forwarded || (sectionFlags(address) & executable)))
                    exports.functionOrdinals.insert(ordinal);
            }
        }
        for (std::size_t i = 0; i < names; ++i) {
            const auto ordinal = read(ordinalTable + 2 * i, 2);
            if (ordinal >= addresses) invalid();
            const auto address = read(addressTable + 4 * ordinal, 4);
            if (!address) continue;
            const auto [pos, size] = region(read(nameTable + 4 * i, 4));
            std::size_t length = 0;
            while (length < size && bytes[pos + length]) ++length;
            if (!length || length == size) invalid();
            const std::string name(reinterpret_cast<const char*>(bytes.data() + pos), length);
            exports.names.insert(name);
            const bool forwarded = address >= exportRva && address - exportRva < exportSize;
            if (forwarded) continue;
            const auto flags = sectionFlags(address);
            if ((flags & (readable | executable)) == readable) {
                exports.data.insert(name);
                if (flags & writable) exports.writableData.insert(name);
                if (address >= tlsStart && address - tlsStart < tlsSize && address - tlsStart <= INT32_MAX) {
                    const auto delta = static_cast<std::int64_t>(tlsIndex) - address;
                    if (delta < INT32_MIN || delta > INT32_MAX) invalid();
                    exports.staticTls.emplace(name, std::pair{static_cast<std::int32_t>(delta),
                                                             static_cast<std::uint32_t>(address - tlsStart)});
                }
                const bool gnuVtable = name.rfind("_ZTV", 0) == 0;
                if (inspectVirtualTables && (gnuVtable || name.rfind("??_7", 0) == 0)) {
                    const auto [start, available] = region(address);
                    // The Itanium export names the whole table. The primary
                    // address point follows the offset-to-top and RTTI words.
                    const std::size_t prefix = gnuVtable ? 16 : 0;
                    if (available < prefix || (gnuVtable && read64(start) != 0)) continue;
                    const auto slots = std::min((available - prefix) / 8,
                                                static_cast<std::size_t>(cAttachMaxVirtualSlot + 1));
                    auto& entries = exports.virtualTables[name];
                    for (std::size_t slot = 0; slot < slots; ++slot) {
                        const auto offset = start + prefix + slot * 8;
                        const auto va = std::uint64_t(read(offset, 4)) | (std::uint64_t(read(offset + 4, 4)) << 32);
                        if (va < imageBase || va - imageBase > UINT32_MAX) break;
                        const auto rva = static_cast<std::uint32_t>(va - imageBase);
                        if (!(sectionFlags(rva) & executable)) break;
                        entries.push_back(rva);
                    }
                }
            } else if ((inspectVirtualTables || inspectPrivateCatch) && (flags & executable)) {
                exports.functions.emplace(name, address);
            }
        }
        return exports;
    }
};
