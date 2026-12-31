#!/usr/bin/env python3
"""Exercise Windows x64 C++ ABI calls against MSVC and MinGW-w64 DLLs."""

import argparse
import ctypes
import os
from pathlib import Path
import shutil
import tempfile

from cattach_cpp26_verify import compile_thava, output, run


def build_fixture(work, mingw, header, source, msvc_link=()):
    (work / "fixture.hpp").write_text(header, encoding="utf-8")
    (work / "fixture.cpp").write_text('#include "fixture.hpp"\n' + source, encoding="utf-8")
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/EHsc", "/LD",
            "fixture.cpp", "/Fe:fixture.dll", *msvc_link)


def verify(work, compiler, converter, profile, case, selectors, program, expected):
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "abi.thdmeta", *profile, *selectors)
    (work / "main.thv").write_text('@cattach "abi.thdmeta" as "abi"\n' + program, encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"fixture-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == expected, (case, opt, actual, expected)
    print(case, "PASS -O0/-O3", flush=True)


def base_objects(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace structs {
struct EXP Root {
    int sentinel;
    Root();
    ~Root();
};
struct EXP Mid : virtual Root {
    int value;
    explicit Mid(int value);
    ~Mid();
};
struct Whole : Mid {
    long long padding[4]{};
    Whole() : Mid(20) {}
};
EXP Whole* create();
EXP Mid* view(Whole*);
EXP void destroy(Whole*);
EXP const void* base_table();
EXP int read(const Mid*);
EXP int trace();
}
""", """
namespace structs {
static int root_open, root_close, mid_open, mid_close;
Root::Root() : sentinel(73) { ++root_open; }
Root::~Root() { ++root_close; }
Mid::Mid(int n) : value(n) { ++mid_open; }
Mid::~Mid() { ++mid_close; }
Whole* create() { root_open = root_close = mid_open = mid_close = 0; return new Whole; }
Mid* view(Whole* self) { return self; }
void destroy(Whole* self) { delete self; }
#if defined(__GNUC__)
extern const void* whole_vtt[] asm("_ZTTN7structs5WholeE");
const void* base_table() { return whole_vtt + 1; }
#else
const void* base_table() { return nullptr; }
#endif
int read(const Mid* self) { return self->value + self->sentinel; }
int trace() { return root_open * 1000 + root_close * 100 + mid_open * 10 + mid_close; }
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll",
                    *(["--cpp-base"] if mingw else []))
    decls = [line.split("\t", 1) for line in listed.splitlines()]
    selectors = []
    for alias in ("create", "view", "destroy", "base_table", "read", "trace", "base_open", "base_close"):
        name = {"base_open": "Mid::Mid(", "base_close": "Mid::~Mid("}.get(alias, alias + "(")
        base = alias in ("base_open", "base_close")
        matches = [symbol for declaration, symbol in decls
                   if declaration.startswith(f"structs::{name}")
                   and (not mingw or declaration.endswith(" [base]") == base)]
        assert len(matches) == 1, (alias, listed)
        selectors.append(f"{alias}={matches[0]}")
        if base:
            selectors.extend(("--cpp-base", alias))
    vtt = ", abi.base_table()" if mingw else ""
    verify(work, compiler, converter, profile, "C24", selectors, f"""
<int64> whole = abi.create()
<int64> subobject = abi.view(whole)
cons.out(abi.read(subobject), abi.trace())
abi.base_close(subobject{vtt})
abi.base_open(subobject{vtt}, 44)
cons.out(abi.read(subobject), abi.trace())
abi.destroy(whole)
cons.out(abi.trace())
""", "93 1010\n117 1021\n1122")


def member_values(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace pointers {
struct Left { int left; };
struct Right { int right; int calculate(int n) const; };
struct Owner : Left, Right { int value; };
using Method = int (Owner::*)(int) const;
using Single = int (Right::*)(int) const;
using Data = int Owner::*;
EXP Method method(bool valid);
EXP Single single();
EXP Data field(bool valid);
EXP int invoke(Method fn, Single plain, Data field, int n);
}
""", """
namespace pointers {
int Right::calculate(int n) const { return right + n; }
Method method(bool valid) { return valid ? static_cast<Method>(&Right::calculate) : nullptr; }
Single single() { return &Right::calculate; }
Data field(bool valid) { return valid ? &Owner::value : nullptr; }
int invoke(Method fn, Single plain, Data field, int n) {
    Owner object{{2}, {10}, 30};
    return (object.*plain)(n) + (fn ? (object.*fn)(n) : 100) + (field ? object.*field : 1000);
}
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    decls = dict(line.split("\t", 1) for line in listed.splitlines())
    selectors = [f"{name.split('::')[1].split('(')[0]}={symbol}" for name, symbol in decls.items()]
    if not mingw:
        for name in ("Method", "Single", "Data"):
            selectors.extend(("--cpp-member-value", "pointers::" + name))
    verify(work, compiler, converter, profile, "D15", selectors, """
cons.out(abi.invoke(abi.method(true), abi.single(), abi.field(true), 5))
cons.out(abi.invoke(abi.method(false), abi.single(), abi.field(false), 7))
""", "60\n1117")


def named_fields(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace fields {
struct Pair { int x; int y; };
class Record {
public:
    Record();
    virtual ~Record();
    double amount;
    const int locked;
    Pair pair;
private:
    int secret;
};
EXP Record* create();
EXP void destroy(Record*);
EXP int reference(const Record*);
}
""", """
namespace fields {
Record::Record() : amount(4.5), locked(7), pair{10, 20}, secret(41) {}
Record::~Record() = default;
Record* create() { return new Record; }
void destroy(Record* source) { delete source; }
int reference(const Record* source) { return static_cast<int>(source->amount * 2) + source->locked + source->pair.y; }
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    selectors = [f"{line.split('::')[1].split('(')[0]}={line.split(chr(9), 1)[1]}"
                 for line in listed.splitlines()]
    for alias in ("amount", "locked", "pair"):
        selectors.extend(("--cpp-field", f"{alias}=fields::Record::{alias}"))
    verify(work, compiler, converter, profile, "C22", selectors, """
<int64> record = abi.create()
<Pair> old = abi.pair_get(record)
cons.out(abi.amount_get(record), abi.locked_get(record), old.x, old.y)
abi.amount_set(record, 8.25)
abi.pair_set(record, Pair(30, 44))
<Pair> changed = abi.pair_get(record)
cons.out(changed.x, changed.y, abi.reference(record))
abi.destroy(record)
""", "4.5 7 10 20\n30 44 67")
    invalid = run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "private.thdmeta",
                  *profile, "--cpp-field", "secret=fields::Record::secret", ok=False)
    assert invalid.returncode and "public" in invalid.stderr, invalid
    (work / "main.thv").write_text('@cattach "abi.thdmeta" as "abi"\nabi.locked_set(abi.create(), 0)\n',
                                   encoding="utf-8")
    invalid = compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native",
                            "-o", "invalid.exe", ok=False)
    assert invalid.returncode and "locked_set" in invalid.stderr, invalid


def object_members(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace objects {
class EXP Tracked {
public:
    explicit Tracked(int n);
    Tracked(const Tracked&);
    Tracked& operator=(const Tracked&);
    ~Tracked();
    int value() const;
private:
    int payload;
};
struct Owner { int pad; Tracked field; };
using Member = Tracked Owner::*;
EXP Owner* owner();
EXP const Member* member();
EXP const Tracked* source();
EXP int trace();
EXP void finish(Owner*);
}
""", """
namespace objects {
static int events;
Tracked::Tracked(int n) : payload(n) {}
Tracked::Tracked(const Tracked& source) : payload(source.payload + 10) { events = events * 10 + 1; }
Tracked& Tracked::operator=(const Tracked& source) { payload = source.payload + 100; events = events * 10 + 2; return *this; }
Tracked::~Tracked() { events = events * 10 + 3; }
int Tracked::value() const { return payload; }
Owner* owner() { events = 0; return new Owner{0, Tracked(11)}; }
const Member* member() { static const Member pointer = &Owner::field; return &pointer; }
const Tracked* source() { static const Tracked data(23); return &data; }
int trace() { return events; }
void finish(Owner* value) { delete value; }
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    decls = [line.split("\t", 1) for line in listed.splitlines()]
    selectors = ["--cpp-data-object", "field=objects::Member"]
    for alias, prefix in (
        ("owner", "owner("), ("member", "member("), ("source", "source("),
        ("trace", "trace("), ("finish", "finish("), ("copy", "Tracked::Tracked(const "),
        ("assign", "Tracked::operator=("), ("value", "Tracked::value("), ("drop", "Tracked::~Tracked("),
    ):
        symbol, = [symbol for declaration, symbol in decls if declaration.startswith("objects::" + prefix)]
        selectors.append(f"{alias}={symbol}")
    verify(work, compiler, converter, profile, "D19", selectors, """
<int64> owner = abi.owner()
<int64> field = abi.field_get(owner, abi.member())
<int64> copy = clib.alloc(abi.copy_size)
abi.copy(copy, field)
cons.out(abi.value(field), abi.value(copy), abi.trace())
abi.assign(field, abi.source())
cons.out(abi.value(field), abi.value(copy), abi.trace())
abi.drop(copy)
clib.free(copy)
abi.finish(owner)
cons.out(abi.trace())
""", "11 21 1\n123 21 12\n1233")


def rtti(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace rtti {
struct Root { virtual ~Root(); };
struct Left : virtual Root { int left = 11; virtual int left_marker() const { return left; } };
struct Right : virtual Root { int right = 22; virtual int right_marker() const { return right; } };
struct Whole : Left, Right {};
struct Other : virtual Root {};
EXP Root* root();
EXP Left* left();
EXP Right* right();
EXP Whole* whole();
EXP const void* root_type();
EXP const void* left_type();
EXP const void* right_type();
EXP const void* whole_type();
EXP const void* other_type();
EXP const char* static_name();
}
""", """
#include <typeinfo>
namespace rtti {
Root::~Root() = default;
static Whole value;
Root* root() { return &value; }
Left* left() { return &value; }
Right* right() { return &value; }
Whole* whole() { return &value; }
const void* root_type() { return &typeid(Root); }
const void* left_type() { return &typeid(Left); }
const void* right_type() { return &typeid(Right); }
const void* whole_type() { return &typeid(Whole); }
const void* other_type() { return &typeid(Other); }
const char* static_name() {
#ifdef _MSC_VER
    return typeid(Whole).raw_name();
#else
    return typeid(Whole).name();
#endif
}
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    declarations = [line.split("\t", 1) for line in listed.splitlines()]
    selectors = [f"{label.split('::')[1].split('(')[0]}={symbol}" for label, symbol in declarations]
    if mingw:
        runtime_dll = Path(shutil.which("g++")).with_name("libstdc++-6.dll")
        runtime_symbols = []
        inspect = "<int64> info = clib.peek64(clib.peek64(subobject, 0), -8)\n<int64> name = clib.peek64(info, 8)"
        implementation = 'return clib.call("libstdc++-6.dll", "__dynamic_cast", object, source, dest, -1)'
    else:
        runtime_dll = Path(os.environ["SystemRoot"]) / "System32" / "vcruntime140.dll"
        signature = """extern "C" void* cast_object(void*, long, const void*, const void*, int);
extern "C" void* type_object(void*);
"""
        runtime_symbols = ["cast_object=__RTDynamicCast", "type_object=__RTtypeid"]
        inspect = "<int64> info = runtime.type_object(subobject)\n<int64> name = info + 16"
        implementation = "return runtime.cast_object(object, 0, source, dest, 0)"
    shutil.copy(runtime_dll, work / runtime_dll.name)
    if runtime_symbols:
        (work / "runtime.hpp").write_text(signature, encoding="utf-8")
        run(work, converter, "win-x64", "runtime.hpp", "./" + runtime_dll.name, "runtime.thdmeta", *runtime_symbols)
    attach = "" if mingw else '@cattach "runtime.thdmeta" as "runtime"'
    verify(work, compiler, converter, profile, "E01+E02", selectors, f"""{attach}
<int64> func checked_cast(<int64> object, <int64> source, <int64> dest) {{
    if object == 0 {{ return 0 }}
    {implementation}
}}
<int64> subobject = abi.root()
{inspect}
<int64> expected = abi.static_name()
<bl> name_ok = true
<int> index = 0
while index < 128 and clib.peek_u8(expected, index) != 0 {{
    if clib.peek_u8(name, index) != clib.peek_u8(expected, index) {{
        name_ok = false
    }}
    index += 1
}}
name_ok = name_ok and clib.peek_u8(name, index) == 0
cons.out(info == abi.whole_type(), name_ok)
cons.out(checked_cast(subobject, abi.root_type(), abi.whole_type()) == abi.whole())
cons.out(checked_cast(abi.left(), abi.left_type(), abi.right_type()) == abi.right())
cons.out(checked_cast(subobject, abi.root_type(), abi.other_type()) == 0)
cons.out(checked_cast(0, abi.root_type(), abi.whole_type()) == 0)
""", "true true\ntrue\ntrue\ntrue\ntrue")


def variadic_callbacks(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace callbacks {
using Variadic = int (*)(int, ...);
using StackVariadic = int (*)(int, int, int, int, double, ...);
EXP int run_registers(Variadic);
EXP int run_stack(StackVariadic);
}
""", """
namespace callbacks {
int run_registers(Variadic call) { return call(4, 7, 2.5, -2, 6.75, 13); }
int run_stack(StackVariadic call) { return call(1, 2, 3, 4, 1.25, 44, 3.5); }
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    exports = [line.split("\t", 1) for line in listed.splitlines()]
    selectors = ["--function-type", "Variadic", "--function-type", "StackVariadic"]
    selectors += [f"{label.split('::')[1].split('(')[0]}={symbol}" for label, symbol in exports]
    verify(work, compiler, converter, profile, "D07", selectors, """
<int> func from_registers(<int> head, <int64> args) {
    cons.out(head, clib.peek32(args, 0), clib.peek64(args, 8) == 0x4004000000000000, clib.peek32(args, 16), clib.peek64(args, 24) == 0x401b000000000000, clib.peek32(args, 32))
    return head
}
<int> func from_stack(<int> a, <int> b, <int> c, <int> d, <dbl> e, <int64> args) {
    cons.out(a, b, c, d, e, clib.peek32(args, 0), clib.peek64(args, 8) == 0x400c000000000000)
    return 9
}
<int> a = abi.run_registers(from_registers)
<int> b = abi.run_stack(from_stack)
cons.out(a, b)
""", "4 7 true -2 true 13\n1 2 3 4 1.25 44 true\n4 9")


def object_callbacks(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace callbacks {
struct EXP Tracked {
    explicit Tracked(int);
    Tracked(const Tracked&);
    ~Tracked();
    int value;
};
using Maker = Tracked (*)(int, double);
EXP int run(Maker);
}
""", """
namespace callbacks {
static int events;
Tracked::Tracked(int n) : value(n) { ++events; }
Tracked::Tracked(const Tracked& other) : value(other.value) { events += 10; }
Tracked::~Tracked() { events += 5; }
int run(Maker make) {
    events = 0;
    int before = 0;
    {
        Tracked value = make(41, 6.25);
        before = value.value * 100 + events;
    }
    return before * 10 + events;
}
}
""")
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    exports = [line.split("\t", 1) for line in listed.splitlines()]
    main, = [symbol for name, symbol in exports if name.startswith("callbacks::run(")]
    constructor, = [symbol for name, symbol in exports if name.startswith("callbacks::Tracked::Tracked(int")]
    verify(work, compiler, converter, profile, "D20", ["--function-type", "Maker", f"run={main}", f"construct={constructor}"], """
func make(<int64> result, <int> value, <dbl> marker) {
    cons.out(marker)
    abi.construct(result, value)
}
<int> value = abi.run(make)
cons.out(value)
""", "6.25\n41016")


def throw_from_thava(work, compiler, converter, mingw):
    profile = ["--mingw"] if mingw else []
    build_fixture(work, mingw, """#pragma once
#define EXP __declspec(dllexport)
namespace thrown {
using Thrower = void (*)(void*);
EXP int catch_native(Thrower, void*);
EXP const void* int_type();
EXP void mark();
EXP int trace();
EXP void emit_throw_info(int);
}
""", """
#include <typeinfo>
namespace thrown {
static int events;
void emit_throw_info(int value) { throw value; }
const void* int_type() { return &typeid(int); }
void mark() { ++events; }
int trace() { return events; }
int catch_native(Thrower callback, void* payload) {
    events = 0;
    try {
        callback(payload);
    } catch (int value) {
        events += 10;
        return value;
    } catch (...) {
        return -999;
    }
    return -998;
}
}
""", ("/link", "/EXPORT:throw_info=_TI1H,DATA"))
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    decls = [line.split("\t", 1) for line in listed.splitlines()]
    selectors = ["--function-type", "Thrower"]
    selectors += [f"{name.split('::')[1].split('(')[0]}={symbol}" for name, symbol in decls
                  if not name.startswith("thrown::emit_throw_info(")]
    if mingw:
        runtime_dll = Path(shutil.which("g++")).with_name("libstdc++-6.dll")
        runtime_symbols = []
        intro = ""
        prepare = ""
        body = """<int64> ex = clib.call("libstdc++-6.dll", "__cxa_allocate_exception", 4)
    clib.poke32(ex, 0, clib.peek32(payload, 0))
    clib.call("libstdc++-6.dll", "__cxa_throw", ex, abi.int_type(), 0)"""
    else:
        runtime_dll = Path(os.environ["SystemRoot"]) / "System32" / "vcruntime140.dll"
        runtime_header = 'extern "C" void raise_value(void*, const void*);\n'
        runtime_symbols = ["raise_value=_CxxThrowException"]
        kernel_dll = Path(os.environ["SystemRoot"]) / "System32" / "kernel32.dll"
        shutil.copy(kernel_dll, work / kernel_dll.name)
        (work / "kernel.hpp").write_text('extern "C" void* GetProcAddress(void*, const char*);\n', encoding="utf-8")
        run(work, converter, "win-x64", "kernel.hpp", "./kernel32.dll", "kernel.thdmeta", "GetProcAddress")
        intro = '@cattach "kernel.thdmeta" as "kernel"\n'
        prepare = '<int64> throw_info = kernel.GetProcAddress(clib.load("./fixture.dll"), "throw_info")\n'
        body = "runtime.raise_value(payload, throw_info)"
    shutil.copy(runtime_dll, work / runtime_dll.name)
    if runtime_symbols:
        (work / "runtime.hpp").write_text(runtime_header, encoding="utf-8")
        run(work, converter, "win-x64", "runtime.hpp", "./" + runtime_dll.name, "runtime.thdmeta", *runtime_symbols)
    attach = "" if mingw else '@cattach "runtime.thdmeta" as "runtime"'
    verify(work, compiler, converter, profile, "E10", selectors, f"""{attach}
{intro}{prepare}
func throw_native(<int64> payload) {{
    defer abi.mark()
    {body}
}}
<int64> payload = clib.alloc(4)
clib.poke32(payload, 0, -37)
<int> result = abi.catch_native(throw_native, payload)
clib.free(payload)
cons.out(result, abi.trace())
""", "-37 11")


CASES = {
    "C24": base_objects,
    "D15": member_values,
    "C22": named_fields,
    "D19": object_members,
    "E01+E02": rtti,
    "D07": variadic_callbacks,
    "D20": object_callbacks,
    "E10": throw_from_thava,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--mingw", action="store_true")
    parser.add_argument("--case", action="append", choices=CASES)
    args = parser.parse_args()
    compiler = args.compiler.resolve(strict=True)
    converter = args.converter.resolve(strict=True)

    # Do not open Windows error dialogs if a generated fixture crashes.
    ctypes.windll.kernel32.SetErrorMode(3)
    with tempfile.TemporaryDirectory(prefix="thava-win64-cpp28-") as directory:
        root = Path(directory)
        for name in args.case or CASES:
            work = root / name
            work.mkdir()
            CASES[name](work, compiler, converter, args.mingw)


if __name__ == "__main__":
    main()
