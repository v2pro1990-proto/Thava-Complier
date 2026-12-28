#pragma once
#include "cattach_abi_limits.hpp"

// Versioned C ABI sidecar. Thava module metadata has a separate format.
struct CAttachFunction;

struct CAttachType {
    ThavaType type = ThavaType::UNKNOWN;
    int bits = 0;
    bool signedInteger = false;
    std::string recordName{};
    bool unsigned64 = false;
    bool byReference = false;
    bool readOnly = false;
    // For callback parameters the first entry is the return type.
    std::vector<CAttachType> callback{};
    unsigned vectorCount = 0;
    int vectorBytes = 0;
    bool homogeneousVectors = false;
    std::shared_ptr<const CAttachFunction> pointee{};
    bool opaqueFunctionPointer = false;
    std::string pointerName{};
    int cppObjectAlignment = 0;
    int cppArrayExtent = 0;

    bool isPointerHandle() const {
        return type == ThavaType::INT && bits == 64 && !signedInteger && !unsigned64;
    }
};

inline bool cAttachSysvScalar(const CAttachType& type) {
    if (type.cppObjectAlignment || type.cppArrayExtent || !type.recordName.empty() ||
        type.byReference || !type.callback.empty()) return false;
    return type.type == ThavaType::INT || type.type == ThavaType::BOOL ||
           type.type == ThavaType::FLOAT || type.type == ThavaType::DOUBLE ||
           type.type == ThavaType::STRING;
}

struct CAttachTemporary {
    int size;
    int alignment;
    bool moveFromAddress = false;
    std::string factory, copy, move, destroy;
};

enum class CAttachDataMember { None, Itanium, Microsoft, MicrosoftVirtual, MicrosoftGeneral, Fixed };

struct CAttachPrivateGnuCatch {
    std::string anchor;
    uint32_t anchorRva, timestamp, imageSize, begin, end;
};

struct CAttachFunction {
    std::string dll;
    std::string symbol;
    CAttachType result;
    std::vector<CAttachType> params;
    bool variadic = false;
    bool vectorcall = false;
    bool cppReceiver = false;
    bool mingw = false;
    bool sysv = false;
    std::optional<CAttachPrivateGnuCatch> privateGnuCatch{};
    bool cppGuard = false;
    bool cppCallbackObjectResult = false;
    bool gnuMemberResult = false;
    int cppVirtualSlot = -1;
    CAttachThisAdjustment cppThis{};
    CAttachMemberPointer cppMember = CAttachMemberPointer::None;
    int cppMemberVbptr = 0;
    int cppStructorFlag = -1;
    CAttachDataMember cppData = CAttachDataMember::None;
    int cppDataArrayBytes = 0;
    int cppDataOffset = 0;
    bool cppDataBorrowed = false;
    std::optional<CAttachTemporary> temporary{};
    bool temporaryFactory = false;
    std::string cppCaptureRtti{};
    std::string cppObserveRtti{}, cppObserveWhat{};

    bool acceptsArgumentCount(size_t count) const {
        if (!cppCaptureRtti.empty()) return count == 2;
        return count <= cAttachMaxCallArgs && (variadic ? count >= params.size() : count == params.size());
    }
};

enum class CAttachVariableStorage { Process, WindowsTls, GnuTls };

struct CAttachVariable {
    std::string dll;
    std::string symbol;
    CAttachType type;
    bool writable = false;
    CAttachVariableStorage storage = CAttachVariableStorage::Process;
    int tlsIndexDelta = 0;
    int tlsOffset = 0;
};

struct CAttachFile {
    std::filesystem::path path;
    SourceSpan span;
};

inline std::vector<CAttachFile> g_cMetadataFiles;
inline std::map<std::string, CAttachFunction> g_cMetadataFunctions;
inline std::map<std::string, CAttachVariable> g_cMetadataVariables;
inline std::map<std::string, std::string> g_cMetadataConstants;
inline std::map<std::string, std::string> g_cMetadataColors;
inline std::map<std::string, StructInfo> g_cRecordLayouts;
struct CAttachNamedPointer {
    std::string encoding;
    std::shared_ptr<const CAttachFunction> signature;
};
inline std::map<std::string, CAttachNamedPointer> g_cFunctionPointerTypes;

inline bool cAttachSysvRecord(const StructInfo& record, bool extended) {
    if (record.fields.empty() || record.cAlignment > 16 || record.hasFlexibleArray()) return false;
    if (!extended && (record.cUnion ||
        (record.totalSize != 1 && record.totalSize != 2 && record.totalSize != 4 && record.totalSize % 8)))
        return false;
    return std::all_of(record.fields.begin(), record.fields.end(), [&](const auto& field) {
        if (!extended && (field.arrayCount || !field.arrayShape.empty() || field.bitWidth)) return false;
        if (field.type == ThavaType::CUSTOM && !field.cRecordPointer) {
            const auto nested = g_cRecordLayouts.find(field.customType);
            if (nested != g_cRecordLayouts.end()) return extended && cAttachSysvRecord(nested->second, true);
            return extended && field.cBytes == 8 && g_cFunctionPointerTypes.count(field.customType);
        }
        if (extended && (field.cRecordPointer || field.type == ThavaType::STRING)) return field.cBytes == 8;
        return (field.cBytes == 1 || field.cBytes == 2 || field.cBytes == 4 || field.cBytes == 8) &&
               (field.type == ThavaType::INT || field.type == ThavaType::BOOL ||
                field.type == ThavaType::FLOAT || field.type == ThavaType::DOUBLE);
    });
}

inline bool isCAttachNominal(const std::string& name) {
    return g_cRecordLayouts.count(name) || g_cFunctionPointerTypes.count(name);
}

inline std::string cAttachImportKey(const std::filesystem::path& file, const std::string& name) {
    return file.generic_string() + '\n' + name;
}

inline bool cAttachImportExists(const std::string& key) {
    return g_cMetadataFunctions.count(key) || g_cMetadataVariables.count(key) ||
           g_cMetadataConstants.count(key) || g_cMetadataColors.count(key);
}

inline bool cAttachIdentifier(const std::string& value) {
    return !value.empty() && value.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos &&
        (value[0] < '0' || value[0] > '9');
}

inline void addCAttachRecord(StructInfo layout, SourceSpan span) {
    if (g_cFunctionPointerTypes.count(layout.name))
        diag::fail("C record name conflicts with function pointer '" + layout.name + "'.", span);
    const auto found = g_cRecordLayouts.find(layout.name);
    if (found == g_cRecordLayouts.end()) {
        g_cRecordLayouts.emplace(layout.name, layout);
        return;
    }
    const auto& previous = found->second;
    const auto sameField = [](const StructFieldInfo& a, const StructFieldInfo& b) {
        return a.name == b.name && a.type == b.type && a.customType == b.customType && a.offset == b.offset &&
               a.cBytes == b.cBytes && a.cSigned == b.cSigned && a.arrayCount == b.arrayCount &&
               a.cRecordPointer == b.cRecordPointer &&
               a.bitWidth == b.bitWidth && a.bitOffset == b.bitOffset && a.arrayShape == b.arrayShape;
    };
    if (previous.totalSize != layout.totalSize || previous.cAlignment != layout.cAlignment ||
        previous.cUnion != layout.cUnion ||
        !std::equal(previous.fields.begin(), previous.fields.end(),
                    layout.fields.begin(), layout.fields.end(), sameField))
        diag::fail("Conflicting C record layouts for '" + layout.name + "'.", span);
}

// Older sidecars encode this layout implicitly as rgba8 or a color constant.
inline void addCAttachColorRecord(SourceSpan span) {
    StructInfo layout;
    layout.name = "Color";
    layout.totalSize = 4;
    layout.cAlignment = 1;
    for (const auto* channel : {"r", "g", "b", "a"}) {
        const auto index = layout.fields.size();
        layout.fieldIndex.emplace(channel, index);
        layout.fields.push_back({channel, ThavaType::INT, "", static_cast<int32_t>(index), 1});
    }
    addCAttachRecord(std::move(layout), span);
}

inline CAttachType parseCAttachType(const std::string& name, bool result, SourceSpan span, bool colors,
                                  const std::set<std::string>* records = nullptr,
                                  const std::set<std::string>* pointers = nullptr) {
    if (pointers && name.rfind("fnref:", 0) == 0 && pointers->count(name.substr(6))) {
        CAttachType value{ThavaType::CUSTOM, 64};
        value.pointerName = name.substr(6);
        value.pointee = g_cFunctionPointerTypes.at(value.pointerName).signature;
        return value;
    }
    if (name == "rgba8" && !result && colors) {
        addCAttachColorRecord(span);
        return {ThavaType::CUSTOM, 0, false, "Color"};
    }
    if (name == "vector2f" && result && colors) {
        StructInfo vector;
        vector.name = "Vector2";
        vector.totalSize = 8;
        vector.cAlignment = 4;
        vector.fields = {{"x", ThavaType::FLOAT, "", 0, 4}, {"y", ThavaType::FLOAT, "", 4, 4}};
        vector.fieldIndex = {{"x", 0}, {"y", 1}};
        addCAttachRecord(std::move(vector), span);
        return {ThavaType::CUSTOM, 0, false, "Vector2"};
    }
    if (records && name.rfind("record:", 0) == 0 && records->count(name.substr(7))) {
        const auto record = name.substr(7);
        if (g_cRecordLayouts.at(record).hasFlexibleArray())
            diag::fail("Flexible C records require a pointer parameter.", span);
        return {ThavaType::CUSTOM, 0, false, record};
    }
    if (name == "void" && result) return {ThavaType::VOID};
    if (name == "str" && !result) return {ThavaType::STRING};
    if (name == "ptr") return {ThavaType::INT, 64};
    if (name == "bool") return {ThavaType::BOOL, 8};
    if (name == "u64") return {ThavaType::INT, 64, false, {}, true};
    if (name == "f32") return {ThavaType::FLOAT};
    if (name == "f64") return {ThavaType::DOUBLE};
    for (int width : {8, 16, 32, 64}) {
        if (name == "i" + std::to_string(width)) return {ThavaType::INT, width, true};
        if (width < 64 && name == "u" + std::to_string(width)) return {ThavaType::INT, width};
    }
    diag::fail("Unsupported C ABI type in metadata: " + name, span);
}

inline std::vector<CAttachType> cAttachCallbackTypes(const CAttachFunction& signature) {
    std::vector<CAttachType> types{signature.result};
    for (auto param : signature.params) {
        // In the reverse direction a C string arrives as an address.
        if (param.type == ThavaType::STRING) param = {ThavaType::INT, 64};
        types.push_back(std::move(param));
    }
    if (signature.variadic) types.push_back({ThavaType::INT, 64});
    return types;
}

inline CAttachType parseCAttachParameter(const std::string& name, SourceSpan span, bool colors,
                                             const std::set<std::string>& records, bool foreignReferences, bool recordCallbacks,
                                             const std::set<std::string>& pointers) {
    if (name.rfind("cbref:", 0) == 0 && pointers.count(name.substr(6))) {
        CAttachType value{ThavaType::FUNC};
        value.pointerName = name.substr(6);
        value.pointee = g_cFunctionPointerTypes.at(value.pointerName).signature;
        value.callback = cAttachCallbackTypes(*value.pointee);
        return value;
    }
    if (foreignReferences && (name.rfind("ref:", 0) == 0 || name.rfind("cref:", 0) == 0)) {
        const bool readOnly = name.front() == 'c';
        const auto record = name.substr(readOnly ? 5 : 4);
        if (!records.count(record)) diag::fail("No layout for referenced C record: " + record, span);
        CAttachType type{ThavaType::CUSTOM, 0, false, record};
        type.byReference = true;
        type.readOnly = readOnly;
        return type;
    }
    if (foreignReferences && name.rfind("cb:", 0) == 0) {
        CAttachType type{ThavaType::FUNC};
        size_t start = 3;
        for (;;) {
            const auto end = name.find(',', start);
            const auto part = parseCAttachType(name.substr(start, end - start), type.callback.empty(), span,
                                              false, recordCallbacks ? &records : nullptr);
            if (part.type == ThavaType::STRING || type.callback.size() > cAttachMaxCallArgs ||
                (!part.recordName.empty() && (cAttachVectorBytes(part.recordName) ||
                                             g_cRecordLayouts.at(part.recordName).cAlignment > 16)))
                diag::fail("Unsupported C callback signature in metadata.", span);
            type.callback.push_back(part);
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return type;
    }
    return parseCAttachType(name, false, span, colors, &records, &pointers);
}

inline CAttachType parseCAttachVectorcallType(const std::string& name, bool result, SourceSpan span,
                                             const std::set<std::string>& records, bool vectors, bool wideVectors);

inline std::shared_ptr<const CAttachFunction> parseCAttachPointerSignature(
    const std::string& name, SourceSpan span, const std::set<std::string>& records,
    const std::set<std::string>* pointers = nullptr, bool explicitlyNamed = false, bool sysvRecords = false) {
    const bool vectorcall = pointers && name.rfind("fnvec:", 0) == 0;
    const bool sysvVariadic = sysvRecords && explicitlyNamed && name.rfind("fnsva:", 0) == 0;
    const bool variadic = sysvVariadic || (pointers && name.rfind("fnvar:", 0) == 0);
    const bool objectResult = explicitlyNamed && name.rfind("fnobj:", 0) == 0;
    const bool sysv = sysvVariadic || (explicitlyNamed && name.rfind("fnsys:", 0) == 0);
    if (!vectorcall && !variadic && !objectResult && !sysv && name.rfind("fnptr:", 0) != 0)
        diag::fail("Invalid C function pointer signature.", span);
    auto signature = std::make_shared<CAttachFunction>();
    signature->vectorcall = vectorcall;
    signature->sysv = sysv;
    signature->variadic = variadic;
    signature->cppCallbackObjectResult = objectResult;
    const auto parsePart = [&](const std::string& part, bool result) {
        if (vectorcall && (part.rfind("vec:", 0) == 0 || part.rfind("hva:", 0) == 0))
            return parseCAttachVectorcallType(part, result, span, records, true, true);
        return parseCAttachType(part, result, span, false, &records, pointers);
    };
    size_t start = 6;
    auto end = name.find(',', start);
    const auto result = name.substr(start, end - start);
    if (objectResult) {
        int alignment = 0;
        const auto end = result.data() + result.size();
        const auto parsed = std::from_chars(result.data(), end, alignment);
        if (parsed.ec != std::errc{} || parsed.ptr != end || alignment <= 0 || alignment > (1 << 20) ||
            (alignment & (alignment - 1)))
            diag::fail("Invalid C++ callback object storage alignment.", span);
        CAttachType storage{ThavaType::INT, 64};
        storage.cppObjectAlignment = alignment;
        signature->params.push_back(storage);
        signature->result = {ThavaType::VOID};
    } else {
        signature->result = parsePart(result, true);
    }
    while (end != std::string::npos) {
        if (signature->params.size() == cAttachMaxCallArgs)
            diag::fail("Too many C function-pointer parameters in metadata.", span);
        start = end + 1;
        end = name.find(',', start);
        signature->params.push_back(parsePart(name.substr(start, end - start), false));
    }
    const auto sysvType = [&](const CAttachType& type) {
        return cAttachSysvScalar(type) || (sysvRecords && !type.recordName.empty() &&
               cAttachSysvRecord(g_cRecordLayouts.at(type.recordName), true));
    };
    if (sysv && ((signature->result.type != ThavaType::VOID && !sysvType(signature->result)) ||
                 !std::all_of(signature->params.begin(), signature->params.end(), sysvType)))
        diag::fail("Invalid sysv_abi function pointer signature.", span);
    if (variadic && signature->params.empty())
        diag::fail("A variadic C function pointer needs a fixed parameter.", span);
    if (!explicitlyNamed && signature->params.empty() && signature->result.type == ThavaType::VOID)
        diag::fail("Use ptr for a C function pointer without a callable signature.", span);
    return signature;
}

inline CAttachType parseCAttachResult(const std::string& name, SourceSpan span, bool colors,
                                     const std::set<std::string>& records, bool functionPointers,
                                     const std::set<std::string>& pointers) {
    if (functionPointers && (name == "fnaddr" || name.rfind("fnptr:", 0) == 0)) {
        CAttachType type{ThavaType::INT, 64};
        type.opaqueFunctionPointer = name == "fnaddr";
        if (!type.opaqueFunctionPointer) type.pointee = parseCAttachPointerSignature(name, span, records);
        return type;
    }
    return parseCAttachType(name, true, span, colors, &records, &pointers);
}

inline CAttachType parseCAttachVectorcallType(const std::string& name, bool result, SourceSpan span,
                                               const std::set<std::string>& records, bool vectors, bool wideVectors) {
    const bool aggregate = vectors && name.rfind("hva:", 0) == 0;
    if (!aggregate && (!vectors || name.rfind("vec:", 0) != 0))
        return parseCAttachType(name, result, span, false);
    const auto record = name.substr(4);
    if (!records.count(record)) diag::fail("Missing C vector record " + record + ".", span);
    const auto& layout = g_cRecordLayouts.at(record);
    const int width = layout.cAlignment;
    if (layout.cUnion || layout.hasFlexibleArray() || (width != 16 && !(wideVectors && width == 32)))
        diag::fail("Invalid C vector record " + record + ".", span);

    unsigned count = 1;
    if (aggregate) {
        count = 0;
        std::string element;
        for (const auto& field : layout.fields) {
            if (field.type != ThavaType::CUSTOM || cAttachVectorBytes(field.customType) != width ||
                field.cBytes != width || field.offset != static_cast<int>(count) * width ||
                (!element.empty() && element != field.customType))
                diag::fail("Invalid homogeneous C vector aggregate " + record + ".", span);
            element = field.customType;
            count += static_cast<unsigned>(std::max(1, field.arrayCount));
        }
    } else if (cAttachVectorBytes(record) != width) {
        diag::fail("Unsupported C SIMD type " + record + ".", span);
    }
    if (!count || count > 4 || layout.totalSize != static_cast<int>(count) * width)
        diag::fail("Invalid size for C vector record " + record + ".", span);
    CAttachType type{ThavaType::CUSTOM, 0, false, record};
    type.vectorCount = count;
    type.vectorBytes = width;
    type.homogeneousVectors = aggregate;
    return type;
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
    const bool sysvRecords = line == "thava-c-abi 38";
    const bool typedRecords = sysvRecords || line == "thava-c-abi 37";
    const bool sysvExtended = typedRecords || line == "thava-c-abi 36";
    const bool privateGnuCatch = sysvExtended || line == "thava-c-abi 35";
    const bool sysvCalls = privateGnuCatch || line == "thava-c-abi 34";
    const bool cppObserve = sysvCalls || line == "thava-c-abi 33";
    const bool cppCapture = cppObserve || line == "thava-c-abi 32";
    const bool cppTemporaries = cppCapture || line == "thava-c-abi 31";
    const bool cppArrays = cppTemporaries || line == "thava-c-abi 30";
    const bool tlsVariables = cppArrays || line == "thava-c-abi 29";
    const bool cppLayoutExtensions = tlsVariables || line == "thava-c-abi 28";
    const bool extendedLayouts = cppLayoutExtensions || line == "thava-c-abi 27";
    const bool win64Extensions = extendedLayouts || line == "thava-c-abi 26";
    const bool gnuExtras = win64Extensions || line == "thava-c-abi 25";
    const bool msvcExtras = gnuExtras || line == "thava-c-abi 24";
    const bool combinedCpp = msvcExtras || line == "thava-c-abi 23";
    const bool dataMembers = combinedCpp || line == "thava-c-abi 22";
    const bool gnuObjects = dataMembers || line == "thava-c-abi 21";
    const bool cppInterop = gnuObjects || line == "thava-c-abi 20";
    const bool cppObjects = cppInterop || line == "thava-c-abi 19";
    const bool specialCpp = cppObjects || line == "thava-c-abi 18";
    const bool cppFunctions = specialCpp || line == "thava-c-abi 17";
    const bool extendedPointers = cppFunctions || line == "thava-c-abi 16";
    const bool namedPointers = extendedPointers || line == "thava-c-abi 15";
    const bool functionPointers = namedPointers || line == "thava-c-abi 14";
    const bool flexibleArrays = functionPointers || line == "thava-c-abi 13";
    const bool extendedRecords = flexibleArrays || line == "thava-c-abi 12";
    const bool wideVectors = extendedRecords || line == "thava-c-abi 11";
    const bool vectors = wideVectors || line == "thava-c-abi 10";
    const bool vectorcallSignatures = vectors || line == "thava-c-abi 9";
    const bool dataExports = vectorcallSignatures || line == "thava-c-abi 8";
    const bool variadicSignatures = dataExports || line == "thava-c-abi 7";
    const bool foreignReferences = variadicSignatures || line == "thava-c-abi 6";
    const bool extended = foreignReferences || line == "thava-c-abi 5";
    const bool records = extended || line == "thava-c-abi 4";
    const bool colors = records || line == "thava-c-abi 3";
    const bool constants = colors || line == "thava-c-abi 2";
    if (!constants && line != "thava-c-abi 1") error("expected thava-c-abi version 1 through 37.");
    if (colors && target != "win-x64") error("record metadata currently requires win-x64.");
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
        dll.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-+") != std::string::npos)
        error("expected a DLL basename ending in .dll.");

    size_t count = 0;
    std::optional<CAttachPrivateGnuCatch> privateCatch;
    std::set<std::string> declaredRecords;
    std::set<std::string> declaredPointers;
    std::map<std::string, CAttachTemporary> temporaries;
    std::map<std::string, std::pair<std::string, std::string>> observations;
    while (std::getline(file, line)) {
        std::istringstream record(line);
        std::string keyword, name, symbol, result;
        if (!(record >> keyword)) continue;
        if (keyword == "gnu-private-eh" && privateGnuCatch) {
            CAttachPrivateGnuCatch value{};
            std::string extra;
            if (count || privateCatch || !(record >> value.anchor >> value.anchorRva >> value.timestamp >>
                  value.imageSize >> value.begin >> value.end) || (record >> extra) ||
                (!cAttachIdentifier(value.anchor) && !cAttachItaniumSymbol(value.anchor)) ||
                !value.anchorRva || !value.begin || !value.end || value.imageSize > INT32_MAX ||
                std::max({value.anchorRva, value.begin, value.end}) >= value.imageSize)
                error("invalid private GNU exception runtime record.");
            privateCatch = value;
            continue;
        }
        if (keyword == "cpp-observe" && cppObserve) {
            std::string what, extra;
            if (!(record >> name >> symbol >> what) || (record >> extra) || !cAttachIdentifier(name) ||
                !cAttachIdentifier(symbol) || !cAttachIdentifier(what) ||
                !observations.emplace(name, std::pair{symbol, what}).second)
                error("invalid C++ exception observer record.");
            continue;
        }
        if (keyword == "cpp-temp" && cppTemporaries) {
            CAttachTemporary value{};
            std::string mode, extra;
            if (!(record >> name >> mode >> value.size >> value.alignment >> value.factory >> value.copy >>
                  value.move >> value.destroy) || (record >> extra) || !cAttachIdentifier(name) ||
                (mode != "copy" && mode != "move") ||
                value.size < 1 || value.size > 512 || value.alignment < 1 || value.alignment > 64 ||
                (value.alignment & (value.alignment - 1)) || value.size % value.alignment ||
                !cAttachIdentifier(value.factory) || !cAttachIdentifier(value.copy) ||
                !cAttachIdentifier(value.move) || !cAttachIdentifier(value.destroy))
                error("invalid C++ temporary declaration.");
            value.moveFromAddress = mode == "move";
            if (!temporaries.emplace(name, std::move(value)).second)
                error("duplicate C++ temporary declaration.");
            continue;
        }
        if (keyword == "fntype" && namedPointers) {
            std::string encoding, extra;
            if (!(record >> name >> encoding) || (record >> extra) || !cAttachIdentifier(name) ||
                !declaredPointers.insert(name).second || g_cRecordLayouts.count(name))
                error("invalid C function pointer type.");
            if (!sysvExtended && encoding.rfind("fnsys:", 0) == 0)
                error("sysv_abi function pointers require C ABI metadata version 36.");
            if (!cppLayoutExtensions && encoding.rfind("fnobj:", 0) == 0)
                error("C++ object callbacks require C ABI metadata version 28.");
            const auto type = parseCAttachPointerSignature(encoding, input.span, declaredRecords,
                                                         extendedPointers ? &declaredPointers : nullptr, true, sysvRecords);
            auto [entry, inserted] = g_cFunctionPointerTypes.emplace(name, CAttachNamedPointer{encoding, type});
            if (!inserted && entry->second.encoding != encoding)
                error("conflicting C function pointer types for " + name + ".");
            ++count;
            continue;
        }
        if ((keyword == "record" && records) || (keyword == "union" && extended)) {
            StructInfo layout;
            layout.cUnion = keyword == "union";
            if (!(record >> layout.name >> layout.totalSize >> layout.cAlignment) ||
                !cAttachIdentifier(layout.name) || !declaredRecords.insert(layout.name).second ||
                layout.totalSize <= 0 ||
                layout.totalSize > (extendedLayouts ? cAttachMaxExtendedRecordSize : cAttachMaxRecordSize) ||
                layout.cAlignment <= 0 ||
                layout.cAlignment > (extendedLayouts ? cAttachMaxExtendedRecordAlignment : wideVectors ? 32 : 16) ||
                (layout.cAlignment & (layout.cAlignment - 1)) ||
                layout.totalSize % layout.cAlignment)
                error("invalid C record layout.");
            std::string field, typeName;
            int endBit = 0;
            while (record >> field) {
                int offset;
                if (!(record >> typeName >> offset) || !cAttachIdentifier(field) ||
                    !layout.fieldIndex.emplace(field, layout.fields.size()).second)
                    error("invalid field in C record " + layout.name + ".");
                if (layout.hasFlexibleArray()) error("the flexible C array must be the last field.");
                const bool flexible = flexibleArrays && typeName.rfind("flex:", 0) == 0;
                const bool shaped = extendedRecords && typeName.rfind("arrayN:", 0) == 0;
                const bool array = flexible || shaped || (extended && typeName.rfind("array:", 0) == 0);
                if (flexible && (layout.cUnion || layout.fields.empty() || layout.cAlignment > 16))
                    error("invalid flexible C array layout.");
                const bool bits = extended && typeName.rfind("bits:", 0) == 0;
                int extent = 1;
                std::vector<int> shape;
                if (array || bits) {
                    const auto prefix = shaped ? 7u : (flexible || bits) ? 5u : 6u;
                    const auto separator = typeName.rfind(':');
                    if (separator == std::string::npos || separator < prefix)
                        error("invalid C record field extent.");
                    size_t begin = separator + 1;
                    for (;;) {
                        const auto next = (shaped || flexible) ? typeName.find('x', begin) : std::string::npos;
                        const auto* end = typeName.data() + (next == std::string::npos ? typeName.size() : next);
                        int axis = 0;
                        const auto parsed = std::from_chars(typeName.data() + begin, end, axis);
                        if (parsed.ec != std::errc{} || parsed.ptr != end)
                            error("invalid C record field extent.");
                        if (flexible && shape.empty()) {
                            if (axis != 0) error("invalid flexible C array extent.");
                        } else {
                            const int maxElements = !flexible && extendedLayouts ?
                                cAttachMaxExtendedRecordSize : cAttachMaxArrayElements;
                            if (axis <= 0 || axis > maxElements / extent)
                                error("invalid C record field extent.");
                            extent *= axis;
                        }
                        if (shaped || flexible) shape.push_back(axis);
                        if (next == std::string::npos) break;
                        begin = next + 1;
                    }
                    if (shaped && shape.size() < 2) error("invalid multidimensional C array shape.");
                    typeName = typeName.substr(prefix, separator - prefix);
                }
                auto dependencies = &declaredRecords;
                if (!extended || bits) dependencies = nullptr;
                if (typeName == "record:" + layout.name) error("recursive C record layout.");
                const bool cstr = typedRecords && typeName == "cstr" && !array && !bits;
                const bool recordPointer = typedRecords && typeName.rfind("rptr:", 0) == 0 && !array && !bits;
                if (recordPointer && !declaredRecords.count(typeName.substr(5)))
                    error("unknown C record pointer target " + typeName.substr(5) + ".");
                const auto fieldType = cstr ? CAttachType{ThavaType::STRING, 64} :
                    recordPointer ? CAttachType{ThavaType::CUSTOM, 64, false, typeName.substr(5)} :
                    parseCAttachType(typeName, true, input.span, false, dependencies, &declaredPointers);
                const int bytes = recordPointer ? 8 : !fieldType.recordName.empty() ? g_cRecordLayouts.at(fieldType.recordName).totalSize :
                                  fieldType.type == ThavaType::FLOAT ? 4 :
                                  fieldType.type == ThavaType::DOUBLE ? 8 : fieldType.bits / 8;
                if (offset < 0 || offset > (bits ? layout.totalSize * 8 : layout.totalSize) || bytes <= 0 ||
                    (bits && (extent > 32 || extent > fieldType.bits ||
                              (fieldType.type != ThavaType::INT && fieldType.type != ThavaType::BOOL))))
                    error("invalid width in C record " + layout.name + ".");
                const int firstBit = bits ? offset : offset * 8;
                const int lastBit = flexible ? firstBit : firstBit + (bits ? extent : bytes * 8 * extent);
                if ((!layout.cUnion && firstBit < endBit) || lastBit > layout.totalSize * 8)
                    error("invalid field offset in C record " + layout.name + ".");
                layout.fields.push_back({field, fieldType.type, fieldType.unsigned64 ? "uint64" :
                                         !fieldType.pointerName.empty() ? fieldType.pointerName : fieldType.recordName,
                                         firstBit / 8, bytes,
                                         fieldType.signedInteger, array ? extent : 0, bits ? extent : 0, firstBit % 8, std::move(shape), recordPointer});
                endBit = lastBit;
            }
            if (layout.fields.empty()) error("empty C record " + layout.name + ".");
            addCAttachRecord(std::move(layout), input.span);
            continue;
        }
        if ((keyword == "var" && dataExports) || (keyword == "tlsvar" && tlsVariables)) {
            if (!(record >> name >> symbol >> result) || !cAttachIdentifier(name))
                error("invalid C variable record.");
            const auto type = parseCAttachType(result, true, input.span, false);
            if (type.type == ThavaType::VOID) error("C variable cannot have void type.");
            CAttachVariable variable{dll, symbol, type};
            std::string access, extra;
            if (keyword == "tlsvar") {
                std::string mode;
                if (!(record >> access >> mode) || (access != "ro" && access != "rw"))
                    error("invalid C TLS variable record.");
                if (mode == "static") {
                    if (!(record >> variable.tlsIndexDelta >> variable.tlsOffset) || variable.tlsOffset < 0)
                        error("invalid static C TLS layout.");
                    variable.storage = CAttachVariableStorage::WindowsTls;
                } else if (mode == "emulated" && symbol.rfind("__emutls_v.", 0) == 0 &&
                           cAttachIdentifier(symbol.substr(11))) {
                    variable.storage = CAttachVariableStorage::GnuTls;
                } else error("invalid C TLS binding.");
                variable.writable = access == "rw";
            } else if (record >> access) {
                if (!win64Extensions || access != "rw") error("invalid access mode for C variable.");
                variable.writable = true;
            }
            if ((record >> extra) || (variable.storage != CAttachVariableStorage::GnuTls &&
                !cAttachIdentifier(symbol) && !cAttachMicrosoftSymbol(symbol)))
                error("invalid C variable record.");
            const auto key = cAttachImportKey(input.path, name);
            if (cAttachImportExists(key)) error("duplicate C import " + name + ".");
            g_cMetadataVariables.emplace(key, std::move(variable));
            ++count;
            continue;
        }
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
            if (cAttachImportExists(key)) error("duplicate C import " + name + ".");
            if (keyword == "color") addCAttachColorRecord(input.span);
            (keyword == "color" ? g_cMetadataColors : g_cMetadataConstants).emplace(key, std::to_string(number));
            ++count;
            continue;
        }
        if (keyword == "cppdata" && dataMembers) {
            std::string mode, access, extra;
            if (!(record >> name >> mode >> result >> access) || !cAttachIdentifier(name) ||
                (access != "ro" && access != "rw") || (record >> extra))
                error("invalid C++ data member record.");
            auto model = mode == "itanium" ? CAttachDataMember::Itanium :
                mode == "ms-offset" ? CAttachDataMember::Microsoft : CAttachDataMember::None;
            const auto number = [&](const std::string& str, const char* message) {
                if (str.empty() || str.size() > 9 || str.find_first_not_of("0123456789") != std::string::npos)
                    error(message);
                return std::stoi(str);
            };
            int vbptr = 0;
            if (msvcExtras && mode.rfind("ms-virtual:", 0) == 0) {
                model = CAttachDataMember::MicrosoftVirtual;
                vbptr = number(mode.substr(11), "invalid C++ data member virtual base pointer offset.");
                if (vbptr % 8 != 0) error("invalid C++ data member virtual base pointer alignment.");
            }
            if (msvcExtras && mode == "ms-general") model = CAttachDataMember::MicrosoftGeneral;
            int fixedOffset = 0;
            if (cppLayoutExtensions && mode.rfind("fixed:", 0) == 0) {
                model = CAttachDataMember::Fixed;
                fixedOffset = number(mode.substr(6), "invalid named C++ field offset.");
            }
            if (model == CAttachDataMember::None) error("invalid C++ data member representation.");
            const bool aggregates = gnuExtras || (msvcExtras && model != CAttachDataMember::Itanium);
            const CAttachType handle{ThavaType::INT, 64};
            int arrayBytes = 0;
            CAttachType field;
            const bool borrowed = cppLayoutExtensions && result == "borrowed";
            if (borrowed) {
                if (access != "ro" || model == CAttachDataMember::Fixed)
                    error("invalid borrowed C++ object field.");
                field = handle;
            } else if (aggregates && result.rfind("arraybytes:", 0) == 0) {
                arrayBytes = number(result.substr(11), "invalid C++ data member array size.");
                if (arrayBytes <= 0 || arrayBytes > cAttachMaxRecordSize)
                    error("invalid C++ data member array size.");
                field = handle;
            } else {
                field = parseCAttachType(result, true, input.span, false, aggregates ? &declaredRecords : nullptr);
            }
            if (field.type == ThavaType::VOID) error("invalid C++ data member type.");
            const auto add = [&](const std::string& suffix, CAttachType returned,
                                 std::vector<CAttachType> parameters) {
                const auto key = cAttachImportKey(input.path, name + suffix);
                if (cAttachImportExists(key)) error("duplicate C++ data member accessor " + name + suffix + ".");
                CAttachFunction accessor{dll, {}, returned, std::move(parameters)};
                accessor.cppData = model;
                accessor.cppMemberVbptr = vbptr;
                accessor.cppDataArrayBytes = arrayBytes;
                accessor.cppDataOffset = fixedOffset;
                accessor.cppDataBorrowed = borrowed;
                g_cMetadataFunctions.emplace(key, std::move(accessor));
            };
            std::vector<CAttachType> parameters{handle};
            if (model != CAttachDataMember::Fixed) parameters.push_back(handle);
            add("_get", field, parameters);
            if (access == "rw") {
                parameters.push_back(field);
                add("_set", {ThavaType::VOID}, std::move(parameters));
            }
            ++count;
            continue;
        }
        const bool cppVectorcall = specialCpp &&
            (keyword == "cppvcfn" || keyword == "cppvcmethod" || keyword == "cppvcvirtual");
        const bool vectorcall = cppVectorcall || (keyword == "vcfn" && vectorcallSignatures);
        const bool sysv = sysvCalls && keyword == "gnusysvfn";
        const bool mingw = sysv || (cppInterop &&
            (keyword == "gnucppfn" || keyword == "gnucppmethod" || keyword == "gnucppvirtual"));
        const bool cppGuard = cppInterop && keyword == "cppguard";
        const bool cppVirtual = (mingw && keyword == "gnucppvirtual") || (cppFunctions && keyword == "cppvirtual") ||
            (cppVectorcall && keyword == "cppvcvirtual");
        const bool cppReceiver = cppVirtual || (mingw && keyword == "gnucppmethod") || (cppFunctions && keyword == "cppmethod") ||
            (cppVectorcall && keyword == "cppvcmethod");
        const bool cpp = mingw || cppReceiver || cppVectorcall || (cppFunctions && keyword == "cppfn");
        if ((keyword != "fn" && !vectorcall && !cpp && !cppGuard) || !(record >> name >> symbol) || !cAttachIdentifier(name))
            error("invalid function record.");
        int virtualSlot = -1;
        if (cppVirtual) {
            std::string index;
            if (!(record >> index) || index.size() > 3 || index.find_first_not_of("0123456789") != std::string::npos)
                error("invalid C++ virtual slot.");
            virtualSlot = std::stoi(index);
            if (virtualSlot > cAttachMaxVirtualSlot) error("invalid C++ virtual slot.");
        }
        if (!(record >> result)) error("missing function result.");
        const auto suffix = cAttachVectorcallSuffix(symbol);
        const bool ordinal = specialCpp && !cppVirtual && cAttachImportOrdinal(symbol);
        if (cppGuard && result != "void") error("a C++ guard must have a void Thava result.");
        if (!ordinal && (cpp ? !(mingw ? cAttachItaniumSymbol(symbol) : cAttachMicrosoftSymbol(symbol)) :
            (!cAttachIdentifier(symbol) &&
             (!vectorcall || suffix == std::string::npos || !cAttachIdentifier(symbol.substr(0, suffix))))))
            error("invalid function export name.");
        const auto vectorType = [&](const std::string& encoding) {
            return vectorcall && (encoding.rfind("vec:", 0) == 0 || encoding.rfind("hva:", 0) == 0);
        };
        const bool defaultVectorResult = win64Extensions && cpp && !cppReceiver && !vectorcall &&
            result.rfind("vec:", 0) == 0;
        const auto arrayType = [&](const std::string& encoding) {
            std::int32_t extent = 0;
            if (!cppArrays || !cpp || vectorcall ||
                !cAttachParseInt(std::string_view(encoding).substr(8), extent) || extent < 1 || extent > 64)
                error("invalid C++ array list encoding.");
            CAttachType type{ThavaType::LIST};
            type.cppArrayExtent = extent;
            return type;
        };
        CAttachFunction signature{dll, symbol,
            result.rfind("array32:", 0) == 0 ? arrayType(result) :
            (vectorType(result) || defaultVectorResult) ?
                         parseCAttachVectorcallType(result, true, input.span, declaredRecords, vectors,
                                                    wideVectors && !defaultVectorResult) :
                         parseCAttachResult(result, input.span, colors, declaredRecords, functionPointers, declaredPointers), {}};
        signature.vectorcall = vectorcall;
        signature.cppReceiver = cppReceiver;
        signature.mingw = mingw;
        signature.sysv = sysv;
        signature.privateGnuCatch = privateCatch;
        signature.cppGuard = cppGuard;
        signature.cppVirtualSlot = virtualSlot;
        std::string param;
        bool hasThis = false;
        bool deletingDestructor = false;
        bool baseConstructor = false;
        while (record >> param) {
            if (param.rfind("capture32:", 0) == 0) {
                if (!cppCapture || !cpp || cppReceiver || vectorcall || !signature.params.empty() ||
                    signature.result.type != ThavaType::INT || signature.result.bits != 32 ||
                    !signature.result.signedInteger || !cAttachIdentifier(param.substr(10)))
                    error("invalid captured std::function signature.");
                const CAttachType word{ThavaType::INT, 32, true};
                CAttachType callback{ThavaType::FUNC, 64};
                callback.callback = {word, word, word};
                signature.params = {callback, word};
                signature.cppCaptureRtti = param.substr(10);
                if (record >> param) error("unexpected C++ captured function parameter.");
                break;
            }
            if (cppObjects && cppReceiver && signature.params.empty()) {
                if (param.rfind("this:", 0) == 0) {
                    const auto adjustment = cAttachParseThis(std::string_view(param).substr(5));
                    if (!adjustment || hasThis || (mingw && adjustment->vbptr >= 0) ||
                        (adjustment->vtable && (!mingw || !gnuObjects)))
                        error("invalid C++ receiver adjustment.");
                    signature.cppThis = *adjustment;
                    hasThis = true;
                    continue;
                }
                if (param.rfind("pmf:", 0) == 0) {
                    if (signature.cppMember != CAttachMemberPointer::None || cppVirtual || (vectorcall && !msvcExtras))
                        error("invalid C++ member pointer dispatch.");
                    signature.cppMember = cAttachParseMember(std::string_view(param).substr(4), signature.cppMemberVbptr);
                    if (signature.cppMember == CAttachMemberPointer::None ||
                        (signature.cppMember == CAttachMemberPointer::Itanium ? !(mingw && gnuObjects) : mingw))
                        error("invalid C++ member pointer representation.");
                    continue;
                }
                if (param == "gnu-result") {
                    if (!gnuObjects || !mingw || signature.gnuMemberResult)
                        error("invalid MinGW C++ return storage.");
                    signature.gnuMemberResult = true;
                    continue;
                }
                if (param == "deleting-dtor") {
                    if (!win64Extensions || !cppVirtual || vectorcall || deletingDestructor ||
                        signature.cppStructorFlag >= 0 || (!mingw && symbol.rfind("??1", 0) != 0))
                        error("invalid C++ deleting destructor mode.");
                    deletingDestructor = true;
                    if (!mingw) signature.cppStructorFlag = 1;
                    continue;
                }
                if (param == "base-ctor") {
                    if (!cppLayoutExtensions || !cppReceiver || mingw || cppVirtual || vectorcall ||
                        signature.cppStructorFlag >= 0 || symbol.rfind("??0", 0) != 0)
                        error("invalid MSVC base constructor mode.");
                    baseConstructor = true;
                    signature.cppStructorFlag = 0;
                    continue;
                }
                if (param == "complete-ctor" || param == "virtual-dtor") {
                    if (mingw || signature.cppStructorFlag >= 0 || vectorcall ||
                        (param == "virtual-dtor" ? !cppVirtual : (cppVirtual || symbol.rfind("??0", 0) != 0)))
                        error("invalid C++ constructor or destructor mode.");
                    signature.cppStructorFlag = param == "complete-ctor" ? 1 : 0;
                    continue;
                }
            }
            if (variadicSignatures && !vectorcall && !cppGuard && (!cpp || specialCpp) && param == "...") {
                const size_t implicit = static_cast<size_t>(cppReceiver) +
                    (signature.cppMember != CAttachMemberPointer::None);
                if (signature.params.size() <= implicit || (record >> param))
                    error("expected ... after the fixed C parameters.");
                signature.variadic = true;
                break;
            }
            if (signature.params.size() == cAttachMaxCallArgs)
                error("at most " + std::to_string(cAttachMaxCallArgs) + " parameters are supported.");
            if (cppObjects && cpp && (!mingw || gnuObjects) && (!vectorcall || combinedCpp) &&
                param.rfind("obj:", 0) == 0) {
                std::int32_t alignment = 0;
                if (!cAttachParseInt(std::string_view(param).substr(4), alignment) || alignment <= 0 ||
                    (alignment & (alignment - 1)))
                    error("invalid alignment for C++ object storage.");
                CAttachType storage{ThavaType::INT, 64};
                storage.cppObjectAlignment = alignment;
                signature.params.push_back(std::move(storage));
                continue;
            }
            if (param.rfind("array32:", 0) == 0) {
                signature.params.push_back(arrayType(param));
                continue;
            }
            signature.params.push_back(vectorType(param) ?
                parseCAttachVectorcallType(param, false, input.span, declaredRecords, vectors, wideVectors) :
                parseCAttachParameter(param, input.span, colors, declaredRecords, foreignReferences, extendedRecords,
                                      declaredPointers));
        }
        if (sysv) {
            const auto supported = [&](const CAttachType& type) {
                if (cAttachSysvScalar(type)) return true;
                if (!sysvExtended) return false;
                if (type.pointee && !type.pointerName.empty()) return true;
                if (type.recordName.empty() || type.byReference) return false;
                return cAttachSysvRecord(g_cRecordLayouts.at(type.recordName), sysvRecords);
            };
            if ((signature.result.type != ThavaType::VOID && !supported(signature.result)) ||
                !std::all_of(signature.params.begin(), signature.params.end(), supported) ||
                (signature.variadic && (!sysvExtended || signature.params.empty())) || signature.cppReceiver || !signature.cppCaptureRtti.empty())
                error("expected supported scalar, pointer or POD sysv_abi parameters and result.");
        }
        const auto key = cAttachImportKey(input.path, name);
        if (cppReceiver && (signature.params.empty() || !signature.params.front().isPointerHandle()))
            error("invalid C++ receiver signature.");
        if (signature.cppMember != CAttachMemberPointer::None &&
            (signature.params.size() < 2 || !signature.params[1].isPointerHandle() ||
             (signature.variadic && (!msvcExtras || (mingw && !gnuExtras))) || signature.cppStructorFlag >= 0 || hasThis))
            error("invalid C++ member pointer parameters.");
        if (signature.gnuMemberResult) {
            const bool memberPointer = signature.cppMember != CAttachMemberPointer::None;
            const size_t resultIndex = memberPointer ? 2 : 1;
            if (signature.result.type != ThavaType::VOID || signature.params.size() <= resultIndex ||
                !signature.params[resultIndex].cppObjectAlignment || (memberPointer && !combinedCpp))
                error("invalid MinGW C++ return storage parameters.");
        }
        if (deletingDestructor && (signature.result.type != ThavaType::VOID || signature.variadic ||
                                   signature.params.size() != 1))
            error("invalid C++ deleting destructor parameters.");
        if (signature.cppStructorFlag >= 0 &&
            (signature.result.type != ThavaType::VOID || signature.variadic ||
             (signature.cppStructorFlag == 0 && !baseConstructor && signature.params.size() != 1)))
            error("invalid C++ constructor or destructor parameters.");
        if (vectorcall && !signature.result.recordName.empty() && !signature.result.vectorCount)
            error("expected a scalar or SIMD/HVA __vectorcall result.");
        if (cAttachImportExists(key)) error("duplicate C function " + name + ".");
        g_cMetadataFunctions.emplace(key, std::move(signature));
        ++count;
    }
    for (auto& [name, rule] : temporaries) {
        const auto get = [&](const std::string& alias) -> CAttachFunction& {
            const auto found = g_cMetadataFunctions.find(cAttachImportKey(input.path, alias));
            if (found == g_cMetadataFunctions.end()) error("missing C++ temporary import " + alias + ".");
            return found->second;
        };
        auto& consume = get(name);
        const auto basic = [&](const CAttachFunction& fn, bool receiver, size_t args) {
            return fn.mingw == consume.mingw && fn.cppReceiver == receiver && fn.dll == consume.dll &&
                fn.params.size() == args && !fn.variadic && !fn.vectorcall && !fn.cppGuard &&
                fn.cppVirtualSlot < 0 && fn.cppStructorFlag < 0 && !fn.cppThis.offset && !fn.cppThis.vtable &&
                fn.cppThis.vbptr < 0 && fn.cppMember == CAttachMemberPointer::None &&
                fn.cppData == CAttachDataMember::None &&
                (fn.mingw ? cAttachItaniumSymbol(fn.symbol) : cAttachMicrosoftSymbol(fn.symbol));
        };
        auto& make = get(rule.factory);
        const auto& copy = get(rule.copy);
        const auto& move = get(rule.move);
        const auto& drop = get(rule.destroy);
        if (!basic(consume, false, 1) || consume.result.type != ThavaType::INT ||
            consume.result.bits != 32 || !consume.result.signedInteger ||
            consume.params[0].cppObjectAlignment != rule.alignment ||
            !basic(make, false, 1) || make.result.type != ThavaType::VOID ||
            make.params[0].cppObjectAlignment != rule.alignment ||
            !basic(copy, true, 2) || copy.result.type != ThavaType::VOID || !copy.params[1].isPointerHandle() ||
            !basic(move, true, 2) || move.result.type != ThavaType::VOID || !move.params[1].isPointerHandle() ||
            !basic(drop, true, 1) || drop.result.type != ThavaType::VOID ||
            rule.copy == rule.move || rule.factory == name)
            error("incompatible C++ temporary imports for " + name + ".");
        make.temporaryFactory = true;
        rule.factory = cAttachImportKey(input.path, rule.factory);
        rule.copy = copy.symbol;
        rule.move = move.symbol;
        rule.destroy = drop.symbol;
        consume.temporary.emplace(std::move(rule));
    }
    for (const auto& [alias, binding] : observations) {
        const auto target = g_cMetadataFunctions.find(cAttachImportKey(input.path, alias));
        const auto method = g_cMetadataFunctions.find(cAttachImportKey(input.path, binding.second));
        if (target == g_cMetadataFunctions.end() || method == g_cMetadataFunctions.end())
            error("missing C++ exception observer import " + alias + ".");
        auto& source = target->second;
        const auto& what = method->second;
        const auto decorated = [&](const CAttachFunction& fn) {
            return source.mingw ? cAttachItaniumSymbol(fn.symbol) : cAttachMicrosoftSymbol(fn.symbol);
        };
        if (!decorated(source) || !decorated(what) || source.cppReceiver || source.variadic || source.vectorcall ||
            source.result.type != ThavaType::VOID || !source.params.empty() ||
            source.mingw != what.mingw || !what.cppReceiver || what.variadic || what.vectorcall ||
            what.params.size() != 1 || !what.result.isPointerHandle() || what.cppVirtualSlot >= 0 ||
            what.cppMember != CAttachMemberPointer::None || what.cppThis.offset || what.cppThis.vtable ||
            what.cppThis.vbptr >= 0)
            error("incompatible C++ exception observer signature for " + alias + ".");
        source.cppObserveRtti = binding.first;
        source.cppObserveWhat = what.symbol;
        const CAttachType status{ThavaType::INT, 32, true};
        const CAttachType address{ThavaType::INT, 64};
        const CAttachType text{ThavaType::STRING, 64};
        CAttachType callback{ThavaType::FUNC, 64};
        callback.callback = {status, address, text, text};
        source.params.push_back(std::move(callback));
        source.result = status;
    }
    if (file.bad() || count == 0) error("no readable import records.");
}
