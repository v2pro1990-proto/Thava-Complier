#pragma once

// Versioned C ABI sidecar. Thava module metadata has a separate format.
struct CAttachType {
    ThavaType type = ThavaType::UNKNOWN;
    int bits = 0;
    bool signedInteger = false;
    bool rgba = false;
    bool vector2 = false;
};

struct CAttachFunction {
    std::string dll;
    std::string symbol;
    CAttachType result;
    std::vector<CAttachType> params;
};

struct CAttachFile {
    std::filesystem::path path;
    SourceSpan span;
};

inline std::vector<CAttachFile> g_cMetadataFiles;
inline std::map<std::string, CAttachFunction> g_cMetadataFunctions;
inline std::map<std::string, std::string> g_cMetadataConstants;
inline std::map<std::string, std::string> g_cMetadataColors;

inline std::string cAttachImportKey(const std::filesystem::path& file, const std::string& name) {
    return file.generic_string() + '\n' + name;
}

inline bool cAttachImportsVector2() {
    return std::any_of(g_cMetadataFunctions.begin(), g_cMetadataFunctions.end(),
                       [](const auto& entry) { return entry.second.result.vector2; });
}

inline bool cAttachIdentifier(const std::string& value) {
    return !value.empty() && value.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos &&
        (value[0] < '0' || value[0] > '9');
}

inline CAttachType parseCAttachType(const std::string& name, bool result, SourceSpan span, bool colors) {
    if (name == "rgba8" && !result && colors) return {ThavaType::INT, 32, false, true};
    if (name == "vector2f" && result && colors) return {ThavaType::CUSTOM, 0, false, false, true};
    if (name == "void" && result) return {ThavaType::VOID};
    if (name == "str" && !result) return {ThavaType::STRING};
    if (name == "ptr") return {ThavaType::INT, 64};
    if (name == "bool") return {ThavaType::BOOL, 8};
    if (name == "f32") return {ThavaType::FLOAT};
    if (name == "f64") return {ThavaType::DOUBLE};
    for (int width : {8, 16, 32, 64}) {
        if (name == "i" + std::to_string(width)) return {ThavaType::INT, width, true};
        if (width < 64 && name == "u" + std::to_string(width)) return {ThavaType::INT, width};
    }
    diag::fail("Unsupported C ABI type in metadata: " + name, span);
}

inline void loadCAttachMetadata(const CAttachFile& input, const std::string& target) {
    std::ifstream file(input.path);
    auto error = [&](const std::string& reason) {
        diag::fail("C metadata '" + input.path.string() + "': " + reason, input.span);
    };
    if (!file) error("cannot open file.");
    std::string line;
    if (!std::getline(file, line)) error("empty file.");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const bool colors = line == "thava-c-abi 3";
    const bool constants = colors || line == "thava-c-abi 2";
    if (!constants && line != "thava-c-abi 1") error("expected thava-c-abi version 1, 2 or 3.");
    if (colors && target != "win-x64") error("version 3 currently requires win-x64.");
    auto readField = [&](const std::string& key) {
        if (!std::getline(file, line)) error("missing " + key + " record.");
        std::istringstream record(line);
        std::string label, value, extra;
        if (!(record >> label >> value) || label != key || (record >> extra))
            error("invalid " + key + " record.");
        return value;
    };
    const auto metadataTarget = readField("target");
    if (metadataTarget != target) error("target is " + metadataTarget + ", expected " + target + ".");
    const auto dll = readField("library");
    if (dll.size() <= 4 || dll.substr(dll.size() - 4) != ".dll" ||
        dll.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos)
        error("expected a DLL basename ending in .dll.");

    size_t count = 0;
    while (std::getline(file, line)) {
        std::istringstream record(line);
        std::string keyword, name, symbol, result;
        if (!(record >> keyword)) continue;
        if ((keyword == "const" && constants) || (keyword == "color" && colors)) {
            std::string value, extra;
            if (!(record >> name >> value) || !cAttachIdentifier(name) || (record >> extra))
                error("invalid integer constant record.");
            int64_t number = 0;
            const char* end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, number);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
                error("constant " + name + " must fit in a signed 64-bit integer.");
            if (keyword == "color" && (number < 0 || number > 0xffffffffLL))
                error("color " + name + " must fit in an unsigned 32-bit RGBA value.");
            const auto key = cAttachImportKey(input.path, name);
            if (g_cMetadataFunctions.count(key) || g_cMetadataConstants.count(key) || g_cMetadataColors.count(key))
                error("duplicate C import " + name + ".");
            (keyword == "color" ? g_cMetadataColors : g_cMetadataConstants).emplace(key, std::to_string(number));
            ++count;
            continue;
        }
        if (keyword != "fn" || !(record >> name >> symbol >> result) ||
            !cAttachIdentifier(name) || !cAttachIdentifier(symbol))
            error("invalid function record.");
        CAttachFunction signature{dll, symbol, parseCAttachType(result, true, input.span, colors), {}};
        std::string param;
        while (record >> param) {
            if (signature.params.size() == 32) error("at most 32 parameters are supported.");
            signature.params.push_back(parseCAttachType(param, false, input.span, colors));
        }
        const auto key = cAttachImportKey(input.path, name);
        if (g_cMetadataConstants.count(key) || g_cMetadataColors.count(key) ||
            !g_cMetadataFunctions.emplace(key, std::move(signature)).second)
            error("duplicate C function " + name + ".");
        ++count;
    }
    if (file.bad() || count == 0) error("no readable import records.");
}
