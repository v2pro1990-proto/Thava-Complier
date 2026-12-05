#include <clang-c/Index.h>
#include "cattach_pe.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string text(CXString value) {
    const char* raw = clang_getCString(value);
    std::string result = raw ? raw : "";
    clang_disposeString(value);
    return result;
}

bool identifier(const std::string& value) {
    return !value.empty() && value.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos &&
        (value[0] < '0' || value[0] > '9');
}

std::string abiType(CXType type, bool result) {
    type = clang_getCanonicalType(type);
    switch (type.kind) {
    case CXType_Void: return result ? "void" : "";
    case CXType_Bool: return "bool";
    case CXType_Float: return "f32";
    case CXType_Double: return "f64";
    case CXType_Enum:
        return abiType(clang_getEnumDeclIntegerType(clang_getTypeDeclaration(type)), result);
    case CXType_Pointer: {
        CXType pointee = clang_getCanonicalType(clang_getPointeeType(type));
        if (pointee.kind == CXType_FunctionProto || pointee.kind == CXType_FunctionNoProto)
            return "";
        if (!result && (pointee.kind == CXType_Char_S || pointee.kind == CXType_Char_U) &&
            clang_isConstQualifiedType(pointee)) return "str";
        return "ptr";
    }
    default: break;
    }
    const auto kind = type.kind;
    const bool signedInt = kind == CXType_Char_S || kind == CXType_SChar || kind == CXType_Short ||
                           kind == CXType_Int || kind == CXType_Long || kind == CXType_LongLong;
    const bool unsignedInt = kind == CXType_Char_U || kind == CXType_UChar || kind == CXType_UShort ||
                             kind == CXType_UInt || kind == CXType_ULong || kind == CXType_ULongLong;
    if (!signedInt && !unsignedInt) return "";
    const auto bytes = clang_Type_getSizeOf(type);
    if (bytes != 1 && bytes != 2 && bytes != 4 && !(bytes == 8 && signedInt)) return "";
    return std::string(signedInt ? "i" : "u") + std::to_string(bytes * 8);
}

struct ParseResult {
    std::map<std::string, std::string> functions;
    std::map<std::string, std::string> constants;
    std::map<std::string, std::string> constantDeclarations;
    std::string error;
};

CXChildVisitResult visit(CXCursor cursor, CXCursor parent, CXClientData data) {
    auto& output = *static_cast<ParseResult*>(data);
    const auto kind = clang_getCursorKind(cursor);
    if (kind == CXCursor_LinkageSpec || kind == CXCursor_UnexposedDecl || kind == CXCursor_Namespace ||
        kind == CXCursor_EnumDecl)
        return CXChildVisit_Recurse;
    if (kind == CXCursor_EnumConstantDecl) {
        const auto name = text(clang_getCursorSpelling(cursor));
        auto found = output.constants.find(name);
        if (found == output.constants.end()) return CXChildVisit_Continue;
        const auto declaration = text(clang_getCursorUSR(cursor));
        const auto [previous, fresh] = output.constantDeclarations.emplace(name, declaration);
        if (!fresh && previous->second != declaration) {
            output.error = name + ": ambiguous enum constant";
            return CXChildVisit_Break;
        }
        const auto underlying = clang_getEnumDeclIntegerType(parent);
        const auto width = clang_Type_getSizeOf(underlying);
        if (width < 1 || width > 8) {
            output.error = name + ": unsupported enum storage width";
            return CXChildVisit_Break;
        }
        const auto encoding = abiType(underlying, false);
        if (!encoding.empty() && encoding.front() == 'i') {
            found->second = std::to_string(clang_getEnumConstantDeclValue(cursor));
        } else {
            const auto value = clang_getEnumConstantDeclUnsignedValue(cursor);
            if (value > static_cast<unsigned long long>(std::numeric_limits<long long>::max())) {
                output.error = name + ": enum constant is outside the signed 64-bit range";
                return CXChildVisit_Break;
            }
            found->second = std::to_string(value);
        }
        return CXChildVisit_Continue;
    }
    if (kind != CXCursor_FunctionDecl) return CXChildVisit_Continue;
    const auto name = text(clang_getCursorSpelling(cursor));
    auto found = output.functions.find(name);
    if (found == output.functions.end()) return CXChildVisit_Continue;

    const auto type = clang_getCursorType(cursor);
    const auto convention = clang_getFunctionTypeCallingConv(type);
    const auto symbol = text(clang_Cursor_getMangling(cursor));
    const auto count = clang_Cursor_getNumArguments(cursor);
    const auto returned = abiType(clang_getCursorResultType(cursor), true);
    if (clang_getCursorLinkage(cursor) != CXLinkage_External || symbol != name ||
        (convention != CXCallingConv_C && convention != CXCallingConv_Win64) ||
        type.kind != CXType_FunctionProto || clang_Cursor_isVariadic(cursor) ||
        count < 0 || count > 32 || returned.empty()) {
        output.error = name + ": expected an external C-ABI function with a supported fixed signature";
        return CXChildVisit_Break;
    }
    std::string record = "fn " + name + " " + symbol + " " + returned;
    for (int i = 0; i < count; ++i) {
        const auto arg = clang_getCursorType(clang_Cursor_getArgument(cursor, i));
        const auto encoding = abiType(arg, false);
        if (encoding.empty()) {
            output.error = name + ": unsupported parameter " + std::to_string(i + 1) +
                           " of type " + text(clang_getTypeSpelling(arg));
            return CXChildVisit_Break;
        }
        record += " " + encoding;
    }
    if (!found->second.empty() && found->second != record) {
        output.error = name + ": ambiguous declarations";
        return CXChildVisit_Break;
    }
    found->second = std::move(record);
    return CXChildVisit_Continue;
}

struct TranslationUnit {
    CXIndex index = clang_createIndex(0, 0);
    CXTranslationUnit unit = nullptr;
    ~TranslationUnit() {
        if (unit) clang_disposeTranslationUnit(unit);
        clang_disposeIndex(index);
    }
};

void parseHeader(TranslationUnit& tu, const std::string& header, const std::vector<const char*>& options,
                 CXUnsavedFile* source = nullptr) {
    if (clang_parseTranslationUnit2(tu.index, header.c_str(), options.data(), static_cast<int>(options.size()),
                                    source, source ? 1 : 0, CXTranslationUnit_SkipFunctionBodies,
                                    &tu.unit) != CXError_Success)
        throw std::runtime_error("Clang could not parse " + header);
    bool invalid = false;
    for (unsigned d = 0; d < clang_getNumDiagnostics(tu.unit); ++d) {
        auto diagnostic = clang_getDiagnostic(tu.unit, d);
        if (clang_getDiagnosticSeverity(diagnostic) >= CXDiagnostic_Error) {
            std::cerr << text(clang_formatDiagnostic(diagnostic, clang_defaultDiagnosticDisplayOptions())) << '\n';
            invalid = true;
        }
        clang_disposeDiagnostic(diagnostic);
    }
    if (invalid) throw std::runtime_error(source ? "expected object-like integer macros for unresolved constants"
                                                  : "header has errors for the selected target");
}

CXChildVisitResult visitMacroValue(CXCursor cursor, CXCursor, CXClientData data) {
    if (clang_getCursorKind(cursor) != CXCursor_VarDecl) return CXChildVisit_Continue;
    auto& output = *static_cast<ParseResult*>(data);
    const auto name = text(clang_getCursorSpelling(cursor));
    auto found = output.constants.find(name);
    if (found == output.constants.end()) return CXChildVisit_Continue;

    auto type = clang_getCanonicalType(clang_getCursorType(cursor));
    if (type.kind == CXType_Enum)
        type = clang_getCanonicalType(clang_getEnumDeclIntegerType(clang_getTypeDeclaration(type)));
    const auto encoding = abiType(type, false);
    const bool integer = type.kind == CXType_ULongLong ||
                         (!encoding.empty() && (encoding.front() == 'i' || encoding.front() == 'u'));
    auto value = integer ? clang_Cursor_Evaluate(cursor) : nullptr;
    if (!value || clang_EvalResult_getKind(value) != CXEval_Int) {
        if (value) clang_EvalResult_dispose(value);
        output.error = name + ": expected an integer constant expression";
        return CXChildVisit_Break;
    }
    if (clang_EvalResult_isUnsignedInt(value)) {
        const auto number = clang_EvalResult_getAsUnsigned(value);
        if (number <= static_cast<unsigned long long>(std::numeric_limits<long long>::max()))
            found->second = std::to_string(number);
    } else {
        found->second = std::to_string(clang_EvalResult_getAsLongLong(value));
    }
    clang_EvalResult_dispose(value);
    if (found->second.empty()) {
        output.error = name + ": macro constant is outside the signed 64-bit range";
        return CXChildVisit_Break;
    }
    return CXChildVisit_Continue;
}

void resolveMacroConstants(const std::string& header, const std::vector<const char*>& options,
                           ParseResult& result) {
    ParseResult probes;
    std::map<std::string, std::string> names;
    std::string declarations;
    // Check constant evaluation separately from storage. With the Windows ABI,
    // an anonymous enum alone could narrow a large macro value to 32 bits.
    for (const auto& [name, value] : result.constants) {
        if (!value.empty()) continue;
        const auto probe = "__thava_metadata_probe_" + std::to_string(names.size());
        names.emplace(probe, name);
        probes.constants.emplace(probe, "");
        declarations += "\n#if defined(" + name + ")\n";
        declarations += "enum { " + probe + "_check = ((" + name + ") == (" + name + ")) };\n";
        declarations += "static const __typeof__((" + name + ")) " + probe + " = (" + name + ");\n";
        declarations += "#else\n#error constant not found: " + name + "\n#endif\n";
    }
    if (names.empty()) return;
    std::ifstream file(header, std::ios::binary);
    if (!file) throw std::runtime_error("could not read " + header);
    std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("could not read " + header);
    contents += "\n" + declarations;
    CXUnsavedFile source{header.c_str(), contents.c_str(), static_cast<unsigned long>(contents.size())};
    TranslationUnit tu;
    parseHeader(tu, header, options, &source);
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visitMacroValue, &probes);
    if (!probes.error.empty()) {
        const auto colon = probes.error.find(':');
        const auto name = names.find(probes.error.substr(0, colon));
        if (name != names.end())
            throw std::runtime_error(name->second + probes.error.substr(colon));
        throw std::runtime_error(probes.error);
    }
    for (const auto& [probe, name] : names) {
        const auto& value = probes.constants.at(probe);
        if (value.empty()) throw std::runtime_error("could not evaluate macro " + name);
        result.constants.at(name) = value;
    }
}

void generate(int argc, char** argv) {
    if (argc < 6)
        throw std::runtime_error("usage: cattach-meta TARGET HEADER DLL OUTPUT.thdmeta [FUNCTION...] [--constant NAME]... [-- CLANG_FLAGS...]");
    const std::string target = argv[1];
    const std::string header = argv[2];
    const std::filesystem::path dllPath = argv[3];
    const bool verifyDll = dllPath.has_parent_path() || std::filesystem::exists(dllPath);
    const std::string dll = dllPath.filename().string();
    const std::filesystem::path output = argv[4];
    const std::string triple = target == "win-x64" ? "x86_64-pc-windows-msvc" : "aarch64-pc-windows-msvc";
    if (target != "win-x64" && target != "win-arm64") throw std::runtime_error("unsupported target " + target);
    if (dll.size() <= 4 || dll.substr(dll.size() - 4) != ".dll" ||
        dll.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string::npos)
        throw std::runtime_error("expected a DLL basename ending in .dll");
    if (output.extension() != ".thdmeta") throw std::runtime_error("output must end in .thdmeta");
    if (std::filesystem::exists(output)) throw std::runtime_error("output already exists");

    ParseResult result;
    int i = 5;
    for (; i < argc && std::string(argv[i]) != "--"; ++i) {
        const bool constant = std::string(argv[i]) == "--constant";
        if (constant && ++i == argc) throw std::runtime_error("--constant requires a name");
        const std::string name = argv[i];
        if (!identifier(name) || result.functions.count(name) || result.constants.count(name))
            throw std::runtime_error("invalid or duplicate import name " + name);
        (constant ? result.constants : result.functions).emplace(name, "");
    }
    if (result.functions.empty() && result.constants.empty())
        throw std::runtime_error("select at least one function or constant");
    std::string targetFlag = "--target=" + triple;
    std::vector<const char*> options{"-x", "c++", "-std=c++17"};
    for (++i; i < argc; ++i) options.push_back(argv[i]);
    options.push_back(targetFlag.c_str());
    TranslationUnit tu;
    parseHeader(tu, header, options);
    auto info = clang_getTranslationUnitTargetInfo(tu.unit);
    if (!info) throw std::runtime_error("Clang did not report the target ABI");
    const int pointerWidth = clang_TargetInfo_getPointerWidth(info);
    const auto actualTriple = text(clang_TargetInfo_getTriple(info));
    clang_TargetInfo_dispose(info);
    if (pointerWidth != 64 || actualTriple.rfind(triple, 0) != 0)
        throw std::runtime_error("Clang target does not match " + target);
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visit, &result);
    if (!result.error.empty()) throw std::runtime_error(result.error);
    for (const auto& [name, record] : result.functions)
        if (record.empty()) throw std::runtime_error("function declaration not found: " + name);
    resolveMacroConstants(header, options, result);

    if (verifyDll) {
        try {
            const auto exports = CAttachPE{}.readExports(dllPath, target == "win-arm64");
            for (const auto& [name, record] : result.functions) {
                std::istringstream fields(record);
                std::string kind, sourceName, symbol;
                fields >> kind >> sourceName >> symbol;
                if (!exports.count(symbol)) throw std::runtime_error("missing named export " + name);
            }
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(dllPath.string() + ": " + error.what());
        }
    }

    std::ofstream file(output, std::ios::binary);
    file << "thava-c-abi " << (result.constants.empty() ? 1 : 2)
         << "\ntarget " << target << "\nlibrary " << dll << '\n';
    for (const auto& [name, record] : result.functions) file << record << '\n';
    for (const auto& [name, value] : result.constants) file << "const " << name << ' ' << value << '\n';
    file.close();
    if (!file) throw std::runtime_error("could not write " + output.string());
}

} // namespace

int main(int argc, char** argv) {
    try {
        generate(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "cattach-meta: " << error.what() << '\n';
        return 1;
    }
}
