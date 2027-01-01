#pragma once

inline constexpr const char bytesCppRuntime[] = R"THAVA(
using ThavaBytes = std::vector<uint8_t>;

inline int _thava_bytes_size(const ThavaBytes& value) {
    return static_cast<int>(value.size());
}

inline uint8_t _thava_bytes_index(const ThavaBytes& value, long long index) {
    if (index < 0 || static_cast<uint64_t>(index) >= value.size())
        throw ThavaException("RuntimeError", "Invalid byte index or slice bounds");
    return value[static_cast<size_t>(index)];
}

inline ThavaBytes _thava_bytes_join(const ThavaBytes& left, const ThavaBytes& right) {
    if (left.size() + right.size() > INT32_MAX)
        throw ThavaException("RuntimeError", "Unable to allocate bytes buffer");
    ThavaBytes result;
    result.reserve(left.size() + right.size());
    result.insert(result.end(), left.begin(), left.end());
    result.insert(result.end(), right.begin(), right.end());
    return result;
}

inline ThavaBytes _thava_bytes_slice(const ThavaBytes& value, long long first, long long last) {
    if (first < 0 || last < first || static_cast<uint64_t>(last) > value.size())
        throw ThavaException("RuntimeError", "Invalid byte index or slice bounds");
    return {value.begin() + first, value.begin() + last};
}

inline void _thava_validate_bytes_utf8(const uint8_t* input, size_t length) {
    const auto fail = [] { throw ThavaException("RuntimeError", "Bytes cannot be represented as a UTF-8 string"); };
    for (size_t i = 0; i < length;) {
        const unsigned lead = input[i++];
        if (!lead) fail();
        if (lead < 0x80) continue;
        unsigned remaining = 0, min = 0x80, max = 0xbf;
        if (lead >= 0xc2 && lead <= 0xdf) remaining = 1;
        else if (lead >= 0xe0 && lead <= 0xef) {
            remaining = 2;
            if (lead == 0xe0) min = 0xa0;
            if (lead == 0xed) max = 0x9f;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            remaining = 3;
            if (lead == 0xf0) min = 0x90;
            if (lead == 0xf4) max = 0x8f;
        } else fail();
        if (remaining > length - i || input[i] < min || input[i] > max) fail();
        ++i;
        while (--remaining) {
            if (input[i] < 0x80 || input[i] > 0xbf) fail();
            ++i;
        }
    }
}

inline ThavaBytes _thava_bytes_from_utf8(const std::string& text) {
    if (text.size() > INT32_MAX)
        throw ThavaException("RuntimeError", "Unable to allocate bytes buffer");
    _thava_validate_bytes_utf8(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    return {text.begin(), text.end()};
}

inline std::string _thava_bytes_to_utf8(const ThavaBytes& value) {
    _thava_validate_bytes_utf8(value.data(), value.size());
    return {value.begin(), value.end()};
}

inline ThavaBytes _thava_bytes_read(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw ThavaException("RuntimeError", "Binary file operation failed");
    ThavaBytes value;
    char buffer[1024];
    while (file) {
        file.read(buffer, sizeof(buffer));
        const auto count = file.gcount();
        if (static_cast<uint64_t>(count) > INT32_MAX - value.size())
            throw ThavaException("RuntimeError", "Unable to allocate bytes buffer");
        value.insert(value.end(), buffer, buffer + count);
    }
    if (file.bad() || !file.eof())
        throw ThavaException("RuntimeError", "Binary file operation failed");
    return value;
}

inline ThavaBytes _thava_bytes_read_at(const std::string& path, long long offset, long long length) {
    if (offset < 0 || offset > INT32_MAX || length < 0 || length > INT32_MAX)
        throw ThavaException("RuntimeError", "Invalid byte index or slice bounds");
    std::ifstream file(path, std::ios::binary);
    if (!file.seekg(offset)) throw ThavaException("RuntimeError", "Binary file operation failed");
    ThavaBytes value(static_cast<size_t>(length));
    if (length) file.read(reinterpret_cast<char*>(value.data()), length);
    if (file.bad() || (!file && !file.eof()))
        throw ThavaException("RuntimeError", "Binary file operation failed");
    value.resize(static_cast<size_t>(file.gcount()));
    return value;
}

inline long long _thava_bytes_store(const std::string& path, const ThavaBytes& value, std::ios::openmode mode) {
    std::ofstream file(path, std::ios::binary | mode);
    if (!file) throw ThavaException("RuntimeError", "Binary file operation failed");
    if (!value.empty())
        file.write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
    file.close();
    if (!file) throw ThavaException("RuntimeError", "Binary file operation failed");
    return static_cast<long long>(value.size());
}

inline long long _thava_bytes_write(const std::string& path, const ThavaBytes& value) {
    return _thava_bytes_store(path, value, std::ios::trunc);
}

inline long long _thava_bytes_append(const std::string& path, const ThavaBytes& value) {
    return _thava_bytes_store(path, value, std::ios::app);
}

inline bool _thava_bytes_replace(const std::string& source, const std::string& destination) {
#ifdef _WIN32
    return MoveFileExA(source.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return std::rename(source.c_str(), destination.c_str()) == 0;
#endif
}
)THAVA";
