#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct CAttachPEExports {
    std::set<std::string> names;
    std::set<std::string> data;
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

    bool isDataRva(std::uint32_t rva) const {
        for (unsigned i = 0; i < count; ++i) {
            const auto section = sections + i * 40;
            const auto address = read(section + 12, 4);
            const auto size = std::max(read(section + 8, 4), read(section + 16, 4));
            if (rva < address || rva - address >= size) continue;
            constexpr std::uint32_t readable = 0x40000000;
            constexpr std::uint32_t executable = 0x20000000;
            return (read(section + 36, 4) & (readable | executable)) == readable;
        }
        return false;
    }

public:
    CAttachPEExports readExports(const std::filesystem::path& dll, bool arm64) {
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
        if (!names) return {};
        const auto addressTable = table(read(directory + 28, 4), addresses, 4);
        const auto nameTable = table(read(directory + 32, 4), names, 4);
        const auto ordinalTable = table(read(directory + 36, 4), names, 2);
        CAttachPEExports exports;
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
            if (!forwarded && isDataRva(address)) exports.data.insert(name);
        }
        return exports;
    }
};
