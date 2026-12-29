#include <array>
#include <clang-c/Index.h>
#include "cattach_pe.hpp"
#include "../src/cattach_abi_limits.hpp"

#include <algorithm>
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

bool qualifiedIdentifier(const std::string& name) {
    std::size_t start = 0;
    for (;;) {
        const auto end = name.find("::", start);
        if (!identifier(name.substr(start, end - start))) return false;
        if (end == std::string::npos) return true;
        start = end + 2;
    }
}

std::string declarationLocation(CXCursor cursor) {
    CXFile file = nullptr;
    unsigned line = 0, column = 0;
    clang_getSpellingLocation(clang_getCursorLocation(cursor), &file, &line, &column, nullptr);
    if (!file || !line) return "";
    return " [" + text(clang_getFileName(file)) + ":" + std::to_string(line) +
           ":" + std::to_string(column) + "]";
}

std::string abiType(CXType type, bool result) {
    type = clang_getCanonicalType(type);
    switch (type.kind) {
    case CXType_Void: return result ? "void" : "";
    case CXType_Bool: return "bool";
    case CXType_Float: return "f32";
    case CXType_Double: return "f64";
    case CXType_LongDouble:
        // The Microsoft target uses binary64 for long double.
        return clang_Type_getSizeOf(type) == 8 ? "f64" : "";
    case CXType_WChar:
        // Windows wchar_t is an unsigned 16-bit code unit.
        return clang_Type_getSizeOf(type) == 2 ? "u16" : "";
    case CXType_Char16: return "u16";
    case CXType_Char32: return "u32";
    case CXType_Unexposed:
        // libclang does not expose char8_t as a distinct CXTypeKind.
        return text(clang_getTypeSpelling(clang_getUnqualifiedType(type))) == "char8_t" ? "u8" : "";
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
    case CXType_ConstantArray:
    case CXType_IncompleteArray:
    case CXType_VariableArray: {
        if (result) return "";
        const auto element = clang_getCanonicalType(clang_getArrayElementType(type));
        if ((element.kind == CXType_Char_S || element.kind == CXType_Char_U) &&
            (clang_isConstQualifiedType(type) || clang_isConstQualifiedType(element))) return "str";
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
    if (bytes != 1 && bytes != 2 && bytes != 4 && bytes != 8) return "";
    return std::string(signedInt ? "i" : "u") + std::to_string(bytes * 8);
}

constexpr const char* colorFields[] = {"r", "g", "b", "a"};

std::string vectorName(CXType type) {
    const auto width = clang_Type_getSizeOf(type);
    if ((width != 16 && width != 32) || clang_Type_getAlignOf(type) != width) return "";
    const auto canonical = clang_getCanonicalType(type);
    if (canonical.kind == CXType_Record) {
        const auto decl = clang_getTypeDeclaration(canonical);
        const auto name = text(clang_getCursorSpelling(decl));
        if (cAttachVectorBytes(name) == width && clang_Location_isInSystemHeader(clang_getCursorLocation(decl)))
            return name;
    }
    if (canonical.kind == CXType_Vector || canonical.kind == CXType_ExtVector) {
        while (type.kind == CXType_Typedef || type.kind == CXType_Elaborated) {
            if (type.kind == CXType_Elaborated) {
                type = clang_Type_getNamedType(type);
                continue;
            }
            const auto decl = clang_getTypeDeclaration(type);
            const auto name = text(clang_getCursorSpelling(decl));
            if (cAttachVectorBytes(name) == width) return name;
            type = clang_getTypedefDeclUnderlyingType(decl);
        }
    }
    return "";
}

std::string namedPointerType(CXType type, std::map<std::string, std::string>& layouts,
                             const std::set<std::string>* pointerTypes);

std::string qualifiedName(CXCursor cursor, std::string name) {
    for (auto scope = clang_getCursorSemanticParent(cursor);
         !clang_Cursor_isNull(scope) && clang_getCursorKind(scope) != CXCursor_TranslationUnit;
         scope = clang_getCursorSemanticParent(scope)) {
        const auto prefix = text(clang_getCursorSpelling(scope));
        if (!prefix.empty()) name = prefix + "::" + name;
    }
    return name;
}

std::string abiRecord(CXType type, std::map<std::string, std::string>& layouts, bool allowFlexible = false,
                      const std::set<std::string>* pointerTypes = nullptr,
                      const std::map<std::string, std::string>* recordAliases = nullptr,
                      bool scalarClass = false, bool* extendedLayouts = nullptr,
                      const std::set<std::string>* typedRecords = nullptr) {
    if (!vectorName(type).empty()) return "";
    type = clang_getCanonicalType(type);
    if (type.kind != CXType_Record || (!scalarClass && !clang_isPODType(type))) return "";
    // libclang can return a forward declaration for a complete canonical type.
    const auto record = clang_getCursorDefinition(clang_getTypeDeclaration(type));
    if (clang_Cursor_isNull(record)) return "";
    auto name = text(clang_getCursorSpelling(record));
    if (recordAliases && !recordAliases->empty()) {
        const auto alias = recordAliases->find(qualifiedName(record, name));
        if (alias != recordAliases->end()) name = alias->second;
    }
    const auto kind = clang_getCursorKind(record);
    if ((kind != CXCursor_StructDecl && kind != CXCursor_UnionDecl && !(scalarClass && kind == CXCursor_ClassDecl)) ||
        !identifier(name)) return "";
    const auto size = clang_Type_getSizeOf(type);
    const auto align = clang_Type_getAlignOf(type);
    const int maxSize = extendedLayouts ? cAttachMaxExtendedRecordSize : cAttachMaxRecordSize;
    const int maxAlignment = extendedLayouts ? cAttachMaxExtendedRecordAlignment : 16;
    if (size <= 0 || size > maxSize || align <= 0 || align > maxAlignment) return "";
    struct Fields {
        std::string text;
        std::map<std::string, std::string>& layouts;
        bool allowFlexible;
        const std::set<std::string>* pointerTypes;
        const std::map<std::string, std::string>* recordAliases;
        bool* extendedLayouts;
        bool needsExtended;
        const std::set<std::string>* typedRecords;
        std::string owner;
        bool hasFlexible = false;
    } fields{"", layouts, allowFlexible && kind == CXCursor_StructDecl, pointerTypes, recordAliases,
             extendedLayouts, size > cAttachMaxRecordSize || align > 16, typedRecords, name};
    const auto invalid = clang_visitChildren(record, [](CXCursor field, CXCursor, CXClientData data) {
        if (clang_getCursorKind(field) != CXCursor_FieldDecl) return CXChildVisit_Continue;
        const auto fieldName = text(clang_getCursorSpelling(field));
        auto& result = *static_cast<Fields*>(data);
        if (result.hasFlexible) return CXChildVisit_Break;
        const auto declared = clang_getCursorType(field);
        const auto type = clang_getCanonicalType(declared);
        auto encoding = abiType(type, true);
        const auto offset = clang_Cursor_getOffsetOfField(field);
        const bool bitField = clang_Cursor_isBitField(field);
        if (bitField && fieldName.empty()) return CXChildVisit_Continue;
        if (!identifier(fieldName) || offset < 0 || (!bitField && offset % 8)) return CXChildVisit_Break;
        if (bitField) {
            const int width = clang_getFieldDeclBitWidth(field);
            if (width <= 0 || width > 32 || encoding.empty() ||
                (encoding[0] != 'i' && encoding[0] != 'u' && encoding != "bool")) return CXChildVisit_Break;
            encoding = "bits:" + encoding + ":" + std::to_string(width);
        } else if (type.kind == CXType_ConstantArray || type.kind == CXType_IncompleteArray) {
            const bool flexible = type.kind == CXType_IncompleteArray;
            if (flexible && (!result.allowFlexible || result.text.empty())) return CXChildVisit_Break;
            auto elementType = flexible ? clang_getArrayElementType(type) : type;
            int elements = 1;
            std::string shape = flexible ? "0" : "";
            while (elementType.kind == CXType_ConstantArray) {
                const auto count = clang_getArraySize(elementType);
                const int maxElements = flexible || !result.needsExtended ? cAttachMaxArrayElements : cAttachMaxExtendedRecordSize;
                if (count <= 0 || count > maxElements / elements) return CXChildVisit_Break;
                elements *= static_cast<int>(count);
                if (!shape.empty()) shape += 'x';
                shape += std::to_string(count);
                elementType = clang_getArrayElementType(elementType);
            }
            auto element = abiType(elementType, true);
            if (element.empty()) element = abiRecord(elementType, result.layouts, false, result.pointerTypes, result.recordAliases, false, result.extendedLayouts, result.typedRecords);
            if (element.empty()) return CXChildVisit_Break;
            const auto prefix = flexible ? "flex:" : shape.find('x') == std::string::npos ? "array:" : "arrayN:";
            encoding = prefix + element + ":" + shape;
            result.hasFlexible = flexible;
        } else if (encoding.empty()) {
            encoding = namedPointerType(declared, result.layouts, result.pointerTypes);
            if (encoding.empty()) encoding = abiRecord(type, result.layouts, false, result.pointerTypes, result.recordAliases, false, result.extendedLayouts, result.typedRecords);
        }
        if (result.typedRecords && !bitField && type.kind == CXType_Pointer) {
            const auto pointee = clang_getCanonicalType(clang_getPointeeType(type));
            if (pointee.kind == CXType_Char_S && clang_isConstQualifiedType(pointee) &&
                !clang_isVolatileQualifiedType(pointee)) {
                encoding = "cstr";
            } else if (pointee.kind == CXType_Record && !clang_isConstQualifiedType(pointee) &&
                       !clang_isVolatileQualifiedType(pointee)) {
                const auto name = text(clang_getCursorSpelling(clang_getTypeDeclaration(pointee)));
                if (name != result.owner && result.typedRecords->count(name)) encoding = "rptr:" + name;
            } else if (encoding.empty() && pointee.kind == CXType_FunctionProto) {
                // Unselected callback types remain opaque. Selected typedefs use fnref.
                encoding = "ptr";
            }
        }
        if (encoding.empty()) return CXChildVisit_Break;
        result.text += " " + fieldName + " " + encoding + " " + std::to_string(bitField ? offset : offset / 8);
        return CXChildVisit_Continue;
    }, &fields);
    if (invalid || fields.text.empty()) return "";
    const auto layout = std::string(kind == CXCursor_UnionDecl ? "union " : "record ") + name + " " +
                        std::to_string(size) + " " + std::to_string(align) + fields.text;
    const auto [previous, fresh] = layouts.emplace(name, layout);
    if (!fresh && previous->second != layout) return "";
    if (extendedLayouts && fields.needsExtended) *extendedLayouts = true;
    return "record:" + name;
}

bool addVectorLayout(const std::string& name, std::map<std::string, std::string>& layouts) {
    static const std::map<std::string_view, std::string_view> fields = {
        {"__m128", "x f32 0 y f32 4 z f32 8 w f32 12"},
        {"__m128d", "x f64 0 y f64 8"},
        {"__m128i", "lo u64 0 hi u64 8"},
        {"__m256", "x0 f32 0 x1 f32 4 x2 f32 8 x3 f32 12 x4 f32 16 x5 f32 20 x6 f32 24 x7 f32 28"},
        {"__m256d", "x f64 0 y f64 8 z f64 16 w f64 24"},
        {"__m256i", "x u64 0 y u64 8 z u64 16 w u64 24"},
    };
    const auto width = std::to_string(cAttachVectorBytes(name));
    const auto layout = "record " + name + " " + width + " " + width + " " + std::string(fields.at(name));
    const auto [entry, fresh] = layouts.emplace(name, layout);
    return fresh || entry->second == layout;
}

std::string vectorcallType(CXType type, bool result, std::map<std::string, std::string>& layouts) {
    const auto scalar = abiType(type, result);
    if (!scalar.empty()) return scalar;
    const auto vector = vectorName(type);
    if (!vector.empty()) return addVectorLayout(vector, layouts) ? "vec:" + vector : "";

    type = clang_getCanonicalType(type);
    const auto align = clang_Type_getAlignOf(type);
    if (type.kind != CXType_Record || !clang_isPODType(type) || (align != 16 && align != 32)) return "";
    const auto decl = clang_getTypeDeclaration(type);
    const auto name = text(clang_getCursorSpelling(decl));
    if (clang_getCursorKind(decl) != CXCursor_StructDecl || !identifier(name)) return "";
    struct Aggregate {
        int count = 0;
        std::string element;
        std::string fields;
    } aggregate;
    const auto invalid = clang_visitChildren(decl, [](CXCursor field, CXCursor, CXClientData data) {
        if (clang_getCursorKind(field) != CXCursor_FieldDecl) return CXChildVisit_Continue;
        auto& aggregate = *static_cast<Aggregate*>(data);
        const auto name = text(clang_getCursorSpelling(field));
        auto type = clang_getCursorType(field);
        const auto canonical = clang_getCanonicalType(type);
        const bool array = canonical.kind == CXType_ConstantArray;
        const auto count = array ? clang_getArraySize(canonical) : 1;
        if (array) {
            const auto declaredElement = clang_getArrayElementType(type);
            type = declaredElement.kind == CXType_Invalid ? clang_getArrayElementType(canonical) : declaredElement;
        }
        const auto element = vectorName(type);
        const auto width = cAttachVectorBytes(element);
        const auto offset = clang_Cursor_getOffsetOfField(field);
        if (!identifier(name) || !width || count < 1 || count > 4 - aggregate.count ||
            offset != aggregate.count * width * 8 || (!aggregate.element.empty() && aggregate.element != element))
            return CXChildVisit_Break;
        aggregate.element = element;
        const auto encoding = "record:" + element;
        aggregate.fields += " " + name + " " + (array ? "array:" + encoding + ":" + std::to_string(count) : encoding) +
                            " " + std::to_string(offset / 8);
        aggregate.count += static_cast<int>(count);
        return CXChildVisit_Continue;
    }, &aggregate);
    const auto bytes = aggregate.count * align;
    if (invalid || !aggregate.count || align != cAttachVectorBytes(aggregate.element) ||
        clang_Type_getSizeOf(type) != bytes || !addVectorLayout(aggregate.element, layouts)) return "";
    const auto layout = "record " + name + " " + std::to_string(bytes) + " " + std::to_string(align) + aggregate.fields;
    const auto [entry, fresh] = layouts.emplace(name, layout);
    return fresh || entry->second == layout ? "hva:" + name : "";
}

bool rgbaColor(CXType type) {
    type = clang_getCanonicalType(type);
    if (type.kind != CXType_Record || clang_Type_getSizeOf(type) != 4 || clang_Type_getAlignOf(type) != 1)
        return false;
    const auto record = clang_getTypeDeclaration(type);
    if (clang_getCursorKind(record) != CXCursor_StructDecl || text(clang_getCursorSpelling(record)) != "Color")
        return false;
    unsigned fields = 0;
    const auto invalid = clang_visitChildren(record, [](CXCursor field, CXCursor, CXClientData data) {
        if (clang_getCursorKind(field) != CXCursor_FieldDecl) return CXChildVisit_Continue;
        auto& index = *static_cast<unsigned*>(data);
        if (index >= 4 || text(clang_getCursorSpelling(field)) != colorFields[index] ||
            clang_Cursor_isBitField(field) || clang_Cursor_getOffsetOfField(field) != 8 * index ||
            clang_getCanonicalType(clang_getCursorType(field)).kind != CXType_UChar)
            return CXChildVisit_Break;
        ++index;
        return CXChildVisit_Continue;
    }, &fields);
    return !invalid && fields == 4;
}

bool hasIndirectSpecialMember(CXType value);

std::string functionPointerSignature(CXType type, std::map<std::string, std::string>& layouts, bool callback,
                                     const std::set<std::string>* pointerTypes = nullptr,
                                     bool explicitlyNamed = false) {
    if (type.kind != CXType_FunctionProto) return "";
    const bool variadic = clang_isFunctionTypeVariadic(type);
    if (variadic && !explicitlyNamed) return "";
    const auto convention = clang_getFunctionTypeCallingConv(type);
    const bool vectorcall = explicitlyNamed && convention == CXCallingConv_X86VectorCall;
    const bool sysv = explicitlyNamed && convention == CXCallingConv_X86_64SysV;
    if (convention != CXCallingConv_C && convention != CXCallingConv_Win64 && !vectorcall && !sysv) return "";
    if (sysv && clang_getExceptionSpecificationType(type) !=
                    CXCursor_ExceptionSpecificationKind_BasicNoexcept) return "";
    const int count = clang_getNumArgTypes(type);
    if (count < (variadic ? 1 : 0) || count > cAttachMaxCallArgs || (vectorcall && variadic)) return "";
    const auto classify = [&](CXType value, bool result) {
        if (sysv) {
            if (auto scalar = abiType(value, result); !scalar.empty()) return scalar;
            return abiRecord(value, layouts, false, pointerTypes);
        }
        if (explicitlyNamed) {
            if (auto named = namedPointerType(value, layouts, pointerTypes); !named.empty()) return named;
        }
        if (vectorcall) return vectorcallType(value, result, layouts);
        // C callbacks receive a raw character pointer. Calls into C can pass Thava strings.
        auto scalar = abiType(value, result || callback);
        return scalar.empty() ? abiRecord(value, layouts, false, pointerTypes) : scalar;
    };
    const auto resultType = clang_getResultType(type);
    auto result = classify(resultType, true);
    bool objectResult = false;
    if (result.empty() && explicitlyNamed && !callback && !vectorcall && !sysv && !variadic &&
        count < cAttachMaxCallArgs && hasIndirectSpecialMember(resultType)) {
        const auto alignment = clang_Type_getAlignOf(resultType);
        if (alignment <= 0 || alignment > (1 << 20) || (alignment & (alignment - 1))) return "";
        result = std::to_string(alignment);
        objectResult = true;
    }
    if (result.empty() || (!callback && !explicitlyNamed && count == 0 && result == "void")) return "";
    std::string encoding = (objectResult ? "fnobj:" : callback ? "cb:" : vectorcall ? "fnvec:" :
                            sysv ? (variadic ? "fnsva:" : "fnsys:") :
                            variadic ? "fnvar:" : "fnptr:") + result;
    for (int i = 0; i < count; ++i) {
        const auto param = classify(clang_getArgType(type, i), false);
        if (param.empty() || param == "void") return "";
        encoding += "," + param;
    }
    return encoding;
}

std::string namedPointerType(CXType type, std::map<std::string, std::string>& layouts,
                             const std::set<std::string>* pointerTypes) {
    if (!pointerTypes || pointerTypes->empty()) return "";
    for (auto alias = type; alias.kind == CXType_Elaborated || alias.kind == CXType_Typedef;) {
        if (alias.kind == CXType_Elaborated) {
            alias = clang_Type_getNamedType(alias);
            continue;
        }
        const auto declaration = clang_getTypeDeclaration(alias);
        const auto name = text(clang_getCursorSpelling(declaration));
        if (!pointerTypes->count(name)) {
            alias = clang_getTypedefDeclUnderlyingType(declaration);
            continue;
        }
        const auto canonical = clang_getCanonicalType(alias);
        if (canonical.kind != CXType_Pointer) return "";
        if (const auto known = layouts.find(name); known != layouts.end())
            return known->second.rfind("fntype ", 0) == 0 ? "fnref:" + name : "";
        auto candidate = layouts;
        candidate.emplace(name, ""); // Reserve the name while resolving record dependencies.
        auto underlying = clang_getTypedefDeclUnderlyingType(declaration);
        while (underlying.kind == CXType_Typedef || underlying.kind == CXType_Elaborated) {
            underlying = underlying.kind == CXType_Elaborated ? clang_Type_getNamedType(underlying) :
                clang_getTypedefDeclUnderlyingType(clang_getTypeDeclaration(underlying));
        }
        const auto pointee = clang_getPointeeType(underlying.kind == CXType_Pointer ? underlying : canonical);
        const auto signature = functionPointerSignature(pointee, candidate, false, pointerTypes, true);
        if (signature.empty()) return "";
        candidate.at(name) = "fntype " + name + " " + signature;
        layouts.swap(candidate);
        return "fnref:" + name;
    }
    return "";
}

std::string win64ResultType(CXType type, std::map<std::string, std::string>& layouts,
                            const std::set<std::string>& pointerTypes) {
    if (auto named = namedPointerType(type, layouts, &pointerTypes); !named.empty()) return named;
    const auto canonical = clang_getCanonicalType(type);
    if (canonical.kind == CXType_Pointer) {
        const auto pointee = clang_getCanonicalType(clang_getPointeeType(canonical));
        if (pointee.kind == CXType_FunctionNoProto) return "fnaddr";
        if (pointee.kind == CXType_FunctionProto) {
            auto candidateLayouts = layouts;
            auto signature = functionPointerSignature(pointee, candidateLayouts, false, &pointerTypes);
            if (signature.empty()) return "fnaddr";
            layouts.swap(candidateLayouts);
            return signature;
        }
    }
    auto scalar = abiType(type, true);
    return scalar.empty() ? abiRecord(type, layouts, false, &pointerTypes) : scalar;
}

std::string win64ParameterType(CXType type, std::map<std::string, std::string>& layouts,
                               const std::set<std::string>& pointerTypes,
                               const std::set<std::string>* typedRecords = nullptr) {
    if (const auto named = namedPointerType(type, layouts, &pointerTypes); !named.empty())
        return "cbref:" + named.substr(6);
    type = clang_getCanonicalType(type);
    if (type.kind == CXType_Pointer) {
        const auto pointee = clang_getCanonicalType(clang_getPointeeType(type));
        if (pointee.kind == CXType_FunctionProto) return functionPointerSignature(pointee, layouts, true, &pointerTypes);
        if (pointee.kind == CXType_Record && !clang_isVolatileQualifiedType(pointee)) {
            auto candidateLayouts = layouts;
            const auto name = text(clang_getCursorSpelling(clang_getTypeDeclaration(pointee)));
            const bool typed = typedRecords && typedRecords->count(name);
            const auto record = abiRecord(pointee, candidateLayouts, true, &pointerTypes, nullptr,
                                          false, nullptr, typed ? typedRecords : nullptr);
            if (typed && record.empty()) return "";
            if (!record.empty()) {
                layouts.swap(candidateLayouts);
                return std::string(clang_isConstQualifiedType(pointee) ? "cref:" : "ref:") + record.substr(7);
            }
        }
    }
    auto encoded = abiType(type, false);
    return encoded.empty() ? abiRecord(type, layouts, false, &pointerTypes) : encoded;
}

enum class TemporaryRole { None, Consume, Factory, Copy, Move, Destroy };

struct FunctionImport {
    std::string symbol;
    std::string record;
    bool explicitlySelected = false;
    std::map<std::string, std::string> layouts{};
    bool explicitlyAliased = false;
    bool cpp = false;
    int virtualSlot = -1;
    long long objectSize = 0;
    long long objectAlignment = 0;
    long long resultObjectSize = 0;
    long long resultObjectAlignment = 0;
    std::string temporaryType{};
    TemporaryRole temporaryRole = TemporaryRole::None;
};

struct VariableImport {
    std::string symbol;
    std::string encoding;
    bool writable = false;
    bool threadLocal = false;
    std::string tlsBinding{};
};

struct ParseResult {
    std::set<std::string> pointerTypes;
    std::set<std::string> typedRecords;
    std::multimap<std::string, std::string> cppAliases;
    std::map<std::string, std::string> cppThis;
    std::map<std::string, std::string> cppMembers;
    std::set<std::string> cppValues;
    std::set<std::string> cppDeletingDestructors;
    std::set<std::string> cppBaseStructors;
    std::set<std::string> cppMemberValueLayouts;
    bool listBaseStructors = false;
    std::map<std::string, std::string> cppTemplateProbes;
    std::vector<std::string> cppLifetimeTypes;
    std::map<std::string, CXCursorKind> cppLifetimeProbes;
    std::map<std::string, std::string> cppRecordAliases;
    bool cppObjects = false;
    bool cppArrays = false;
    std::map<std::string, std::pair<std::string, std::string>> cppObservers;
    std::map<std::string, std::string> cppCaptures;
    std::map<std::string, std::array<std::string, 4>> cppTemporaries;
    std::set<std::string> cppTemporaryMoves;
    bool marshalledArray = false;
    bool mingw = false;
    bool gnuObjects = false;
    bool combinedCpp = false;
    bool msvcExtras = false;
    bool gnuExtras = false;
    bool sysvCalls = false;
    bool sysvExtensions = false;
    bool sysvRecords = false;
    std::map<std::pair<std::string, int>, std::set<int>> msvcVbptrLayouts;
    bool defaultSimd = false;
    bool extendedLayouts = false;
    std::set<std::string> cppGuards;
    struct DataMemberAlias {
        std::string declaration;
        std::string record;
        bool readOnly = false;
        int vbptr = -1;
        std::map<std::string, std::string> layouts{};
        bool namedField = false;
        bool borrowedObject = false;
    };
    std::map<std::string, DataMemberAlias> cppData;
    const std::set<std::string>* listCppExports = nullptr;
    const CAttachPEExports* cppPE = nullptr;
    std::map<std::string, std::string> cppDeclarations;
    std::map<std::string, std::string> pointerLayouts;
    std::map<std::string, FunctionImport> functions;
    std::map<std::string, VariableImport> variables;
    std::map<std::string, std::string> constants;
    std::map<std::string, std::string> constantDeclarations;
    std::map<std::string, std::string> skippedFunctions;
    std::string error;
    const std::set<std::string>* discoverExports = nullptr;
    bool allowColor = false;
    bool skipUnsupported = false;
};

bool hasVirtualBase(CXCursor record) {
    bool found = false;
    clang_visitChildren(record, [](CXCursor child, CXCursor, CXClientData data) {
        if (clang_getCursorKind(child) != CXCursor_CXXBaseSpecifier) return CXChildVisit_Continue;
        if (!clang_isVirtualBase(child) &&
            !hasVirtualBase(clang_getTypeDeclaration(clang_getCursorType(child)))) return CXChildVisit_Continue;
        *static_cast<bool*>(data) = true;
        return CXChildVisit_Break;
    }, &found);
    return found;
}

// The legacy libstdc++ std::string specialization is a one-word COW
// handle with a nontrivial destructor. libclang may omit instantiated members
// from cursor traversal even after it has laid out the complete specialization.
bool isGnuCowString(CXType type) {
    const auto canonical = clang_getCanonicalType(type);
    if (canonical.kind != CXType_Record || clang_Type_getSizeOf(canonical) != 8 ||
        clang_Type_getAlignOf(canonical) != 8) return false;
    const auto primary = clang_getSpecializedCursorTemplate(clang_getTypeDeclaration(canonical));
    if (clang_Cursor_isNull(primary) ||
        qualifiedName(primary, text(clang_getCursorSpelling(primary))) != "std::basic_string")
        return false;
    const auto spelling = text(clang_getTypeSpelling(canonical));
    return spelling == "std::basic_string<char>" ||
           spelling == "std::basic_string<char, std::char_traits<char>, std::allocator<char>>";
}

bool hasIndirectSpecialMember(CXType value) {
    value = clang_getCanonicalType(value);
    while (value.kind == CXType_ConstantArray)
        value = clang_getCanonicalType(clang_getArrayElementType(value));
    if (value.kind != CXType_Record || clang_isPODType(value)) return false;
    const auto definition = clang_getCursorDefinition(clang_getTypeDeclaration(value));
    if (clang_Cursor_isNull(definition)) return false;
    return clang_visitChildren(definition, [](CXCursor child, CXCursor, CXClientData) {
        const auto kind = clang_getCursorKind(child);
        if (kind == CXCursor_FieldDecl || kind == CXCursor_CXXBaseSpecifier)
            return hasIndirectSpecialMember(clang_getCursorType(child)) ? CXChildVisit_Break : CXChildVisit_Continue;
        if (kind != CXCursor_Constructor && kind != CXCursor_Destructor) return CXChildVisit_Continue;
        if (clang_CXXMethod_isDeleted(child) || clang_CXXMethod_isDefaulted(child)) return CXChildVisit_Continue;
        return kind == CXCursor_Destructor || clang_CXXConstructor_isCopyConstructor(child) ||
               clang_CXXConstructor_isMoveConstructor(child) ? CXChildVisit_Break : CXChildVisit_Continue;
    }, nullptr);
}

bool isSmallConstructorOnlyClass(CXType value) {
    value = clang_getCanonicalType(value);
    if (value.kind != CXType_Record || clang_isPODType(value)) return false;
    const auto size = clang_Type_getSizeOf(value);
    if ((size != 1 && size != 2 && size != 4 && size != 8) || hasIndirectSpecialMember(value)) return false;
    const auto definition = clang_getCursorDefinition(clang_getTypeDeclaration(value));
    if (clang_Cursor_isNull(definition)) return false;
    return !clang_visitChildren(definition, [](CXCursor child, CXCursor, CXClientData) {
        const auto kind = clang_getCursorKind(child);
        if (kind == CXCursor_CXXBaseSpecifier || kind == CXCursor_Destructor ||
            (kind == CXCursor_CXXMethod && clang_CXXMethod_isVirtual(child))) return CXChildVisit_Break;
        if (kind == CXCursor_Constructor && (clang_CXXConstructor_isCopyConstructor(child) ||
            clang_CXXConstructor_isMoveConstructor(child))) return CXChildVisit_Break;
        if (kind == CXCursor_FieldDecl && (clang_getCXXAccessSpecifier(child) != CX_CXXPublic ||
            abiType(clang_getCursorType(child), true).empty())) return CXChildVisit_Break;
        return CXChildVisit_Continue;
    }, nullptr);
}

int cppIntArrayExtent(CXType canonical) {
    if (canonical.kind != CXType_Record) return 0;
    const auto primary = clang_getSpecializedCursorTemplate(clang_getTypeDeclaration(canonical));
    if (clang_Cursor_isNull(primary) || text(clang_getCursorSpelling(primary)) != "array") return 0;
    const auto owner = clang_getCursorSemanticParent(primary);
    if (clang_getCursorKind(owner) != CXCursor_Namespace || text(clang_getCursorSpelling(owner)) != "std" ||
        clang_getCursorKind(clang_getCursorSemanticParent(owner)) != CXCursor_TranslationUnit) return 0;

    auto name = text(clang_getTypeSpelling(canonical));
    name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
    constexpr std::string_view prefix = "std::array<int,";
    if (name.rfind(prefix, 0) != 0 || name.back() != '>') return 0;
    const auto count = std::string_view(name).substr(prefix.size(), name.size() - prefix.size() - 1);
    std::int32_t extent = 0;
    if (!cAttachParseInt(count, extent) || extent < 1 || extent > 64) return 0;
    return extent;
}

std::string cppArrayType(CXType type) {
    const auto canonical = clang_getCanonicalType(type);
    const auto extent = cppIntArrayExtent(canonical);
    // std::array is contiguous. Require a trivial layout with no extra
    // storage beyond the signed 32-bit elements on this target.
    if (!extent || !clang_isPODType(canonical) || clang_Type_getSizeOf(canonical) != 4 * extent ||
        clang_Type_getAlignOf(canonical) != 4) return {};
    return "array32:" + std::to_string(extent);
}

std::string cppValueType(CXType type, bool result,
                         std::map<std::string, std::string>& layouts, ParseResult& output) {
    const auto canonical = clang_getCanonicalType(type);
    if (canonical.kind == CXType_LValueReference || canonical.kind == CXType_RValueReference) {
        const auto value = clang_getCanonicalType(clang_getPointeeType(canonical));
        return value.kind == CXType_FunctionProto || value.kind == CXType_FunctionNoProto ? "" : "ptr";
    }
    if (auto scalar = abiType(type, result); !scalar.empty()) return scalar;
    if (canonical.kind == CXType_MemberPointer) {
        const auto width = clang_Type_getSizeOf(canonical);
        if (width == 4) return "u32";
        if (width == 8) return "u64";
        const auto alignment = clang_Type_getAlignOf(canonical);
        if ((width != 12 && width != 16 && width != 24) || (alignment != 4 && alignment != 8) ||
            width % alignment) return "";
        // Opaque bytes preserve all adjustment, virtual-dispatch and null encodings.
        const auto storage = "Win64MemberPointer" + std::to_string(width) + "A" + std::to_string(alignment);
        std::string layout = "record " + storage + " " + std::to_string(width) + " " + std::to_string(alignment);
        for (int offset = 0; offset < width; offset += static_cast<int>(alignment))
            layout += " word" + std::to_string(offset / alignment) +
                      (alignment == 4 ? " u32 " : " u64 ") + std::to_string(offset);
        const auto [previous, fresh] = layouts.emplace(storage, layout);
        return fresh || previous->second == layout ? "record:" + storage : "";
    }
    if (output.mingw && canonical.kind == CXType_LongDouble &&
        clang_Type_getSizeOf(canonical) == 16 && clang_Type_getAlignOf(canonical) == 16) {
        // MinGW-w64 passes the 80-bit value in 16-byte storage in both directions.
        const std::string storage = "Win64LongDouble";
        const std::string layout = "record " + storage + " 16 16 payloadLow u64 0 payloadHigh u16 8";
        const auto [previous, fresh] = layouts.emplace(storage, layout);
        if (fresh || previous->second == layout) return "record:" + storage;
        return "";
    }
    if (canonical.kind == CXType_Record)
        return abiRecord(type, layouts, false, &output.pointerTypes, &output.cppRecordAliases, false, &output.extendedLayouts);
    if (canonical.kind == CXType_Pointer) {
        if (result) return win64ResultType(type, layouts, output.pointerTypes);
        return win64ParameterType(type, layouts, output.pointerTypes);
    }
    return "";
}

std::string gnuVtableSymbol(CXCursor owner) {
    const auto name = qualifiedName(owner, text(clang_getCursorSpelling(owner)));
    if (!qualifiedIdentifier(name)) return {};
    std::string encoding;
    std::size_t start = 0;
    for (;;) {
        const auto separator = name.find("::", start);
        const auto part = name.substr(start, separator == std::string::npos ? separator : separator - start);
        encoding += std::to_string(part.size()) + part;
        if (separator == std::string::npos) break;
        start = separator + 2;
    }
    return start ? "_ZTVN" + encoding + "E" : "_ZTV" + encoding;
}

int findCppVirtualSlot(const CAttachPEExports& image, CXCursor owner, const std::string& symbol, bool mingw) {
    const auto function = image.functions.find(symbol);
    if (function == image.functions.end()) return -1;
    std::string table;
    if (mingw) {
        table = gnuVtableSymbol(owner);
    } else {
        const auto scope = symbol.find('@');
        const auto scopeEnd = scope == std::string::npos ? scope : symbol.find("@@", scope);
        if (scopeEnd == std::string::npos) return -1;
        table = "??_7" + symbol.substr(scope + 1, scopeEnd + 1 - scope) + "6B@";
    }
    const auto vtable = image.virtualTables.find(table);
    if (vtable == image.virtualTables.end()) return -1;

    const auto definition = clang_getCursorDefinition(owner);
    if (clang_Cursor_isNull(definition)) return -1;
    struct VtableShape { bool mingw; unsigned slots = 0; } shape{mingw};
    const auto invalid = clang_visitChildren(definition, [](CXCursor child, CXCursor, CXClientData data) {
        const auto kind = clang_getCursorKind(child);
        if (kind == CXCursor_CXXBaseSpecifier) return CXChildVisit_Break;
        if ((kind == CXCursor_CXXMethod || kind == CXCursor_Destructor || kind == CXCursor_ConversionFunction) &&
            clang_CXXMethod_isVirtual(child)) {
            auto& shape = *static_cast<VtableShape*>(data);
            shape.slots += shape.mingw && kind == CXCursor_Destructor ? 2 : 1;
        }
        return CXChildVisit_Continue;
    }, &shape);
    if (invalid || shape.slots > vtable->second.size()) return -1;

    // A base-free class has one primary table.
    // Search only those slots and reject folded methods with ambiguous addresses.
    const auto end = vtable->second.begin() + shape.slots;
    const auto match = std::find(vtable->second.begin(), end, function->second);
    if (match == end || std::find(std::next(match), end, function->second) != end) return -1;
    return static_cast<int>(match - vtable->second.begin());
}

std::string cppFunctionSymbol(CXCursor cursor, CXCursorKind kind, bool mingw, bool base = false) {
    auto symbol = text(clang_Cursor_getMangling(cursor));
    const bool constructor = kind == CXCursor_Constructor;
    const bool destructor = kind == CXCursor_Destructor;
    if ((!mingw && !destructor) || (mingw && !constructor && !destructor)) return symbol;
    const auto complete = [&](std::string_view name) {
        if (!mingw) return name.rfind("??1", 0) == 0;
        return cAttachItaniumSymbol(name) && (destructor ?
            name.size() >= 4 && name.substr(name.size() - 4) == (base ? "D2Ev" : "D1Ev") :
            name.find(base ? "C2E" : "C1E", 2) != std::string_view::npos);
    };
    if (complete(symbol)) return symbol;
    auto* names = clang_Cursor_getCXXManglings(cursor);
    if (!names) return mingw ? std::string{} : symbol;
    if (mingw) symbol.clear();
    for (unsigned i = 0; i < names->Count; ++i) {
        const char* name = clang_getCString(names->Strings[i]);
        if (name && complete(name)) {
            symbol = name;
            break;
        }
    }
    clang_disposeStringSet(names);
    return symbol;
}

CXChildVisitResult visitCppSymbol(CXCursor cursor, CXCursorKind kind, ParseResult& output,
                                 const std::string& symbol, bool baseSymbol) {
    if (!(output.mingw ? cAttachItaniumSymbol(symbol) : cAttachMicrosoftSymbol(symbol))) return CXChildVisit_Continue;
    if (output.listCppExports && output.listCppExports->count(symbol)) {
        auto name = qualifiedName(cursor, text(clang_getCursorDisplayName(cursor)));
        if (baseSymbol) name += " [base]";
        output.cppDeclarations.emplace(symbol, std::move(name));
    }
    const auto [begin, end] = output.cppAliases.equal_range(symbol);
    if (begin == end) return CXChildVisit_Continue;
    const bool constructor = kind == CXCursor_Constructor;
    const bool destructor = kind == CXCursor_Destructor;
    const bool method = kind == CXCursor_CXXMethod || kind == CXCursor_ConversionFunction;
    const bool member = constructor || destructor || (method && !clang_CXXMethod_isStatic(cursor));
    const auto owner = clang_getCursorSemanticParent(cursor);
    const auto type = clang_getCursorType(cursor);
    const auto count = clang_Cursor_getNumArguments(cursor);
    const auto convention = clang_getFunctionTypeCallingConv(type);
    const bool vectorcall = convention == CXCallingConv_X86VectorCall;
    const bool sysv = output.mingw && convention == CXCallingConv_X86_64SysV;
    const bool variadic = clang_Cursor_isVariadic(cursor);
    for (auto entry = begin; entry != end; ++entry) {
        const auto& name = entry->second;
        auto& selected = output.functions.at(name);
        auto reject = [&](const std::string& reason) {
            output.error = name + ": " + reason + declarationLocation(cursor);
            return CXChildVisit_Break;
        };
        if (clang_getCursorLinkage(cursor) != CXLinkage_External || type.kind != CXType_FunctionProto ||
            (!sysv && !vectorcall && convention != CXCallingConv_C && convention != CXCallingConv_Win64) ||
            count < 0 || count + member > cAttachMaxCallArgs)
            return reject("expected an external C++ signature using the Windows x64 convention");
        if (output.mingw && vectorcall)
            return reject("MinGW C++ imports use the default Windows x64 convention");
        if (variadic && (vectorcall || count == 0))
            return reject("variadic C++ functions need a fixed parameter and the default convention");
        if ((method || constructor || destructor) && clang_getCXXAccessSpecifier(cursor) != CX_CXXPublic)
            return reject("expected a public C++ member");
        const auto thisAdjustment = output.cppThis.find(name);
        const auto memberPointer = output.cppMembers.find(name);
        const bool explicitValues = output.cppValues.count(name);
        if (sysv && (member || (variadic && count == 0) || explicitValues || selected.virtualSlot != -1 ||
                     output.cppCaptures.count(name) ||
                     clang_getCursorExceptionSpecificationType(cursor) != CXCursor_ExceptionSpecificationKind_BasicNoexcept))
            return reject("sysv_abi requires a noexcept free or static function");
        const bool virtualDestructor = destructor && selected.virtualSlot != -1;
        const bool deletingDestructor = output.cppDeletingDestructors.count(name);
        if (deletingDestructor && (!virtualDestructor || selected.virtualSlot < 0))
            return reject("--cpp-delete requires a virtual destructor with an explicit deleting slot");
        const bool baseStructor = output.cppBaseStructors.count(name);
        if (output.mingw && baseSymbol != baseStructor)
            return reject(baseSymbol ? "base-object symbols require --cpp-base" : "--cpp-base requires a C2 or D2 export");
        if (baseStructor && ((!constructor && !destructor) || selected.virtualSlot != -1 ||
                             vectorcall || variadic || thisAdjustment != output.cppThis.end()))
            return reject("--cpp-base needs a directly imported fixed-signature constructor or destructor");
        bool completeConstructor = false;
        bool baseConstructorFlag = false;
        bool baseVttArgument = false;
        const auto adjustment = thisAdjustment == output.cppThis.end() ?
            CAttachThisAdjustment{} : *cAttachParseThis(thisAdjustment->second);
        if ((output.mingw && adjustment.vbptr >= 0) || (!output.mingw && adjustment.vtable))
            return reject("receiver adjustment uses the wrong C++ ABI");
        if (memberPointer != output.cppMembers.end() &&
            (output.mingw != (memberPointer->second == "itanium")))
            return reject("member pointer representation uses the wrong C++ ABI");
        if (thisAdjustment != output.cppThis.end() && (!member || constructor))
            return reject("--cpp-this requires an instance method or destructor");
        if (memberPointer != output.cppMembers.end() &&
            (!method || !member ||
             selected.virtualSlot != -1 || thisAdjustment != output.cppThis.end()))
            return reject("--cpp-member requires an instance method and no separate receiver adjustment");
        if (selected.virtualSlot != -1 && ((!method && !destructor) || !clang_CXXMethod_isVirtual(cursor)))
            return reject("--cpp-virtual requires a virtual C++ method or destructor declaration");
        if (virtualDestructor && (selected.virtualSlot == -2 || vectorcall))
            return reject("a virtual destructor requires an explicit vtable slot and the default convention");
        if (selected.virtualSlot != -1 && (!virtualDestructor || (output.mingw && !deletingDestructor))) {
            const auto inferred = output.cppPE ? findCppVirtualSlot(*output.cppPE, owner, symbol, output.mingw) : -1;
            if (selected.virtualSlot == -2) {
                if (inferred < 0) return reject("could not verify the vtable slot; use ALIAS=SLOT:EXPORT");
                selected.virtualSlot = inferred;
            } else if (inferred >= 0 && inferred != selected.virtualSlot) {
                return reject("vtable slot differs from the DLL export table");
            }
        }
        if (selected.virtualSlot < 0 && memberPointer == output.cppMembers.end() && method &&
            clang_CXXMethod_isVirtual(cursor) && clang_CXXMethod_isPureVirtual(cursor))
            return reject("a pure virtual method requires --cpp-virtual and its vtable slot");
        if (constructor || destructor) {
            const auto definition = clang_getCursorDefinition(owner);
            if (clang_Cursor_isNull(definition) || (constructor && !baseStructor && clang_CXXRecord_isAbstract(definition)))
                return reject("expected a complete object type");
            if (hasVirtualBase(definition)) {
                if (output.mingw) {
                    baseVttArgument = baseStructor;
                } else {
                    if (destructor && !virtualDestructor && !baseStructor)
                        return reject("destruction of virtual bases requires the complete virtual destructor slot");
                    if (constructor && (vectorcall || variadic))
                        return reject("construction of virtual bases requires a fixed default-convention signature");
                    completeConstructor = constructor && !baseStructor;
                    baseConstructorFlag = constructor && baseStructor;
                }
            }
            if (!output.mingw && ((constructor && symbol.rfind("??0", 0) != 0) ||
                (destructor && symbol.rfind("??1", 0) != 0)))
                return reject("expected a complete constructor or non-deleting destructor");
            if (constructor && !baseStructor) {
                const auto ownerType = clang_getCursorType(definition);
                selected.objectSize = clang_Type_getSizeOf(ownerType);
                selected.objectAlignment = clang_Type_getAlignOf(ownerType);
                if (selected.objectSize <= 0 || selected.objectAlignment <= 0)
                    return reject("could not determine the complete C++ object layout");
            }
        }
        std::map<std::string, std::string> layouts;
        const auto resultType = clang_getCursorResultType(cursor);
        bool objectStorage = false;
        const auto encode = [&](CXType value, bool result) {
            if (sysv) {
                if (auto named = namedPointerType(value, layouts, &output.pointerTypes); !named.empty()) return named;
                if (auto scalar = abiType(value, result); !scalar.empty()) return scalar;
                return abiRecord(value, layouts, false, &output.pointerTypes, &output.cppRecordAliases);
            }
            if (vectorcall)
                if (auto simd = vectorcallType(value, result, layouts); !simd.empty()) return simd;
            if (!vectorcall && !member && !variadic) {
                const auto vector = vectorName(value);
                if (cAttachVectorBytes(vector) == 16 && addVectorLayout(vector, layouts)) {
                    // Default Win64 passes a copy of the argument by address and returns the vector in XMM0.
                    output.defaultSimd = true;
                    return std::string(result ? "vec:" : "record:") + vector;
                }
            }
            const bool cowString = output.mingw && explicitValues && isGnuCowString(value);
            const bool scalarClass = !vectorcall && !cowString && isSmallConstructorOnlyClass(value);
            if (scalarClass && (!result || output.mingw))
                return abiRecord(value, layouts, false, &output.pointerTypes, &output.cppRecordAliases, true);
            if (explicitValues && clang_getCanonicalType(value).kind == CXType_Record && !clang_isPODType(value)) {
                const auto bytes = clang_Type_getSizeOf(value);
                const auto alignment = clang_Type_getAlignOf(value);
                if (bytes <= 0 || alignment <= 0 || alignment > (1 << 20)) return std::string{};
                if (bytes == 1 || bytes == 2 || bytes == 4 || bytes == 8) {
                    // A small non-POD value can still travel in a register.
                    // Inspect the special members that affect the call ABI.
                    if (!scalarClass && !hasIndirectSpecialMember(value) && !cowString) return std::string{};
                    if (output.mingw) output.gnuExtras = true;
                    else output.msvcExtras = true;
                }
                objectStorage = true;
                if (result) {
                    selected.resultObjectSize = bytes;
                    selected.resultObjectAlignment = alignment;
                }
                return std::string("obj:") + std::to_string(alignment);
            }
            if (vectorcall && clang_getCanonicalType(value).kind == CXType_Record) return std::string{};
            if (output.cppArrays && !vectorcall) {
                if (auto array = cppArrayType(value); !array.empty()) {
                    output.marshalledArray = true;
                    return array;
                }
            }
            return cppValueType(value, result, layouts, output);
        };
        if (output.cppCaptures.count(name)) {
            if (member || vectorcall || variadic || count != 1 || abiType(resultType, true) != "i32")
                return reject("--cpp-capture requires int call(const std::function<int(int)>&)");
            const auto ref = clang_getCanonicalType(clang_getArgType(type, 0));
            const auto fun = clang_getCanonicalType(clang_getPointeeType(ref));
            const auto primary = clang_getSpecializedCursorTemplate(clang_getTypeDeclaration(fun));
            const auto owner = clang_getCursorSemanticParent(primary);
            const auto fn = clang_Type_getTemplateArgumentAsType(fun, 0);
            const auto width = output.mingw ? 32 : 64;
            if (ref.kind != CXType_LValueReference || !clang_isConstQualifiedType(fun) ||
                text(clang_getCursorSpelling(primary)) != "function" ||
                text(clang_getCursorSpelling(owner)) != "std" ||
                clang_getCursorKind(clang_getCursorSemanticParent(owner)) != CXCursor_TranslationUnit ||
                clang_Type_getSizeOf(fun) != width || clang_getNumArgTypes(fn) != 1 ||
                abiType(clang_getResultType(fn), true) != "i32" ||
                abiType(clang_getArgType(fn, 0), false) != "i32")
                return reject("unsupported C++ std::function signature or layout for --cpp-capture");
            const auto record = std::string(output.mingw ? "gnucppfn " : "cppfn ") +
                name + " " + selected.symbol + " i32 capture32:" + output.cppCaptures.at(name);
            if (!selected.record.empty() && selected.record != record) return reject("ambiguous declarations");
            selected.record = record;
            return CXChildVisit_Continue;
        }
        const auto result = constructor || destructor ? "void" : encode(resultType, true);
        if (result.empty()) return reject("unsupported C++ result " + text(clang_getTypeSpelling(resultType)));
        const bool objectResult = result.rfind("obj:", 0) == 0;
        const auto tag = selected.virtualSlot >= 0 ? "virtual " : member ? "method " : "fn ";
        auto record = std::string(sysv ? "gnusysv" : output.mingw ? "gnucpp" : vectorcall ? "cppvc" : "cpp") + tag + name + " " + selected.symbol;
        if (selected.virtualSlot >= 0) record += " " + std::to_string(selected.virtualSlot);
        record += objectResult ? " void" : " " + result;
        if (thisAdjustment != output.cppThis.end()) record += " this:" + thisAdjustment->second;
        if (memberPointer != output.cppMembers.end()) record += " pmf:" + memberPointer->second;
        if (completeConstructor) record += " complete-ctor";
        if (baseConstructorFlag) record += " base-ctor";
        if (deletingDestructor) record += " deleting-dtor";
        else if (virtualDestructor && !output.mingw) record += " virtual-dtor";
        if (output.mingw && member && objectResult) record += " gnu-result";
        if (member) record += " ptr";
        if (baseVttArgument) record += " ptr";
        if (memberPointer != output.cppMembers.end()) record += " ptr";
        if (objectResult) record += " " + result;
        for (int i = 0; i < count; ++i) {
            const auto arg = clang_getArgType(type, i);
            const auto encoded = encode(arg, false);
            if (encoded.empty()) return reject("unsupported C++ parameter " + std::to_string(i + 1) +
                                                " of type " + text(clang_getTypeSpelling(arg)));
            record += " " + encoded;
        }
        if (!output.cppTemporaries.empty() && !vectorcall && !variadic && !virtualDestructor &&
            !baseConstructorFlag && !completeConstructor && selected.virtualSlot < 0 &&
            thisAdjustment == output.cppThis.end() && memberPointer == output.cppMembers.end()) {
            const auto recordType = [&](CXType type) {
                const auto canonical = clang_getCanonicalType(type);
                return canonical.kind == CXType_Record ?
                    text(clang_getCursorUSR(clang_getTypeDeclaration(canonical))) : std::string{};
            };
            if (constructor && count == 1) {
                const bool copyCtor = clang_CXXConstructor_isCopyConstructor(cursor);
                const bool moveCtor = clang_CXXConstructor_isMoveConstructor(cursor);
                const auto from = clang_getArgType(type, 0);
                const auto referenced = clang_getCanonicalType(clang_getPointeeType(from));
                if (moveCtor || (copyCtor && clang_isConstQualifiedType(referenced))) {
                    selected.temporaryRole = moveCtor ? TemporaryRole::Move : TemporaryRole::Copy;
                    selected.temporaryType = recordType(referenced);
                }
            } else if (destructor && count == 0) {
                selected.temporaryRole = TemporaryRole::Destroy;
                selected.temporaryType = recordType(clang_getCursorType(owner));
            } else if (!member && objectResult && count == 0) {
                selected.temporaryRole = TemporaryRole::Factory;
                selected.temporaryType = recordType(resultType);
            } else if (!member && result == "i32" && count == 1 && objectStorage && !objectResult) {
                selected.temporaryRole = TemporaryRole::Consume;
                selected.temporaryType = recordType(clang_getArgType(type, 0));
            }
        }
        const int extra = static_cast<int>(objectResult) + (memberPointer != output.cppMembers.end()) +
            static_cast<int>(completeConstructor || baseConstructorFlag || (virtualDestructor && !output.mingw)) +
            static_cast<int>(baseVttArgument);
        if (count + member + extra > cAttachMaxCallArgs) return reject("too many C++ ABI parameters");
        if (explicitValues && !objectStorage) return reject("--cpp-value found no supported nontrivial by-value object");
        if (variadic) record += " ...";
        if (memberPointer != output.cppMembers.end() && (vectorcall || variadic)) {
            if (output.mingw) output.gnuExtras = true;
            else output.msvcExtras = true;
        }
        output.combinedCpp |= (vectorcall && objectStorage) ||
            (memberPointer != output.cppMembers.end() && objectResult);
        output.gnuObjects |= output.mingw && (objectStorage || adjustment.vtable ||
            memberPointer != output.cppMembers.end());
        output.cppObjects |= completeConstructor || baseConstructorFlag || virtualDestructor || objectStorage ||
            thisAdjustment != output.cppThis.end() || memberPointer != output.cppMembers.end();
        if (sysv) {
            output.sysvCalls = true;
            output.sysvRecords |= record.find(" record:") != std::string::npos;
            output.sysvExtensions |= variadic || record.find(" fnref:") != std::string::npos;
        }
        if (!selected.record.empty() && selected.record != record) return reject("conflicting C++ declarations");
        selected.record = std::move(record);
        selected.layouts = std::move(layouts);
    }
    return CXChildVisit_Continue;
}

CXChildVisitResult visitCppFunction(CXCursor cursor, CXCursorKind kind, ParseResult& output) {
    const auto symbol = cppFunctionSymbol(cursor, kind, output.mingw);
    const auto status = visitCppSymbol(cursor, kind, output, symbol, false);
    if (status == CXChildVisit_Break || !output.mingw ||
        (!output.listBaseStructors && output.cppBaseStructors.empty()) ||
        (kind != CXCursor_Constructor && kind != CXCursor_Destructor)) return status;
    return visitCppSymbol(cursor, kind, output, cppFunctionSymbol(cursor, kind, true, true), true);
}

// Prefer an offset reported by the compiler that produced the DLL. A
// directly owned vbptr wins over an embedded one in a nonvirtual base.
void readMsvcVbptrLayouts(const std::filesystem::path& path, ParseResult& result) {
    std::ifstream stream(path);
    if (!stream) throw std::runtime_error("cannot open MSVC class layout report");
    std::string line, name;
    int size = 0, depth = INT_MAX;
    std::set<int> offsets;
    const auto finish = [&] {
        if (!name.empty() && !offsets.empty()) {
            auto& known = result.msvcVbptrLayouts[{name, size}];
            known.insert(offsets.begin(), offsets.end());
        }
        name.clear();
        offsets.clear();
        depth = INT_MAX;
    };
    while (std::getline(stream, line)) {
        if (line.rfind("class ", 0) == 0 || line.rfind("struct ", 0) == 0) {
            finish();
            const auto start = line.find(' ') + 1;
            const auto marker = line.find("\tsize(", start);
            const auto end = line.find(')', marker);
            if (marker == std::string::npos || end == std::string::npos) continue;
            std::int32_t bytes;
            if (!cAttachParseInt(std::string_view(line).substr(marker + 6, end - marker - 6), bytes) || bytes < 8)
                continue;
            name = line.substr(start, marker - start);
            size = bytes;
            continue;
        }
        if (name.empty()) continue;
        if (line.empty() || line.find("(virtual base ") != std::string::npos) {
            finish();
            continue;
        }
        const auto vbptr = line.find("{vbptr}");
        const auto column = line.find('\t');
        if (vbptr == std::string::npos || column == std::string::npos || column >= vbptr) continue;
        const auto first = line.find_first_not_of(" ");
        std::int32_t offset;
        if (first >= column || !cAttachParseInt(std::string_view(line).substr(first, column - first), offset) ||
            offset < 0 || offset > size - 8) continue;
        const auto nested = static_cast<int>(std::count(line.begin() + column, line.begin() + vbptr, '|'));
        if (nested < depth) offsets.clear();
        if (nested <= depth) offsets.insert(offset);
        depth = std::min(depth, nested);
    }
    finish();
    if (stream.bad() || result.msvcVbptrLayouts.empty())
        throw std::runtime_error("no vbptr layouts found in MSVC class layout report");
}

// For a class with no vfptr and only plain, nonempty nonvirtual bases,
// the Microsoft layout inserts its own vbptr after those bases.
int inferSimpleMicrosoftVbptr(CXCursor definition) {
    struct Layout {
        long long end = 0;
        bool virtualBase = false;
    } layout;
    const bool unsupported = clang_visitChildren(definition, [](CXCursor child, CXCursor, CXClientData data) {
        auto& layout = *static_cast<Layout*>(data);
        const auto kind = clang_getCursorKind(child);
        if ((kind == CXCursor_CXXMethod || kind == CXCursor_Destructor ||
             kind == CXCursor_ConversionFunction) && clang_CXXMethod_isVirtual(child))
            return CXChildVisit_Break;
        if (kind != CXCursor_CXXBaseSpecifier) return CXChildVisit_Continue;
        if (clang_isVirtualBase(child)) {
            layout.virtualBase = true;
            return CXChildVisit_Continue;
        }
        const auto type = clang_getCanonicalType(clang_getCursorType(child));
        const auto size = clang_Type_getSizeOf(type);
        const auto base = clang_getCursorDefinition(clang_getTypeDeclaration(type));
        bool hasField = false;
        const bool complex = clang_visitChildren(base, [](CXCursor member, CXCursor, CXClientData data) {
            const auto kind = clang_getCursorKind(member);
            if (kind == CXCursor_CXXBaseSpecifier) return CXChildVisit_Break;
            if (kind == CXCursor_FieldDecl && !clang_Cursor_isBitField(member) &&
                !abiType(clang_getCursorType(member), false).empty())
                *static_cast<bool*>(data) = true;
            return CXChildVisit_Continue;
        }, &hasField);
        // Whole pointer-sized base objects with no stronger alignment leave
        // this offset invariant even when the enclosing class is packed.
        if (!clang_isPODType(type) || size < 8 || size % 8 || clang_Type_getAlignOf(type) > 8 ||
            !hasField || complex)
            return CXChildVisit_Break;
        layout.end += size;
        return CXChildVisit_Continue;
    }, &layout);
    if (unsupported || !layout.virtualBase || layout.end > INT32_MAX - 8) return -1;
    return static_cast<int>(layout.end);
}

CXChildVisitResult visitDataMemberAlias(CXCursor cursor, ParseResult& output) {
    if (output.cppData.empty()) return CXChildVisit_Continue;
    auto name = text(clang_getCursorSpelling(cursor));
    for (auto scope = clang_getCursorSemanticParent(cursor);
         !clang_Cursor_isNull(scope) && clang_getCursorKind(scope) != CXCursor_TranslationUnit;
         scope = clang_getCursorSemanticParent(scope)) {
        const auto prefix = text(clang_getCursorSpelling(scope));
        if (!prefix.empty()) name = prefix + "::" + name;
    }
    for (auto& [alias, entry] : output.cppData) {
        if (entry.namedField || entry.declaration != name) continue;
        const auto reject = [&](const std::string& message) {
            output.error = alias + ": " + message + declarationLocation(cursor);
            return CXChildVisit_Break;
        };
        const auto type = clang_getCanonicalType(clang_getCursorType(cursor));
        if (type.kind != CXType_MemberPointer) return reject("expected a C++ data member pointer alias");
        const auto field = clang_getCanonicalType(clang_getPointeeType(type));
        if (entry.borrowedObject && (field.kind != CXType_Record || clang_isPODType(field) ||
                                     clang_isConstQualifiedType(field) || clang_Type_getSizeOf(field) <= 0))
            return reject("--cpp-data-object requires a complete mutable nontrivial class field");
        auto encoding = entry.borrowedObject ? std::string("borrowed") : abiType(field, true);
        if (encoding.empty()) {
            encoding = abiRecord(field, entry.layouts, false, &output.pointerTypes);
            if (field.kind == CXType_ConstantArray) {
                const auto element = clang_getCanonicalType(clang_getArrayElementType(field));
                const auto bytes = clang_Type_getSizeOf(field);
                if (!abiType(element, true).empty() && bytes > 0 && bytes <= cAttachMaxRecordSize) {
                    encoding = "arraybytes:" + std::to_string(bytes);
                    entry.readOnly = clang_isConstQualifiedType(element);
                }
            }
            if (!encoding.empty()) {
                if (output.mingw) output.gnuExtras = true;
                else output.msvcExtras = true;
            }
        }
        if (encoding.empty() || encoding == "void")
            return reject("unsupported C++ data member type");
        const auto width = clang_Type_getSizeOf(type);
        const auto owner = clang_getTypeDeclaration(clang_Type_getClassType(type));
        const auto definition = clang_getCursorDefinition(owner);
        if (clang_Cursor_isNull(definition))
            return reject("expected a complete C++ data member pointer owner");
        std::string mode;
        if (output.mingw && width == 8 && entry.vbptr < 0) {
            mode = "itanium";
        } else if (!output.mingw && width == 4 && entry.vbptr < 0) {
            mode = "ms-offset";
        } else if (!output.mingw && width == 8) {
            if (entry.vbptr < 0 && !output.msvcVbptrLayouts.empty()) {
                const auto ownerName = qualifiedName(definition, text(clang_getCursorSpelling(definition)));
                const auto size = clang_Type_getSizeOf(clang_getCursorType(definition));
                if (size <= INT_MAX) {
                    const auto known = output.msvcVbptrLayouts.find({ownerName, static_cast<int>(size)});
                    if (known != output.msvcVbptrLayouts.end() && known->second.size() == 1)
                        entry.vbptr = *known->second.begin();
                }
            }
            if (entry.vbptr < 0) entry.vbptr = inferSimpleMicrosoftVbptr(definition);
            if (entry.vbptr < 0 || entry.vbptr % 8 != 0 ||
                entry.vbptr + 8 > clang_Type_getSizeOf(clang_getCursorType(definition)))
                return reject("MSVC virtual data member pointer requires TYPEDEF@VBPTR byte offset");
            mode = "ms-virtual:" + std::to_string(entry.vbptr);
            output.msvcExtras = true;
        } else if (!output.mingw && width == 12 && entry.vbptr < 0) {
            mode = "ms-general";
            output.msvcExtras = true;
        } else {
            return reject("unsupported C++ data member pointer representation");
        }
        entry.readOnly = entry.readOnly || entry.borrowedObject || clang_isConstQualifiedType(field);
        const char* access = entry.readOnly ? "ro" : "rw";
        entry.record = "cppdata " + alias + " " + mode + " " + encoding + " " + access;
    }
    return CXChildVisit_Continue;
}

CXChildVisitResult visitNamedField(CXCursor cursor, ParseResult& output) {
    if (output.cppData.empty()) return CXChildVisit_Continue;
    const auto name = qualifiedName(cursor, text(clang_getCursorSpelling(cursor)));
    for (auto& [alias, entry] : output.cppData) {
        if (!entry.namedField || entry.declaration != name) continue;
        auto reject = [&](const std::string& reason) {
            output.error = alias + ": " + reason + declarationLocation(cursor);
            return CXChildVisit_Break;
        };
        const auto offset = clang_Cursor_getOffsetOfField(cursor);
        if (clang_getCXXAccessSpecifier(cursor) != CX_CXXPublic || clang_Cursor_isBitField(cursor) ||
            offset < 0 || offset % 8 || offset / 8 > 999999999)
            return reject("expected a public, byte-aligned C++ field");
        const auto type = clang_getCanonicalType(clang_getCursorType(cursor));
        auto encoding = abiType(type, true);
        if (encoding.empty()) encoding = abiRecord(type, entry.layouts, false, &output.pointerTypes,
                                                    &output.cppRecordAliases, false, &output.extendedLayouts);
        if (encoding.empty() || encoding == "void")
            return reject("expected a supported scalar or POD field");
        const char* access = clang_isConstQualifiedType(type) ? "ro" : "rw";
        entry.record = "cppdata " + alias + " fixed:" + std::to_string(offset / 8) + " " + encoding + " " + access;
    }
    return CXChildVisit_Continue;
}

CXChildVisitResult visitTypedRecord(CXCursor cursor, CXCursor, CXClientData data) {
    auto& output = *static_cast<ParseResult*>(data);
    const auto kind = clang_getCursorKind(cursor);
    if (kind == CXCursor_LinkageSpec || kind == CXCursor_Namespace || kind == CXCursor_UnexposedDecl)
        return CXChildVisit_Recurse;
    if ((kind != CXCursor_StructDecl && kind != CXCursor_UnionDecl) || !clang_isCursorDefinition(cursor))
        return CXChildVisit_Continue;
    const auto name = text(clang_getCursorSpelling(cursor));
    if (!output.typedRecords.count(name)) return CXChildVisit_Continue;
    if (abiRecord(clang_getCursorType(cursor), output.pointerLayouts, false, &output.pointerTypes,
                  nullptr, false, nullptr, &output.typedRecords).empty()) {
        output.error = "unsupported C record " + name + declarationLocation(cursor);
        return CXChildVisit_Break;
    }
    return CXChildVisit_Continue;
}

CXChildVisitResult visit(CXCursor cursor, CXCursor parent, CXClientData data) {
    auto& output = *static_cast<ParseResult*>(data);
    const auto kind = clang_getCursorKind(cursor);
    if (kind == CXCursor_LinkageSpec || kind == CXCursor_UnexposedDecl || kind == CXCursor_Namespace ||
        kind == CXCursor_EnumDecl || ((!output.cppAliases.empty() || output.listCppExports ||
        !output.cppData.empty() || !output.variables.empty()) &&
        (kind == CXCursor_StructDecl || kind == CXCursor_ClassDecl || kind == CXCursor_UnionDecl)))
        return CXChildVisit_Recurse;
    if ((!output.cppAliases.empty() || output.listCppExports) &&
        (kind == CXCursor_FunctionDecl || kind == CXCursor_CXXMethod ||
         kind == CXCursor_Constructor || kind == CXCursor_Destructor || kind == CXCursor_ConversionFunction)) {
        if (visitCppFunction(cursor, kind, output) == CXChildVisit_Break) return CXChildVisit_Break;
    }
    if (kind == CXCursor_FieldDecl) return visitNamedField(cursor, output);
    if (kind == CXCursor_TypedefDecl || kind == CXCursor_TypeAliasDecl) {
        if (visitDataMemberAlias(cursor, output) == CXChildVisit_Break) return CXChildVisit_Break;
        const auto name = text(clang_getCursorSpelling(cursor));
        if (output.pointerTypes.count(name) &&
            namedPointerType(clang_getCursorType(cursor), output.pointerLayouts, &output.pointerTypes).empty()) {
            output.error = "unsupported C function pointer typedef " + name;
            return CXChildVisit_Break;
        }
        return CXChildVisit_Continue;
    }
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
    if (kind == CXCursor_VarDecl && !output.cppLifetimeProbes.empty()) {
        const auto probe = output.cppLifetimeProbes.find(text(clang_getCursorSpelling(cursor)));
        if (probe != output.cppLifetimeProbes.end()) {
            struct LifetimeReference {
                CXCursorKind kind;
                CXCursor cursor;
            } reference{probe->second, clang_getNullCursor()};
            clang_visitChildren(cursor, [](CXCursor child, CXCursor, CXClientData data) {
                auto& selected = *static_cast<LifetimeReference*>(data);
                const auto declaration = clang_getCursorReferenced(child);
                if (clang_getCursorKind(declaration) != selected.kind)
                    return CXChildVisit_Recurse;
                if (selected.kind == CXCursor_Constructor && !clang_CXXConstructor_isCopyConstructor(declaration))
                    return CXChildVisit_Recurse;
                selected.cursor = declaration;
                return CXChildVisit_Break;
            }, &reference);
            if (!clang_Cursor_isNull(reference.cursor))
                return visitCppFunction(reference.cursor, reference.kind, output);
            return CXChildVisit_Continue;
        }
    }
    if (kind == CXCursor_VarDecl && !output.cppTemplateProbes.empty() &&
        output.cppTemplateProbes.count(text(clang_getCursorSpelling(cursor)))) {
        auto function = clang_getNullCursor();
        clang_visitChildren(cursor, [](CXCursor child, CXCursor, CXClientData data) {
            if (clang_getCursorKind(child) != CXCursor_DeclRefExpr) return CXChildVisit_Recurse;
            const auto reference = clang_getCursorReferenced(child);
            const auto kind = clang_getCursorKind(reference);
            if (kind != CXCursor_FunctionDecl && kind != CXCursor_CXXMethod) return CXChildVisit_Continue;
            *static_cast<CXCursor*>(data) = reference;
            return CXChildVisit_Break;
        }, &function);
        if (!clang_Cursor_isNull(function))
            return visitCppFunction(function, clang_getCursorKind(function), output);
        return CXChildVisit_Continue;
    }
    if (kind == CXCursor_VarDecl && !output.variables.empty()) {
        if (clang_getCursorLinkage(cursor) != CXLinkage_External) return CXChildVisit_Continue;
        const auto name = text(clang_getCursorSpelling(cursor));
        const auto symbol = text(clang_Cursor_getMangling(cursor));
        const auto type = clang_getCursorType(cursor);
        for (auto& [alias, variable] : output.variables) {
            const bool decorated = output.mingw ? cAttachItaniumSymbol(variable.symbol) :
                                                  cAttachMicrosoftSymbol(variable.symbol);
            if (decorated ? symbol != variable.symbol : (name != alias || symbol != name)) continue;
            const auto encoding = abiType(type, true);
            const bool hasThreadStorage = clang_getCursorTLSKind(cursor) != CXTLS_None;
            if (encoding.empty() || encoding == "void" || hasThreadStorage != variable.threadLocal) {
                output.error = alias + ": unsupported exported variable type " + text(clang_getTypeSpelling(type)) +
                               declarationLocation(cursor);
                return CXChildVisit_Break;
            }
            if (!variable.encoding.empty() && variable.encoding != encoding) {
                output.error = alias + ": ambiguous variable declarations" + declarationLocation(cursor);
                return CXChildVisit_Break;
            }
            variable.encoding = encoding;
            variable.writable = (decorated || hasThreadStorage) &&
                !clang_isConstQualifiedType(clang_getCanonicalType(type));
        }
        return CXChildVisit_Continue;
    }
    if (kind != CXCursor_FunctionDecl) return CXChildVisit_Continue;
    const auto name = text(clang_getCursorSpelling(cursor));
    const auto type = clang_getCursorType(cursor);
    const auto convention = clang_getFunctionTypeCallingConv(type);
    const bool vectorcall = convention == CXCallingConv_X86VectorCall;
    const auto linkage = clang_getCursorLinkage(cursor);
    const auto symbol = text(clang_Cursor_getMangling(cursor));
    const bool cVectorcall = vectorcall && cAttachVectorcallSuffix(symbol) == name.size() &&
                            symbol.compare(0, name.size(), name) == 0;
    if (linkage != CXLinkage_External || (symbol != name && !cVectorcall)) return CXChildVisit_Continue;
    auto found = output.functions.find(name);
    if (found == output.functions.end() &&
        (!output.discoverExports || !identifier(name) ||
         (!output.discoverExports->count(name) && !output.discoverExports->count(symbol))))
        return CXChildVisit_Continue;
    if (found == output.functions.end()) {
        if (output.constants.count(name) || output.variables.count(name)) {
            output.error = name + ": conflicts with a selected import";
            return CXChildVisit_Break;
        }
        found = output.functions.emplace(name, FunctionImport{name, ""}).first;
    }
    auto& selected = found->second;
    if (selected.cpp || output.skippedFunctions.count(name)) return CXChildVisit_Continue;
    const bool guarded = output.cppGuards.count(name) != 0;
    auto reject = [&](std::string reason) {
        reason += declarationLocation(cursor);
        if (output.skipUnsupported && !selected.explicitlySelected && !guarded) {
            output.skippedFunctions.emplace(name, std::move(reason));
            return CXChildVisit_Continue;
        }
        output.error = name + ": " + reason;
        return CXChildVisit_Break;
    };

    const auto count = clang_Cursor_getNumArguments(cursor);
    const auto returnType = clang_getCursorResultType(cursor);
    std::map<std::string, std::string> layouts;
    auto returned = vectorcall ? namedPointerType(returnType, layouts, &output.pointerTypes) : "";
    if (returned.empty()) returned = vectorcall ? vectorcallType(returnType, true, layouts) :
        output.allowColor ? win64ResultType(returnType, layouts, output.pointerTypes) : abiType(returnType, true);
    if ((convention != CXCallingConv_C && convention != CXCallingConv_Win64 && !cVectorcall) ||
        type.kind != CXType_FunctionProto || count < 0 || count > cAttachMaxCallArgs)
        return reject("expected an external C-ABI function with a supported prototype");
    const bool variadic = clang_Cursor_isVariadic(cursor);
    if (vectorcall && (!output.allowColor || variadic))
        return reject("__vectorcall requires a fixed Windows x64 signature");
    if (variadic && (!output.allowColor || count == 0))
        return reject("variadic C functions require win-x64 and at least one fixed parameter");
    if (returned.empty())
        return reject("unsupported return type " + text(clang_getTypeSpelling(returnType)));
    if (vectorcall && !selected.explicitlyAliased) {
        const bool namedAlias = output.discoverExports && !output.discoverExports->count(symbol) &&
                                output.discoverExports->count(name);
        selected.symbol = namedAlias ? name : symbol;
    }
    if (!vectorcall && !identifier(selected.symbol) && !cAttachImportOrdinal(selected.symbol))
        return reject("decorated exports require a __vectorcall declaration");
    if (guarded && (vectorcall || variadic || returned != "i32" ||
        clang_getCursorExceptionSpecificationType(cursor) != CXCursor_ExceptionSpecificationKind_BasicNoexcept))
        return reject("--cpp-guard requires an extern C fixed int function declared noexcept");
    std::string record = std::string(guarded ? "cppguard " : vectorcall ? "vcfn " : "fn ") + name +
        " " + selected.symbol + " " + (guarded ? "void" : returned);
    for (int i = 0; i < count; ++i) {
        // libclang can preserve the array spelling here; abiType also handles its decay.
        const auto arg = clang_getArgType(type, i);
        auto encoding = vectorcall ? namedPointerType(arg, layouts, &output.pointerTypes) : "";
        if (!encoding.empty()) encoding.replace(0, 6, "cbref:");
        else encoding = vectorcall ? vectorcallType(arg, false, layouts) :
            output.allowColor ? win64ParameterType(arg, layouts, output.pointerTypes, &output.typedRecords) : abiType(arg, false);
        if (encoding.empty()) {
            return reject("unsupported parameter " + std::to_string(i + 1) +
                          " of type " + text(clang_getTypeSpelling(arg)));
        }
        record += " " + encoding;
    }
    if (variadic) record += " ...";
    if (!selected.record.empty() && selected.record != record) return reject("ambiguous declarations");
    selected.record = std::move(record);
    selected.layouts = std::move(layouts);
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
                 CXUnsavedFile* source = nullptr,
                 const char* probeError = "expected object-like integer macros for unresolved constants") {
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
    if (invalid) throw std::runtime_error(source ? probeError : "header has errors for the selected target");
}

void addCppTemplateProbe(ParseResult& output, std::string declaration) {
    if (declaration.rfind("::", 0) == 0) declaration.erase(0, 2);
    if (declaration.empty() || declaration.back() != '>' || declaration.find('<') == std::string::npos ||
        declaration.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_:<>, *&+-") !=
            std::string::npos)
        throw std::runtime_error("--cpp-template requires a qualified C++ function template specialization");
    output.cppTemplateProbes.emplace("__thava_cattach_template_" + std::to_string(output.cppTemplateProbes.size()),
                                     std::move(declaration));
}

void addCppLifetimeType(ParseResult& output, std::string name) {
    if (name.rfind("::", 0) == 0) name.erase(0, 2);
    if (!qualifiedIdentifier(name))
        throw std::runtime_error("--cpp-lifetime requires a qualified typedef or class name");
    if (std::find(output.cppLifetimeTypes.begin(), output.cppLifetimeTypes.end(), name) != output.cppLifetimeTypes.end())
        throw std::runtime_error("duplicate --cpp-lifetime type " + name);
    output.cppLifetimeTypes.push_back(std::move(name));
}

struct CppArrayProbes {
    const ParseResult& imports;
    std::set<int> extents;
};

CXChildVisitResult collectCppArrays(CXCursor cursor, CXCursor, CXClientData data) {
    const auto kind = clang_getCursorKind(cursor);
    if (kind == CXCursor_Namespace || kind == CXCursor_LinkageSpec ||
        kind == CXCursor_ClassDecl || kind == CXCursor_StructDecl || kind == CXCursor_UnexposedDecl)
        return CXChildVisit_Recurse;
    if (kind != CXCursor_FunctionDecl && kind != CXCursor_CXXMethod && kind != CXCursor_Constructor)
        return CXChildVisit_Continue;
    auto& probes = *static_cast<CppArrayProbes*>(data);
    if (!probes.imports.cppAliases.count(cppFunctionSymbol(cursor, kind, probes.imports.mingw)))
        return CXChildVisit_Continue;
    const auto add = [&](CXType type) {
        if (const auto extent = cppIntArrayExtent(clang_getCanonicalType(type)))
            probes.extents.insert(extent);
    };
    add(clang_getCursorResultType(cursor));
    const auto signature = clang_getCursorType(cursor);
    for (int i = 0; i < clang_getNumArgTypes(signature); ++i) add(clang_getArgType(signature, i));
    return CXChildVisit_Continue;
}

void parseCppHeader(TranslationUnit& tu, const std::string& header, const std::vector<const char*>& options,
                    ParseResult& output) {
    const bool memberLayouts = !output.mingw && std::any_of(output.cppData.begin(), output.cppData.end(),
        [](const auto& item) { return !item.second.namedField; });
    if (!memberLayouts && output.cppTemplateProbes.empty() && output.cppMemberValueLayouts.empty() &&
        output.cppLifetimeTypes.empty() && !output.cppArrays && output.cppCaptures.empty()) {
        parseHeader(tu, header, options);
        return;
    }
    std::ifstream file(header, std::ios::binary);
    if (!file) throw std::runtime_error("could not read " + header);
    std::string contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("could not read " + header);
    // Clang selects the Microsoft representation when the member pointer size is used.
    if (memberLayouts)
        for (const auto& [alias, entry] : output.cppData)
            if (!entry.namedField) contents += "\n\nstatic_assert(sizeof(::" + entry.declaration + ") > 0);\n";
    for (const auto& type : output.cppMemberValueLayouts)
        contents += "\n\nstatic_assert(sizeof(::" + type + ") > 0);\n";
    for (const auto& [probe, declaration] : output.cppTemplateProbes)
        contents += "\n\nstatic auto " + probe + " = &::" + declaration + ";\n";
    for (std::size_t i = 0; i < output.cppLifetimeTypes.size(); ++i) {
        const auto stem = "__thava_lifetime_" + std::to_string(i);
        const auto type = stem + "_type";
        const auto input = stem + "_input";
        const auto copy = stem + "_copy";
        const auto drop = stem + "_drop";
        output.cppLifetimeProbes.emplace(copy, CXCursor_Constructor);
        output.cppLifetimeProbes.emplace(drop, CXCursor_Destructor);
        contents += "\nusing " + type + " = ::" + output.cppLifetimeTypes[i] + ";\n";
        contents += "extern " + type + "* " + input + "();\n";
        contents += "static auto " + copy + " = new " + type + "(*static_cast<const " + type + "*>(" + input + "()));\n";
        contents += "static auto " + drop + " = (" + input + "()->~" + type + "(), 0);\n";
    }
    if (!output.cppCaptures.empty())
        contents += "\nstatic_assert(sizeof(::std::function<int(int)>) > 0);\n";
    CXUnsavedFile source{header.c_str(), contents.c_str(), static_cast<unsigned long>(contents.size())};
    parseHeader(tu, header, options, &source, "could not resolve the requested C++ declarations");
    if (!output.cppArrays) return;

    CppArrayProbes probes{output, {}};
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), collectCppArrays, &probes);
    if (probes.extents.empty()) return;
    for (const auto extent : probes.extents)
        contents += "\nstatic_assert(sizeof(::std::array<int, " + std::to_string(extent) + ">) > 0);\n";

    // Force the selected specializations to have a layout, even when the
    // header only declares functions that take or return the array by value.
    clang_disposeTranslationUnit(tu.unit);
    tu.unit = nullptr;
    source.Contents = contents.c_str();
    source.Length = static_cast<unsigned long>(contents.size());
    parseHeader(tu, header, options, &source, "could not determine the requested C++ array layouts");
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

struct ColorProbes {
    ParseResult channels;
    std::map<std::string, std::string> shapes;
};

CXChildVisitResult visitColorValue(CXCursor cursor, CXCursor parent, CXClientData data) {
    if (clang_getCursorKind(cursor) != CXCursor_VarDecl) return CXChildVisit_Continue;
    auto& probes = *static_cast<ColorProbes*>(data);
    const auto shape = probes.shapes.find(text(clang_getCursorSpelling(cursor)));
    if (shape == probes.shapes.end()) return visitMacroValue(cursor, parent, &probes.channels);
    if (!rgbaColor(clang_getPointeeType(clang_getCanonicalType(clang_getCursorType(cursor))))) {
        probes.channels.error = shape->second + ": expected a four-byte RGBA Color macro";
        return CXChildVisit_Break;
    }
    return CXChildVisit_Continue;
}

void resolveColors(const std::string& header, const std::vector<const char*>& options,
                   std::map<std::string, unsigned long>& colors) {
    if (colors.empty()) return;
    std::ifstream file(header, std::ios::binary);
    if (!file) throw std::runtime_error("could not read " + header);
    std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("could not read " + header);

    ColorProbes probes;
    std::map<std::string, std::string> prefixes;
    for (const auto& [name, unused] : colors) {
        const auto prefix = "__thava_rgba_" + std::to_string(prefixes.size());
        prefixes.emplace(name, prefix);
        const auto shape = prefix + "_shape";
        probes.shapes.emplace(shape, name);
        source += "\n#ifndef " + name + "\n#error color macro not found: " + name + "\n#endif\n";
        source += "static __typeof__((" + name + ")) *" + shape + ";\n";
        for (const auto* field : colorFields) {
            const auto channel = prefix + '_' + field;
            probes.channels.constants.emplace(channel, "");
            source += "static const unsigned char " + channel + " = (" + name + ")." + field + ";\n";
        }
    }
    CXUnsavedFile unsaved{header.c_str(), source.c_str(), static_cast<unsigned long>(source.size())};
    TranslationUnit tu;
    parseHeader(tu, header, options, &unsaved);
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visitColorValue, &probes);
    if (!probes.channels.error.empty()) throw std::runtime_error(probes.channels.error);
    for (auto& [name, value] : colors) {
        const auto& prefix = prefixes.at(name);
        unsigned shift = 0;
        for (const auto* field : colorFields) {
            const auto& channel = probes.channels.constants.at(prefix + '_' + field);
            if (channel.empty()) throw std::runtime_error("could not evaluate Color macro " + name);
            value |= std::stoul(channel) << shift;
            shift += 8;
        }
    }
}

void generate(int argc, char** argv) {
    if (argc < 6)
        throw std::runtime_error("usage: cattach-meta TARGET HEADER DLL OUTPUT.thdmeta [--mingw] [FUNCTION[=EXPORT]...] [--all-exports [--skip-unsupported]] [--constant NAME]... [--variable NAME[=EXPORT]]... [--tls-variable NAME[=EXPORT]]... [--record-alias QUALIFIED_TYPE=ALIAS]... [--cpp-template QUALIFIED_FUNCTION<TYPE>]... [--function-type TYPEDEF]... [--record STRUCT]... [--cpp-virtual ALIAS=[SLOT:]EXPORT]... [--cpp-this ALIAS=ADJUSTMENT]... [--cpp-member ALIAS=MODEL]... [--cpp-delete ALIAS]... [--cpp-base ALIAS]... [--cpp-member-value TYPEDEF]... [--cpp-lifetime TYPE]... [--cpp-array] [--cpp-capture CALL=RTTI_EXPORT] [--cpp-observe THROW=RTTI_EXPORT,WHAT] [--cpp-temporary CALL=FACTORY,COPY,MOVE,DESTROY] [--cpp-temporary-move CALL=FACTORY,COPY,MOVE,DESTROY] [--cpp-data ALIAS=TYPEDEF[@VBPTR]] [--msvc-layout FILE]... [--cpp-field ALIAS=CLASS::FIELD]... [--cpp-data-object ALIAS=TYPEDEF[@VBPTR]]... [--cpp-value ALIAS]... [--cpp-guard DECLARATION]... [--color NAME]... [-- CLANG_FLAGS...]");
    const std::string target = argv[1];
    const std::string header = argv[2];
    const std::filesystem::path dllPath = argv[3];
    const bool verifyDll = dllPath.has_parent_path() || std::filesystem::exists(dllPath);
    const std::string dll = dllPath.filename().string();
    const std::filesystem::path output = argv[4];
    const bool mingw = argc > 5 && std::string_view(argv[5]) == "--mingw";
    if (mingw && target != "win-x64") throw std::runtime_error("--mingw requires win-x64");
    const std::string triple = mingw ? "x86_64-w64-windows-gnu" :
        target == "win-x64" ? "x86_64-pc-windows-msvc" : "aarch64-pc-windows-msvc";
    if (target != "win-x64" && target != "win-arm64") throw std::runtime_error("unsupported target " + target);
    if (dll.size() <= 4 || dll.substr(dll.size() - 4) != ".dll" ||
        dll.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-+") != std::string::npos)
        throw std::runtime_error("expected a DLL basename ending in .dll");
    if (output.extension() != ".thdmeta") throw std::runtime_error("output must end in .thdmeta");
    if (std::filesystem::exists(output)) throw std::runtime_error("output already exists");

    ParseResult result;
    result.allowColor = target == "win-x64";
    std::map<std::string, unsigned long> colors;
    bool allExports = false;
    bool privateCatch = false;
    std::filesystem::path privateSymbols;
    result.mingw = mingw;
    int i = mingw ? 6 : 5;
    for (; i < argc && std::string(argv[i]) != "--"; ++i) {
        if (std::string_view(argv[i]) == "--record") {
            if (target != "win-x64" || i + 1 >= argc || !identifier(argv[i + 1]) ||
                !result.typedRecords.insert(argv[++i]).second)
                throw std::runtime_error("--record requires a unique Win64 C struct or union tag");
            continue;
        }
        if (std::string_view(argv[i]) == "--msvc-layout") {
            if (mingw || target != "win-x64" || !result.msvcVbptrLayouts.empty() || i + 1 >= argc ||
                std::string_view(argv[i + 1]).rfind("--", 0) == 0)
                throw std::runtime_error("--msvc-layout requires one MSVC x64 class layout report");
            readMsvcVbptrLayouts(argv[++i], result);
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-private-eh-symbols") {
            if (!mingw || !verifyDll || !privateSymbols.empty() || i + 1 >= argc ||
                std::string_view(argv[i + 1]).rfind("--", 0) == 0)
                throw std::runtime_error("--cpp-private-eh-symbols requires --mingw and an unstripped DLL path");
            privateSymbols = argv[++i];
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-private-eh") {
            if (!mingw || !verifyDll || privateCatch)
                throw std::runtime_error("--cpp-private-eh requires --mingw and a local unstripped DLL");
            privateCatch = true;
            continue;
        }
        if (std::string(argv[i]) == "--all-exports") {
            if (allExports) throw std::runtime_error("duplicate --all-exports option");
            allExports = true;
            continue;
        }
        if (std::string(argv[i]) == "--skip-unsupported") {
            if (result.skipUnsupported) throw std::runtime_error("duplicate --skip-unsupported option");
            result.skipUnsupported = true;
            continue;
        }
        const std::string_view optionName = argv[i];
        if (optionName == "--cpp-array") {
            if (!result.allowColor || result.cppArrays)
                throw std::runtime_error("--cpp-array is a Windows x64 option and may only be specified once");
            result.cppArrays = true;
            continue;
        }
        if (optionName == "--cpp-observe") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-observe requires THROW=RTTI_EXPORT,WHAT on Windows x64");
            const std::string value = argv[i];
            const auto equals = value.find('=');
            const auto comma = value.find(',', equals);
            if (equals == std::string::npos || comma == std::string::npos)
                throw std::runtime_error("expected THROW=RTTI_EXPORT,WHAT");
            const auto alias = value.substr(0, equals);
            const auto rtti = value.substr(equals + 1, comma - equals - 1);
            const auto what = value.substr(comma + 1);
            if (!identifier(alias) || !identifier(rtti) || !identifier(what) ||
                !result.cppObservers.emplace(alias, std::pair{rtti, what}).second)
                throw std::runtime_error("invalid C++ exception observer aliases");
            continue;
        }
        if (optionName == "--cpp-capture") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-capture requires CALL=RTTI_EXPORT on Windows x64");
            const std::string value = argv[i];
            const auto equals = value.find('=');
            const auto alias = value.substr(0, equals);
            if (equals == std::string::npos || !identifier(alias) || !identifier(value.substr(equals + 1)) ||
                !result.cppCaptures.emplace(alias, value.substr(equals + 1)).second)
                throw std::runtime_error("invalid or duplicate C++ captured-call alias");
            continue;
        }
        if (optionName == "--cpp-temporary" || optionName == "--cpp-temporary-move") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-temporary requires CALL=FACTORY,COPY,MOVE,DESTROY on Windows x64");
            std::string value = argv[i];
            const auto equal = value.find('=');
            const auto name = value.substr(0, equal);
            if (equal == std::string::npos || !identifier(name))
                throw std::runtime_error("expected CALL=FACTORY,COPY,MOVE,DESTROY for --cpp-temporary");
            value.erase(0, equal + 1);
            if (std::count(value.begin(), value.end(), ',') != 3)
                throw std::runtime_error("expected exactly four C++ temporary aliases");
            std::replace(value.begin(), value.end(), ',', ' ');
            std::istringstream fields(value);
            std::array<std::string, 4> aliases;
            std::string extra;
            if (!(fields >> aliases[0] >> aliases[1] >> aliases[2] >> aliases[3]) || (fields >> extra) ||
                !std::all_of(aliases.begin(), aliases.end(), identifier) ||
                !result.cppTemporaries.emplace(name, std::move(aliases)).second)
                throw std::runtime_error("invalid or duplicate C++ temporary aliases");
            if (optionName == "--cpp-temporary-move") result.cppTemporaryMoves.insert(name);
            continue;
        }
        if (optionName == "--cpp-guard") {
            if (!result.allowColor || ++i == argc || !identifier(argv[i]) ||
                !result.cppGuards.insert(argv[i]).second)
                throw std::runtime_error("--cpp-guard requires a unique Windows x64 C declaration");
            continue;
        }
        if (optionName == "--cpp-data" || optionName == "--cpp-field" || optionName == "--cpp-data-object") {
            const bool namedField = optionName == "--cpp-field";
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error(std::string(optionName) + " requires ALIAS=QUALIFIED_NAME on Windows x64");
            const std::string value = argv[i];
            const auto equal = value.find('=');
            const auto alias = value.substr(0, equal);
            if (equal == std::string::npos || !identifier(alias))
                throw std::runtime_error("expected ALIAS=QUALIFIED_NAME for " + std::string(optionName));
            auto declaration = value.substr(equal + 1);
            int vbptr = -1;
            if (const auto at = declaration.find('@'); at != std::string::npos) {
                if (namedField) throw std::runtime_error("--cpp-field does not accept a VBPTR offset");
                const auto offset = declaration.substr(at + 1);
                if (offset.empty() || offset.size() > 9 ||
                    offset.find_first_not_of("0123456789") != std::string::npos)
                    throw std::runtime_error("--cpp-data requires a decimal VBPTR byte offset");
                vbptr = std::stoi(offset);
                declaration.erase(at);
            }
            if (declaration.rfind("::", 0) == 0) declaration.erase(0, 2);
            if (!qualifiedIdentifier(declaration))
                throw std::runtime_error(std::string(optionName) + " requires a qualified C++ name");
            ParseResult::DataMemberAlias selection{declaration, {}, false, vbptr};
            selection.namedField = namedField;
            selection.borrowedObject = optionName == "--cpp-data-object";
            if (!result.cppData.emplace(alias, std::move(selection)).second)
                throw std::runtime_error("duplicate --cpp-data alias " + alias);
            continue;
        }
        const auto cppSymbol = [&](std::string_view name) {
            return mingw ? cAttachItaniumSymbol(name) : cAttachMicrosoftSymbol(name);
        };
        if (optionName == "--cpp-this" || optionName == "--cpp-member" || optionName == "--cpp-value") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error(std::string(optionName) + " requires a Windows x64 C++ alias");
            const std::string setting = argv[i];
            const auto equal = setting.find('=');
            const auto alias = setting.substr(0, equal);
            if (!identifier(alias)) throw std::runtime_error("invalid C++ alias " + alias);
            if (optionName == "--cpp-value") {
                if (equal != std::string::npos || !result.cppValues.insert(alias).second)
                    throw std::runtime_error("expected a unique alias for --cpp-value");
            } else {
                if (equal == std::string::npos)
                    throw std::runtime_error("expected ALIAS=VALUE for " + std::string(optionName));
                const auto value = setting.substr(equal + 1);
                std::int32_t vbptr = 0;
                if (optionName == "--cpp-this") {
                    if (!cAttachParseThis(value) || !result.cppThis.emplace(alias, value).second)
                        throw std::runtime_error("invalid or duplicate --cpp-this for " + alias);
                } else if (cAttachParseMember(value, vbptr) == CAttachMemberPointer::None ||
                           !result.cppMembers.emplace(alias, value).second) {
                    throw std::runtime_error("invalid or duplicate --cpp-member for " + alias);
                }
            }
            continue;
        }
        if (optionName == "--cpp-lifetime") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-lifetime requires a C++ type on Windows x64");
            addCppLifetimeType(result, argv[i]);
            continue;
        }
        if (optionName == "--cpp-member-value") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-member-value requires a pointer-to-member typedef on Windows x64");
            std::string type = argv[i];
            if (type.rfind("::", 0) == 0) type.erase(0, 2);
            if (!qualifiedIdentifier(type) || !result.cppMemberValueLayouts.insert(type).second)
                throw std::runtime_error("--cpp-member-value requires a unique qualified typedef name");
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-base") {
            if (!result.allowColor || ++i == argc || !identifier(argv[i]) ||
                !result.cppBaseStructors.emplace(argv[i]).second)
                throw std::runtime_error("--cpp-base requires a unique constructor or destructor alias on Windows x64");
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-delete") {
            if (!result.allowColor || ++i == argc || !identifier(argv[i]) ||
                !result.cppDeletingDestructors.emplace(argv[i]).second)
                throw std::runtime_error("--cpp-delete requires a unique virtual destructor alias on Windows x64");
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-template") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--cpp-template requires a specialization on Windows x64");
            addCppTemplateProbe(result, argv[i]);
            continue;
        }
        if (std::string_view(argv[i]) == "--record-alias") {
            if (!result.allowColor || ++i == argc)
                throw std::runtime_error("--record-alias requires win-x64 and QUALIFIED_TYPE=ALIAS");
            const std::string spec = argv[i];
            const auto split = spec.find('=');
            const auto record = spec.substr(0, split);
            const auto alias = split == std::string::npos ? "" : spec.substr(split + 1);
            if (record.empty() || !identifier(alias) ||
                std::any_of(result.cppRecordAliases.begin(), result.cppRecordAliases.end(),
                    [&](const auto& entry) { return entry.second == alias; }) ||
                !result.cppRecordAliases.emplace(record, alias).second)
                throw std::runtime_error("expected a unique --record-alias QUALIFIED_TYPE=ALIAS");
            continue;
        }
        const bool constant = std::string(argv[i]) == "--constant";
        const bool color = std::string(argv[i]) == "--color";
        const bool threadLocal = optionName == "--tls-variable";
        const bool variable = optionName == "--variable" || threadLocal;
        const bool functionType = std::string(argv[i]) == "--function-type";
        const bool virtualMethod = std::string(argv[i]) == "--cpp-virtual";
        if ((color || variable || functionType || virtualMethod) && !result.allowColor)
            throw std::runtime_error(std::string(argv[i]) + " currently requires win-x64");
        if (constant || color || variable || functionType || virtualMethod) {
            const std::string option = argv[i];
            if (++i == argc || std::string(argv[i]).rfind("--", 0) == 0)
                throw std::runtime_error(option + " requires a name");
        }
        const std::string argument = argv[i];
        const auto separator = constant || color || functionType ? std::string::npos : argument.find('=');
        const auto name = argument.substr(0, separator);
        auto symbol = separator == std::string::npos ? name : argument.substr(separator + 1);
        int virtualSlot = -1;
        if (virtualMethod) {
            const auto colon = symbol.find(':');
            if (colon == std::string::npos) {
                virtualSlot = -2;
            } else {
                if (!colon || colon > 3 || symbol.find_first_not_of("0123456789") != colon)
                    throw std::runtime_error("--cpp-virtual expects ALIAS=[SLOT:]DECORATED_EXPORT");
                virtualSlot = std::stoi(symbol.substr(0, colon));
                if (virtualSlot > cAttachMaxVirtualSlot)
                    throw std::runtime_error("C++ virtual slot exceeds the supported range");
                symbol.erase(0, colon + 1);
            }
        }
        const auto ordinalMark = symbol.find('#');
        std::string ordinalKey;
        if (ordinalMark != std::string::npos) {
            ordinalKey = symbol.substr(ordinalMark);
            if (!cAttachImportOrdinal(ordinalKey) || !result.allowColor || !verifyDll ||
                variable || constant || color || functionType || virtualMethod || separator == std::string::npos)
                throw std::runtime_error("ordinal imports require a local Windows x64 DLL and #1 through #65535");
            symbol.erase(ordinalMark);
            if (!symbol.empty() && !cppSymbol(symbol))
                throw std::runtime_error("use DECLARATION=#ORDINAL for C or ALIAS=DECORATED#ORDINAL for C++");
        }
        if (!mingw && cAttachItaniumSymbol(symbol) && separator != std::string::npos)
            throw std::runtime_error("use --mingw for an Itanium C++ export");
        const bool cpp = cppSymbol(symbol);
        if ((cpp || virtualMethod) && (!cpp || !result.allowColor || !verifyDll ||
                                      separator == std::string::npos))
            throw std::runtime_error("C++ imports require a Windows x64 DLL and an alias for the decorated symbol");
        if (!identifier(name) || result.functions.count(name) || result.variables.count(name) ||
            result.constants.count(name) || colors.count(name) || result.pointerTypes.count(name))
            throw std::runtime_error("invalid or duplicate import name " + name);
        if (functionType) result.pointerTypes.insert(name);
        else if (color) colors.emplace(name, 0);
        else if (constant) result.constants.emplace(name, "");
        else {
            const auto suffix = cAttachVectorcallSuffix(symbol);
            const bool decorated = suffix != std::string::npos && identifier(symbol.substr(0, suffix));
            if (ordinalKey.empty() && !identifier(symbol) && !cpp && (variable || !decorated))
                throw std::runtime_error("invalid export name for " + name + ": " + symbol);
            if (variable) {
                VariableImport import{symbol, ""};
                import.threadLocal = threadLocal;
                result.variables.emplace(name, std::move(import));
            }
            else {
                result.functions.emplace(name, FunctionImport{ordinalKey.empty() ? symbol : ordinalKey, "", true, {},
                    separator != std::string::npos, cpp, virtualSlot});
                if (cpp) result.cppAliases.emplace(symbol, name);
            }
        }
    }
    privateCatch = privateCatch || !privateSymbols.empty();
    const auto requireCpp = [&](const std::string& alias) {
        const auto found = result.functions.find(alias);
        if (found == result.functions.end() || !found->second.cpp)
            throw std::runtime_error("C++ option requires a selected C++ declaration for " + alias);
    };
    for (const auto& [alias, value] : result.cppThis) requireCpp(alias);
    for (const auto& [alias, value] : result.cppMembers) requireCpp(alias);
    for (const auto& alias : result.cppValues) requireCpp(alias);
    if (result.skipUnsupported && !allExports)
        throw std::runtime_error("--skip-unsupported requires --all-exports");
    if (!allExports && result.functions.empty() && result.variables.empty() && result.constants.empty() &&
        colors.empty() && result.pointerTypes.empty() && result.cppData.empty() && result.typedRecords.empty())
        throw std::runtime_error("select at least one function, variable, constant, or function-pointer typedef");
    if (allExports && !verifyDll) throw std::runtime_error("--all-exports requires a local DLL");
    if (!result.variables.empty() && !verifyDll) throw std::runtime_error("--variable requires a local DLL");
    const bool hasTlsVariables = std::any_of(result.variables.begin(), result.variables.end(),
        [](const auto& entry) { return entry.second.threadLocal; });
    CAttachPEExports exports;
    if (verifyDll) {
        try {
            const bool inspectVirtualTables = std::any_of(result.functions.begin(), result.functions.end(),
                [](const auto& entry) { return entry.second.virtualSlot != -1; });
            exports = CAttachPE{}.readExports(dllPath, target == "win-arm64", inspectVirtualTables, hasTlsVariables, privateCatch, privateSymbols);
            if (inspectVirtualTables) result.cppPE = &exports;
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(dllPath.string() + ": " + error.what());
        }
    }
    for (const auto& name : result.cppBaseStructors) {
        const auto entry = result.functions.find(name);
        if (entry == result.functions.end() || !entry->second.cpp || entry->second.virtualSlot != -1 ||
            cAttachImportOrdinal(entry->second.symbol))
            throw std::runtime_error("--cpp-base requires a named C++ constructor or destructor export for " + name);
    }
    for (const auto& name : result.cppDeletingDestructors) {
        const auto function = result.functions.find(name);
        if (function == result.functions.end() || function->second.virtualSlot < 0)
            throw std::runtime_error("--cpp-delete requires --cpp-virtual ALIAS=SLOT:EXPORT for " + name);
    }
    if (allExports) result.discoverExports = &exports.names;
    std::string targetFlag = "--target=" + triple;
    std::vector<const char*> options{"-x", "c++", "-std=c++17"};
    for (++i; i < argc; ++i) options.push_back(argv[i]);
    options.push_back(targetFlag.c_str());
    TranslationUnit tu;
    parseCppHeader(tu, header, options, result);
    auto info = clang_getTranslationUnitTargetInfo(tu.unit);
    if (!info) throw std::runtime_error("Clang did not report the target ABI");
    const int pointerWidth = clang_TargetInfo_getPointerWidth(info);
    const auto actualTriple = text(clang_TargetInfo_getTriple(info));
    clang_TargetInfo_dispose(info);
    if (pointerWidth != 64 || actualTriple.rfind(triple, 0) != 0)
        throw std::runtime_error("Clang target does not match " + target);
    if (!result.typedRecords.empty())
        clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visitTypedRecord, &result);
    if (!result.error.empty()) throw std::runtime_error(result.error);
    for (const auto& name : result.typedRecords)
        if (!result.pointerLayouts.count(name)) throw std::runtime_error("C record not found: " + name);
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visit, &result);
    if (!result.error.empty()) throw std::runtime_error(result.error);
    for (const auto& name : result.cppGuards) {
        const auto selected = result.functions.find(name);
        if (selected == result.functions.end() || selected->second.record.rfind("cppguard ", 0) != 0)
            throw std::runtime_error("--cpp-guard requires a selected C declaration: " + name);
        if (exports.data.count(selected->second.symbol))
            throw std::runtime_error("--cpp-guard requires a callable export: " + selected->second.symbol);
    }
    for (const auto& name : result.pointerTypes)
        if (!result.pointerLayouts.count(name)) throw std::runtime_error("C function pointer typedef not found: " + name);
    if (allExports && result.functions.empty() && result.variables.empty() && result.pointerTypes.empty())
        throw std::runtime_error("no DLL exports match external C declarations in the header");
    for (const auto& [name, reason] : result.skippedFunctions) {
        std::cerr << "cattach-meta: skipped " << name << ": " << reason << '\n';
        result.functions.erase(name);
    }
    if (result.functions.empty() && result.variables.empty() && result.constants.empty() &&
        colors.empty() && result.pointerTypes.empty() && result.cppData.empty() && result.typedRecords.empty())
        throw std::runtime_error("no supported functions remain");
    auto recordLayouts = std::move(result.pointerLayouts);
    for (const auto& [name, entry] : result.functions) {
        if (colors.count(name)) throw std::runtime_error(name + ": conflicts with a selected color");
        if (entry.record.empty())
            throw std::runtime_error(entry.cpp ? "C++ declaration not found for " + name + ": " + entry.symbol :
                                     "function declaration not found: " + name + " (expected external C linkage)");
        if (entry.cpp) {
            if (entry.virtualSlot < 0 && exports.data.count(entry.symbol))
                throw std::runtime_error("expected a C++ function export for " + name);
            const auto addLayout = [&](const std::string& prefix, long long size, long long alignment) {
                if (!size) return;
                for (const auto& [suffix, value] : {std::pair{"_size", size}, std::pair{"_align", alignment}}) {
                    const auto constant = name + prefix + suffix;
                    if (result.functions.count(constant) || result.variables.count(constant) ||
                        colors.count(constant) || !result.constants.emplace(constant, std::to_string(value)).second)
                        throw std::runtime_error("C++ object constant conflicts with import " + constant);
                }
            };
            addLayout("", entry.objectSize, entry.objectAlignment);
            addLayout("_result", entry.resultObjectSize, entry.resultObjectAlignment);
        }
        if (const auto ordinal = cAttachImportOrdinal(entry.symbol)) {
            if (!exports.functionOrdinals.count(ordinal))
                throw std::runtime_error(dllPath.string() + ": missing callable export ordinal " + entry.symbol + " for " + name);
        } else if (verifyDll && entry.virtualSlot < 0 && !result.cppMembers.count(name) &&
                   !exports.names.count(entry.symbol)) {
            throw std::runtime_error(dllPath.string() + ": missing named export " + entry.symbol +
                                     (entry.symbol == name ? "" : " for " + name));
        }
        for (const auto& [typeName, layout] : entry.layouts) {
            const auto [previous, fresh] = recordLayouts.emplace(typeName, layout);
            if (!fresh && previous->second != layout)
                throw std::runtime_error("conflicting C record layouts for " + typeName);
        }
    }
    for (auto& [name, variable] : result.variables) {
        if (variable.encoding.empty())
            throw std::runtime_error("external variable declaration not found: " + name + " (" + variable.symbol + ")");
        if (variable.threadLocal) {
            const auto tls = exports.staticTls.find(variable.symbol);
            if (tls != exports.staticTls.end()) {
                variable.tlsBinding = "static " + std::to_string(tls->second.first) + " " + std::to_string(tls->second.second);
            } else {
                const auto descriptor = "__emutls_v." + variable.symbol;
                if (!mingw || !exports.importsGnuTlsResolver || !exports.data.count(descriptor))
                    throw std::runtime_error(name + ": expected a PE TLS export or a descriptor with the DLL's shared MinGW TLS runtime");
                variable.symbol = descriptor;
                variable.tlsBinding = "emulated";
            }
        }
        // A PE TLS export points into the initial image, copied to writable storage per thread.
        if (!exports.staticTls.count(variable.symbol))
            variable.writable = variable.writable && exports.writableData.count(variable.symbol);
        if (!exports.data.count(variable.symbol))
            throw std::runtime_error(dllPath.string() + ": expected a named data export " + variable.symbol);
    }
    resolveMacroConstants(header, options, result);
    for (const auto& [alias, entry] : result.cppData) {
        if (entry.record.empty())
            throw std::runtime_error("C++ data member pointer alias not found: " + entry.declaration);
        for (const auto& [typeName, layout] : entry.layouts) {
            const auto [previous, fresh] = recordLayouts.emplace(typeName, layout);
            if (!fresh && previous->second != layout)
                throw std::runtime_error("conflicting C record layouts for " + typeName);
        }
        for (const auto* suffix : {"_get", "_set"}) {
            if (entry.readOnly && std::string_view(suffix) == "_set") continue;
            const auto name = alias + suffix;
            if (result.functions.count(name) || result.variables.count(name) ||
                result.constants.count(name) || colors.count(name) || result.pointerTypes.count(name))
                throw std::runtime_error("C++ data member accessor conflicts with import " + name);
        }
    }
    resolveColors(header, options, colors);

    std::ofstream file(output, std::ios::binary);
    const bool extended = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        const auto& layout = entry.second;
        return layout.rfind("union ", 0) == 0 || layout.find(" array:") != std::string::npos ||
               layout.find(" bits:") != std::string::npos || layout.find(" record:") != std::string::npos;
    });
    const bool foreignReferences = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& item) {
        const auto& signature = item.second.record;
        return signature.find(" ref:") != std::string::npos || signature.find(" cref:") != std::string::npos ||
               signature.find(" cb:") != std::string::npos;
    });
    const bool variadic = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& item) {
        const auto& record = item.second.record;
        return record.size() >= 4 && record.compare(record.size() - 4, 4, " ...") == 0;
    });
    const bool vectorcall = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& item) {
        return item.second.record.rfind("vcfn ", 0) == 0;
    });
    const bool vectors = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& item) {
        const auto& record = item.second.record;
        return record.find(" vec:") != std::string::npos || record.find(" hva:") != std::string::npos;
    });
    const bool wideVectors = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        return cAttachVectorBytes(entry.first) == 32;
    });
    const bool shapedArrays = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        return entry.second.find(" arrayN:") != std::string::npos;
    });
    const bool recordCallbacks = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& entry) {
        std::istringstream signature(entry.second.record);
        std::string token;
        while (signature >> token)
            if (token.rfind("cb:", 0) == 0 && token.find("record:", 3) != std::string::npos) return true;
        return false;
    });
    const bool flexibleArrays = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        return entry.second.find(" flex:") != std::string::npos;
    });
    const bool functionPointers = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& entry) {
        const auto& record = entry.second.record;
        return record.find(" fnptr:") != std::string::npos || record.find(" fnaddr") != std::string::npos;
    });
    const bool extendedPointers = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        const auto& line = entry.second;
        return line.rfind("fntype ", 0) == 0 &&
            (line.find(" fnvec:") != std::string::npos || line.find(" fnvar:") != std::string::npos ||
             line.find("fnref:") != std::string::npos);
    }) || std::any_of(result.functions.begin(), result.functions.end(), [](const auto& entry) {
        const auto& line = entry.second.record;
        return line.rfind("vcfn ", 0) == 0 &&
            (line.find(" fnref:") != std::string::npos || line.find(" cbref:") != std::string::npos);
    });
    const bool specialCpp = std::any_of(result.functions.begin(), result.functions.end(), [](const auto& item) {
        const auto& entry = item.second;
        return cAttachImportOrdinal(entry.symbol) || entry.record.rfind("cppvc", 0) == 0 ||
            (entry.cpp && entry.record.size() >= 4 && entry.record.compare(entry.record.size() - 4, 4, " ...") == 0);
    });
    const bool writableVariables = std::any_of(result.variables.begin(), result.variables.end(),
        [](const auto& item) { return item.second.writable; });
    const bool extendedFields = std::any_of(result.cppData.begin(), result.cppData.end(),
        [](const auto& item) { return item.second.namedField || item.second.borrowedObject; });
    const bool objectCallbacks = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& entry) {
        return entry.second.rfind("fntype ", 0) == 0 && entry.second.find(" fnobj:") != std::string::npos;
    });
    if (result.cppArrays && !result.marshalledArray)
        throw std::runtime_error("--cpp-array requires a selected C++ function with a supported std::array<int, N> argument or result");
    std::vector<std::string> temporaries;
    for (const auto& [alias, names] : result.cppTemporaries) {
        const auto verify = [&](const std::string& name, TemporaryRole role) -> const FunctionImport& {
            const auto entry = result.functions.find(name);
            if (entry == result.functions.end() || entry->second.temporaryRole != role ||
                entry->second.temporaryType.empty())
                throw std::runtime_error("incompatible C++ temporary export " + name);
            return entry->second;
        };
        const auto& callee = verify(alias, TemporaryRole::Consume);
        const auto& factory = verify(names[0], TemporaryRole::Factory);
        constexpr TemporaryRole roles[] = {
            TemporaryRole::Factory, TemporaryRole::Copy, TemporaryRole::Move, TemporaryRole::Destroy,
        };
        if (factory.resultObjectSize < 1 || factory.resultObjectSize > 512 ||
            factory.resultObjectAlignment < 1 || factory.resultObjectAlignment > 64)
            throw std::runtime_error("C++ temporary layout exceeds the available native storage");
        const auto mode = result.cppTemporaryMoves.count(alias) ? " move " : " copy ";
        std::string record = "cpp-temp " + alias + mode + std::to_string(factory.resultObjectSize) + " " +
            std::to_string(factory.resultObjectAlignment);
        for (size_t j = 0; j < names.size(); ++j) {
            if (verify(names[j], roles[j]).temporaryType != callee.temporaryType)
                throw std::runtime_error("C++ temporary operations must use the same class");
            record += " " + names[j];
        }
        temporaries.push_back(std::move(record));
    }
    for (const auto& [name, rtti] : result.cppCaptures) {
        const auto entry = result.functions.find(name);
        if (entry == result.functions.end() || entry->second.record.find(" i32 capture32:") == std::string::npos ||
            !exports.data.count(rtti))
            throw std::runtime_error("missing C++ captured-call declaration " + name);
    }
    std::vector<std::string> observations;
    for (const auto& [name, info] : result.cppObservers) {
        const auto target = result.functions.find(name);
        const auto what = result.functions.find(info.second);
        if (target == result.functions.end() || what == result.functions.end() || !exports.data.count(info.first))
            throw std::runtime_error("missing import or RTTI data for C++ observer " + name);
        const std::string fn = mingw ? "gnucppfn " : "cppfn ";
        const std::string method = mingw ? "gnucppmethod " : "cppmethod ";
        if (target->second.record != fn + name + " " + target->second.symbol + " void" ||
            what->second.record != method + info.second + " " + what->second.symbol + " ptr ptr")
            throw std::runtime_error("expected void THROW() and const char* WHAT() for " + name);
        observations.push_back("cpp-observe " + name + " " + info.first + " " + info.second);
    }
    std::string catchRecord;
    if (privateCatch) {
        if (!exports.catchBegin || !exports.catchEnd || exports.names.count("__cxa_begin_catch") ||
            exports.names.count("__cxa_end_catch") || exports.imageSize > INT32_MAX)
            throw std::runtime_error("expected private GNU catch functions in an unstripped PE symbol table");
        const auto anchor = std::find_if(result.functions.begin(), result.functions.end(), [&](const auto& entry) {
            return entry.second.virtualSlot == -1 && exports.functions.count(entry.second.symbol);
        });
        if (anchor == result.functions.end())
            throw std::runtime_error("private GNU exception metadata requires a named code export");
        const auto& symbol = anchor->second.symbol;
        catchRecord = "gnu-private-eh " + symbol + " " + std::to_string(exports.functions.at(symbol)) + " " +
            std::to_string(exports.timestamp) + " " + std::to_string(exports.imageSize) + " " +
            std::to_string(exports.catchBegin) + " " + std::to_string(exports.catchEnd) + "\n";
    }
    const bool sysvPointers = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& item) {
        return item.second.rfind("fntype ", 0) == 0 && item.second.find(" fnsys:") != std::string::npos;
    });
    const bool sysvCallbackExtensions = std::any_of(recordLayouts.begin(), recordLayouts.end(), [](const auto& item) {
        const auto& line = item.second;
        return line.rfind("fntype ", 0) == 0 &&
               (line.find(" fnsva:") != std::string::npos ||
                (line.find(" fnsys:") != std::string::npos && line.find("record:") != std::string::npos));
    });
    const int version = (result.sysvRecords || sysvCallbackExtensions) ? 38 :
                        !result.typedRecords.empty() ? 37 : (result.sysvExtensions || sysvPointers) ? 36 : privateCatch ? 35 : result.sysvCalls ? 34 : !observations.empty() ? 33 : !result.cppCaptures.empty() ? 32 : !temporaries.empty() ? 31 : result.marshalledArray ? 30 : hasTlsVariables ? 29 : (!result.cppBaseStructors.empty() || extendedFields || objectCallbacks) ? 28 : result.extendedLayouts ? 27 : (result.defaultSimd || writableVariables || !result.cppDeletingDestructors.empty()) ? 26 : result.gnuExtras ? 25 : result.msvcExtras ? 24 : result.combinedCpp ? 23 : !result.cppData.empty() ? 22 : result.gnuObjects ? 21 : (mingw && !result.cppAliases.empty()) || !result.cppGuards.empty() ? 20 : result.cppObjects ? 19 : specialCpp ? 18 : !result.cppAliases.empty() ? 17 : extendedPointers ? 16 : !result.pointerTypes.empty() ? 15 : functionPointers ? 14 : flexibleArrays ? 13 : shapedArrays || recordCallbacks ? 12 : wideVectors ? 11 : vectors ? 10 : vectorcall ? 9 : !result.variables.empty() ? 8 : variadic ? 7 : foreignReferences ? 6 : extended ? 5 : !recordLayouts.empty() ? 4 : !colors.empty() ? 3 : (result.constants.empty() ? 1 : 2);
    file << "thava-c-abi " << version
         << "\ntarget " << target << "\nlibrary " << dll << '\n' << catchRecord;
    std::set<std::string> written, visiting;
    auto writeLayout = [&](const auto& emit, const std::string& name) -> void {
        if (written.count(name)) return;
        if (!visiting.insert(name).second) throw std::runtime_error("cyclic C record dependency: " + name);
        const auto& layout = recordLayouts.at(name);
        std::istringstream fields(layout);
        const auto dependency = [&](const std::string& type) {
            if (type.rfind("record:", 0) == 0) emit(emit, type.substr(7));
            else if (type.rfind("fnref:", 0) == 0) emit(emit, type.substr(6));
            else if (type.rfind("rptr:", 0) == 0) emit(emit, type.substr(5));
            else if (type.rfind("vec:", 0) == 0 || type.rfind("hva:", 0) == 0) emit(emit, type.substr(4));
        };
        std::string token;
        while (fields >> token) {
            if (token.rfind("fnptr:", 0) == 0 || token.rfind("fnvec:", 0) == 0 ||
                token.rfind("fnvar:", 0) == 0 || token.rfind("fnobj:", 0) == 0 ||
                token.rfind("fnsys:", 0) == 0 || token.rfind("fnsva:", 0) == 0) {
                std::istringstream signature(token.substr(6));
                std::string part;
                while (std::getline(signature, part, ',')) dependency(part);
            } else if (token.rfind("array:", 0) == 0 || token.rfind("arrayN:", 0) == 0 ||
                       token.rfind("flex:", 0) == 0) {
                const size_t first = token.find(':') + 1;
                dependency(token.substr(first, token.rfind(':') - first));
            } else {
                dependency(token);
            }
        }
        file << layout << '\n';
        visiting.erase(name);
        written.insert(name);
    };
    for (const auto& [name, layout] : recordLayouts) writeLayout(writeLayout, name);
    for (const auto& [name, entry] : result.functions) file << entry.record << '\n';
    for (const auto& [alias, entry] : result.cppData) file << entry.record << '\n';
    for (const auto& entry : temporaries) file << entry << '\n';
    for (const auto& entry : observations) file << entry << '\n';
    for (const auto& [name, entry] : result.variables) {
        file << (entry.threadLocal ? "tlsvar " : "var ") << name << ' ' << entry.symbol << ' ' << entry.encoding;
        if (entry.threadLocal) file << (entry.writable ? " rw " : " ro ") << entry.tlsBinding;
        else if (entry.writable) file << " rw";
        file << '\n';
    }
    for (const auto& [name, value] : result.constants) file << "const " << name << ' ' << value << '\n';
    for (const auto& [name, value] : colors) file << "color " << name << ' ' << value << '\n';
    file.close();
    if (!file) throw std::runtime_error("could not write " + output.string());
    if (result.skipUnsupported)
        std::cerr << "cattach-meta: imported " << result.functions.size() << " function(s), skipped "
                  << result.skippedFunctions.size() << " unsupported function(s)\n";
}

void listCppExports(int argc, char** argv) {
    const bool mingw = argc > 2 && std::string_view(argv[2]) == "--mingw";
    const int header = mingw ? 3 : 2;
    const auto usage = "usage: cattach-meta --list-cpp [--mingw] HEADER DLL "
                       "[--cpp-base] [--cpp-lifetime TYPE]... [--cpp-template QUALIFIED_FUNCTION<TYPE>]... [-- CLANG_FLAGS...]";
    if (argc <= header + 1) throw std::runtime_error(usage);
    ParseResult result;
    result.mingw = mingw;
    int i = header + 2;
    for (; i < argc && std::string_view(argv[i]) != "--"; ++i) {
        if (std::string_view(argv[i]) == "--cpp-base" && mingw) {
            result.listBaseStructors = true;
            continue;
        }
        if (std::string_view(argv[i]) == "--cpp-lifetime") {
            if (++i == argc) throw std::runtime_error(usage);
            addCppLifetimeType(result, argv[i]);
            continue;
        }
        if (std::string_view(argv[i]) != "--cpp-template" || ++i == argc) throw std::runtime_error(usage);
        addCppTemplateProbe(result, argv[i]);
    }
    const auto exports = CAttachPE{}.readExports(argv[header + 1], false);
    std::vector<const char*> options{"-x", "c++", "-std=c++17"};
    for (++i; i < argc; ++i) options.push_back(argv[i]);
    options.push_back(mingw ? "--target=x86_64-w64-windows-gnu" : "--target=x86_64-pc-windows-msvc");
    TranslationUnit tu;
    parseCppHeader(tu, argv[header], options, result);
    result.listCppExports = &exports.names;
    clang_visitChildren(clang_getTranslationUnitCursor(tu.unit), visit, &result);
    for (const auto& [symbol, declaration] : result.cppDeclarations)
        std::cout << declaration << '\t' << symbol << '\n';
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 1 && std::string_view(argv[1]) == "--list-cpp") listCppExports(argc, argv);
        else generate(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "cattach-meta: " << error.what() << '\n';
        return 1;
    }
}
