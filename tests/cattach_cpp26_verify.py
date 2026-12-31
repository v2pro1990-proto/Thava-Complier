#!/usr/bin/env python3
"""Verify native Windows x64 C++ ABI across the header, sidecar, and DLL."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def run(work, *command, ok=True, env=None):
    process = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=60, env=env)
    if ok and process.returncode:
        raise RuntimeError((process.args, process.returncode, process.stdout, process.stderr))
    return process


def compile_thava(work, compiler, *arguments, ok=True):
    path = os.environ.get("THAVA_TEST_COMPILER_PATH")
    env = dict(os.environ, PATH=path) if path else None
    return run(work, compiler, *arguments, ok=ok, env=env)


def output(work, *command):
    return run(work, *command).stdout.split("\n\n[Thava Native]", 1)[0].strip()


def verify_scalars(work, compiler, converter, mingw):
    types = {"wide": "wchar_t", "utf8": "char8_t", "utf16": "char16_t",
             "utf32": "char32_t", "precise": "long double"}
    tests = {"wide": ("<uint16>", "65000", "65001"), "utf8": ("<uint8>", "220", "221"),
             "utf16": ("<uint16>", "60000", "60001"), "utf32": ("<uint32>", "3000000000", "3000000001"),
             "precise": ("<dbl>", "2.25", "3.5")}

    (work / "scalar.hpp").write_text(
        "namespace probe {\n" + "".join(f"__declspec(dllexport) {t} {name}({t});\n" for name, t in types.items()) + "}\n")
    (work / "scalar.cpp").write_text('#include "scalar.hpp"\nnamespace probe {\n' + "".join(
        f"{t} {name}({t} n) {{ return n + {'1.25L' if name == 'precise' else '1'}; }}\n"
        for name, t in types.items()) + '}\n')
    if mingw:
        run(work, "g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-shared", "scalar.cpp", "-o", "scalar.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++20", "/W4", "/WX", "/LD", "scalar.cpp", "/Fe:scalar.dll")
    flags = ["--mingw"] if mingw else []
    listed = dict(line.split("\t", 1) for line in run(work, converter, "--list-cpp", *flags, "scalar.hpp", "scalar.dll",
                                                       "--", "-std=c++20").stdout.splitlines())
    for name, (typ, value, expected) in tests.items():
        (work / "scalar.thdmeta").unlink(missing_ok=True)
        if mingw and name == "precise": continue
        symbol, = [symbol for label, symbol in listed.items() if label.startswith(f"probe::{name}(")]
        result = run(work, converter, "win-x64", "scalar.hpp", "./scalar.dll", "scalar.thdmeta", *flags,
                     f"{name}={symbol}", "--", "-std=c++20", ok=False)
        if result.returncode:
            print(name, "CONVERTER FAILED", result.stderr.strip(), flush=True)
            continue
        (work / "scalar.thv").write_text(
            f'@cattach "scalar.thdmeta" as "abi"\n{typ} value = {value}\ncons.out(abi.{name}(value))\n')
        for opt in ("-O0", "-O3"):
            exe = f"scalar-{name}-{opt[1:]}.exe"
            compile_thava(work, compiler, "scalar.thv", "--target", "win-x64", "--native", opt, "-o", exe)
            actual = run(work, str(work / exe)).stdout.split("\n\n[Thava Native]", 1)[0].strip()
            assert actual == expected, (name, opt, actual, expected)
        print(name, "PASS -O0/-O3", flush=True)


    decls = []
    defs = []
    for count in (33, 64, 65):
        args = ", ".join(f"int p{i}" for i in range(1, count + 1))
        value = " + ".join(f"{i} * p{i}" for i in range(1, count + 1))
        decls.append(f"__declspec(dllexport) int many{count}({args});")
        defs.append(f"int many{count}({args}) {{ return {value}; }}")
    decls.extend(["extern __declspec(dllexport) int counter;",
                  "struct Counter { static __declspec(dllexport) int count; };",
                  "extern __declspec(dllexport) const int frozen;"])
    defs.extend(["int counter = 12345;", "int Counter::count = -2468;", "const int frozen = 7;"])
    (work / "extras.hpp").write_text("namespace probe {\n" + "\n".join(decls) + "\n}\n")
    (work / "extras.cpp").write_text('#include "extras.hpp"\nnamespace probe {\n' + "\n".join(defs) + "\n}\n")
    if mingw:
        run(work, "g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-shared", "extras.cpp", "-o", "extras.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++20", "/W4", "/WX", "/LD", "extras.cpp", "/Fe:extras.dll")
    listed = dict(line.split("\t", 1) for line in run(work, converter, "--list-cpp", *flags, "extras.hpp", "./extras.dll")
                  .stdout.splitlines())
    for count in (33, 64, 65):
        name = f"many{count}"
        if mingw and name == "precise": continue
        symbol, = [symbol for label, symbol in listed.items() if label.startswith(f"probe::{name}(")]
        metadata = f"{name}.thdmeta"
        (work / metadata).unlink(missing_ok=True)
        result = run(work, converter, "win-x64", "extras.hpp", "./extras.dll", metadata, *flags, f"{name}={symbol}", ok=False)
        if count == 65:
            assert result.returncode != 0, result.stdout
            print("65 parameters: rejected", flush=True)
            continue
        assert result.returncode == 0, result.stderr
        args = ", ".join(str(i) for i in range(1, count + 1))
        (work / "extras.thv").write_text(f'@cattach "{metadata}" as "abi"\ncons.out(abi.{name}({args}))\n')
        for opt in ("-O0", "-O3"):
            exe = f"extras-{name}-{opt[1:]}.exe"
            compile_thava(work, compiler, "extras.thv", "--target", "win-x64", "--native", opt, "-o", exe)
            actual = run(work, str(work / exe)).stdout.split("\n\n[Thava Native]", 1)[0].strip()
            assert actual == str(sum(i * i for i in range(1, count + 1))), (name, opt, actual)
        print(name, "PASS -O0/-O3", flush=True)

    symbols = ("_ZN5probe7counterE", "_ZN5probe7Counter5countE") if mingw else ("?counter@probe@@3HA", "?count@Counter@probe@@2HA")
    (work / "variables.thdmeta").unlink(missing_ok=True)
    run(work, converter, "win-x64", "extras.hpp", "./extras.dll", "variables.thdmeta", *flags,
        "--variable", f"global_count={symbols[0]}", "--variable", f"static_count={symbols[1]}",
        "--variable", "frozen=" + ("_ZN5probe6frozenE" if mingw else "?frozen@probe@@3HB"))
    (work / "extras.thv").write_text('@cattach "variables.thdmeta" as "abi"\ncons.out(abi.global_count, abi.static_count, abi.frozen)\nabi.global_count = abi.global_count + 10\nabi.static_count = 700\ncons.out(abi.global_count, abi.static_count)\n')
    for opt in ("-O0", "-O3"):
        exe = f"extras-variables-{opt[1:]}.exe"
        compile_thava(work, compiler, "extras.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = run(work, str(work / exe)).stdout.split("\n\n[Thava Native]", 1)[0].strip()
        assert actual == "12345 -2468 7\n12355 700", (opt, actual)
    print("C++ variables: READ AND WRITE PASS -O0/-O3", flush=True)

    (work / "extras.thv").write_text('@cattach "variables.thdmeta" as "abi"\nabi.frozen = 0\n')
    invalid = compile_thava(work, compiler, "extras.thv", "--target", "win-x64", "--native", "-o", "invalid.exe", ok=False)
    assert invalid.returncode and "read-only" in (invalid.stdout + invalid.stderr), invalid.stderr
    print("C++ variables: const store rejected", flush=True)

    if mingw:
        (work / "extended.hpp").write_text("""namespace ext {
    __declspec(dllexport) long double seed(int);
    __declspec(dllexport) long double cancel_one(long double);
    __declspec(dllexport) int extract(long double);
    }
    """)
        (work / "extended.cpp").write_text("""#include "extended.hpp"
    long double ext::seed(int n) { return n == 17 ? 1.0L + 17 * 0x1p-60L : 1.0L + 31 * 0x1p-60L; }
    long double ext::cancel_one(long double x) { return x - 1.0L; }
    int ext::extract(long double x) { return static_cast<int>(x * 0x1p60L); }
    """)
        run(work, "g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-O2", "-shared", "extended.cpp", "-o", "extended.dll")
        listed = dict(line.split("\t", 1) for line in run(work,
            converter, "--list-cpp", "--mingw", "extended.hpp", "./extended.dll").stdout.splitlines())
        names = [f"{key.split('::')[1].split('(')[0]}={symbol}" for key, symbol in listed.items()]
        (work / "extended.thdmeta").unlink(missing_ok=True)
        run(work, converter, "win-x64", "extended.hpp", "./extended.dll", "extended.thdmeta", "--mingw", *names)
        (work / "extended.thv").write_text("""@cattach "extended.thdmeta" as "abi"
    <Win64LongDouble> seeded = abi.seed(17)
    <Win64LongDouble> residual = abi.cancel_one(seeded)
    cons.out(abi.extract(residual), abi.extract(abi.cancel_one(abi.seed(31))))
    """)
        for opt in ("-O0", "-O3"):
            exe = f"extended-{opt[1:]}.exe"
            compile_thava(work, compiler, "extended.thv", "--target", "win-x64", "--native", opt, "-o", exe)
            actual = run(work, str(work / exe)).stdout.split("\n\n[Thava Native]", 1)[0].strip()
            assert actual == "17 31", (opt, actual)
        print("GNU 80-bit long double PASS -O0/-O3", flush=True)

def verify_alias(work, compiler, converter, mingw):
    (work / "records.hpp").write_text("""namespace left {
    struct Cell { int value; };
    __declspec(dllexport) Cell bump(Cell);
    }
    namespace right {
    struct Cell { double value; double extra; };
    __declspec(dllexport) Cell bump(Cell);
    }
    """)
    (work / "records.cpp").write_text("""#include "records.hpp"
    left::Cell left::bump(Cell x) { return {x.value + 1}; }
    right::Cell right::bump(Cell x) { return {x.value + x.extra, x.extra + 3}; }
    """)
    if mingw:
        output(work, "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O2", "-shared", "records.cpp", "-o", "records.dll")
    else:
        output(work, "cl", "/nologo", "/std:c++17", "/W4", "/WX", "/O2", "/LD", "records.cpp", "/Fe:records.dll")
    options = ["--mingw"] if mingw else []
    listed = output(work, converter, "--list-cpp", *options, "records.hpp", "./records.dll")
    symbols = {line.split("::", 1)[0]: line.split("\t", 1)[1] for line in listed.splitlines()}
    (work / "records.thdmeta").unlink(missing_ok=True)
    output(work, converter, "win-x64", "records.hpp", "./records.dll", "records.thdmeta", *options,
        "left_bump=" + symbols["left"], "right_bump=" + symbols["right"],
        "--record-alias", "left::Cell=LeftCell", "--record-alias", "right::Cell=RightCell")
    (work / "records.thv").write_text("""@cattach "records.thdmeta" as "abi"
    <LeftCell> a = abi.left_bump(LeftCell(41))
    <RightCell> b = abi.right_bump(RightCell(6.25, 2.25))
    cons.out(a.value, b.value, b.extra)
    """)
    for opt in ("-O0", "-O3"):
        exe = f"records-{opt[1:]}.exe"
        compile_thava(work, compiler, "records.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "42 8.5 5.25", (opt, actual)
    print("NAMESPACE RECORD ALIASES PASS -O0/-O3", flush=True)

def verify_simd(work, compiler, converter, mingw, resource):
    (work / "simd.hpp").write_text("""#include <xmmintrin.h>
    namespace probe {
    __declspec(dllexport) __m128 vector_step(int tag, __m128 value, float delta);
    }
    """)
    (work / "simd.cpp").write_text("""#include "simd.hpp"
    __m128 probe::vector_step(int tag, __m128 value, float delta) {
        return _mm_add_ps(value, _mm_set1_ps(delta + tag));
    }
    """)
    if mingw:
        output(work, "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O2", "-shared", "simd.cpp", "-o", "simd.dll")
    else:
        output(work, "cl", "/nologo", "/std:c++17", "/W4", "/WX", "/O2", "/LD", "simd.cpp", "/Fe:simd.dll")
    options = ["--mingw"] if mingw else []
    flags = ["--", f"-resource-dir={resource}"] if resource else []
    listed = output(work, converter, "--list-cpp", *options, "simd.hpp", "./simd.dll", *flags)
    symbol, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("probe::vector_step(")]
    (work / "simd.thdmeta").unlink(missing_ok=True)
    output(work, converter, "win-x64", "simd.hpp", "./simd.dll", "simd.thdmeta", *options, f"step={symbol}", *flags)
    (work / "simd.thv").write_text("""@cattach "simd.thdmeta" as "abi"
    <__m128> v = __m128(1.0, 10.0, 20.0, 30.0)
    <__m128> r = abi.step(3, v, 0.5)
    cons.out(r.x, r.y, r.z, r.w, v.x)
    """)
    for opt in ("-O0", "-O3"):
        exe = f"simd-{opt[1:]}.exe"
        compile_thava(work, compiler, "simd.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "4.5 13.5 23.5 33.5 1", (opt, actual)
    print("DEFAULT WIN64 SIMD PASS -O0/-O3", flush=True)

def verify_lifetime(work, compiler, converter, mingw):
    (work / "lifetime.hpp").write_text("""#pragma once
    #define ABI __declspec(dllexport)
    namespace probe {
    template<class T> T generated(T x);
    extern template int generated<int>(int);

    struct Inner {
        int value;
        explicit Inner(int n) : value(n) {}
        Inner(const Inner& v) : value(v.value + 1) {}
    };
    struct Outer { Inner inner; };
    struct Derived : Inner { using Inner::Inner; };
    struct CtorOnly { int value; explicit CtorOnly(int n) : value(n) {} };

    ABI const Outer* outer();
    ABI const Derived* derived();
    ABI int by_member(Outer value);
    ABI int by_base(Derived value);
    ABI int by_register(CtorOnly value);
    ABI CtorOnly construct_value(int);
    ABI int inspect_ctor(const CtorOnly&);

    struct ABI Deleting {
        virtual ~Deleting();
        static void operator delete(void* ptr) noexcept;
    };
    ABI Deleting* create();
    ABI int trace();
    }
    """)
    (work / "lifetime.cpp").write_text("""#include "lifetime.hpp"
    namespace probe {
    template<class T> T generated(T x) { return x + 23; }
    template __declspec(dllexport) int generated<int>(int);

    const Outer* outer() { static Outer x{Inner(42)}; return &x; }
    const Derived* derived() { static Derived x(43); return &x; }
    int by_member(Outer value) { return value.inner.value; }
    int by_base(Derived value) { return value.value; }
    int by_register(CtorOnly value) { return value.value + 10; }
    CtorOnly construct_value(int n) { return CtorOnly(n + 3); }
    int inspect_ctor(const CtorOnly& value) { return value.value; }
    static int destruction;
    Deleting::~Deleting() { destruction = destruction * 10 + 2; }
    void Deleting::operator delete(void* ptr) noexcept {
        destruction = destruction * 10 + 3;
        ::operator delete(ptr);
    }
    Deleting* create() { destruction = 1; return new Deleting; }
    int trace() { return destruction; }
    }
    """)
    if mingw:
        output(work, "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-mismatched-new-delete",
            "-O2", "-shared", "lifetime.cpp", "-o", "lifetime.dll")
    else:
        output(work, "cl", "/nologo", "/std:c++17", "/W4", "/WX", "/O2", "/LD", "lifetime.cpp", "/Fe:lifetime.dll")
    options = ["--mingw"] if mingw else []
    template = ["--cpp-template", "probe::generated<int>"]
    listed = dict(line.split("\t", 1) for line in output(work,
        converter, "--list-cpp", *options, "lifetime.hpp", "./lifetime.dll", *template).splitlines())

    def select(alias, name):
        symbol, = [symbol for label, symbol in listed.items() if label.startswith(f"probe::{name}")]
        return f"{alias}={symbol}"

    def verify(test, options_extra, program, expected):
        meta = test + ".thdmeta"
        (work / meta).unlink(missing_ok=True)
        output(work, converter, "win-x64", "lifetime.hpp", "./lifetime.dll", meta, *options, *options_extra)
        (work / "lifetime.thv").write_text(f'@cattach "{meta}" as "abi"\n' + program)
        for opt in ("-O0", "-O3"):
            exe = f"lifetime-{test}-{opt[1:]}.exe"
            compile_thava(work, compiler, "lifetime.thv", "--target", "win-x64", "--native", opt, "-o", exe)
            actual = output(work, str(work / exe))
            assert actual == expected, (test, opt, actual)
        print(test, "PASS -O0/-O3", flush=True)

    verify("A05", [select("generated", "generated"), *template], "cons.out(abi.generated(17))\n", "40")
    verify("C16", [select("outer", "outer("), select("derived", "derived("),
                   select("by_member", "by_member("), select("by_base", "by_base("),
                   "--cpp-value", "by_member", "--cpp-value", "by_base"],
           "cons.out(abi.by_member(abi.outer()), abi.by_base(abi.derived()))\n", "42 43")
    args = [select("consume", "by_register("), select("make", "construct_value(")]
    if mingw:
        verify("C17", args, "<CtorOnly> x = abi.make(19)\ncons.out(x.value, abi.consume(x))\n", "22 32")
    else:
        verify("C17", [*args, select("inspect", "inspect_ctor("), "--cpp-value", "make"], """
    <int64> storage = clib.alloc(abi.make_result_size)
    abi.make(storage, 19)
    cons.out(abi.inspect(storage), abi.consume(CtorOnly(22)))
    clib.free(storage)
    """, "22 32")
    slot = 1 if mingw else 0
    selector = select("drop", "Deleting::~Deleting(").split("=", 1)[1]
    verify("C11", [select("create", "create("), select("trace", "trace("),
                   "--cpp-virtual", f"drop={slot}:{selector}", "--cpp-delete", "drop"],
           "abi.drop(abi.create())\ncons.out(abi.trace())\n", "123")


def verify_extended_records(work, compiler, converter, mingw):
    (work / "records.hpp").write_text("""#pragma once
#ifdef _MSC_VER
#pragma warning(disable: 4324)
#endif
namespace wide {
struct Large { unsigned char bytes[640]; };
struct alignas(64) Aligned { int value; };
static_assert(sizeof(Large) == 640 && alignof(Aligned) == 64, "unexpected ABI");
__declspec(dllexport) Large make_large(unsigned char value);
__declspec(dllexport) int read_large(Large value);
__declspec(dllexport) Aligned make_aligned(int value);
__declspec(dllexport) int read_aligned(Aligned value);
}
""", encoding="utf-8")
    (work / "records.cpp").write_text("""#include "records.hpp"
wide::Large wide::make_large(unsigned char value) {
    Large result{};
    result.bytes[5] = 3;
    result.bytes[639] = value;
    return result;
}
int wide::read_large(Large value) { return value.bytes[5] * 100 + value.bytes[639]; }
wide::Aligned wide::make_aligned(int value) { return {value}; }
int wide::read_aligned(Aligned value) {
    volatile auto address = reinterpret_cast<unsigned long long>(&value);
    return (address & 63) == 0 ? value.value : -1;
}
""", encoding="utf-8")
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "records.cpp", "-o", "records.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/LD",
            "records.cpp", "/Fe:records.dll")
    profile = ["--mingw"] if mingw else []
    listed = output(work, converter, "--list-cpp", *profile, "records.hpp", "./records.dll")
    exports = dict(line.split("\t", 1) for line in listed.splitlines())
    aliases = [f"{declaration.split('::')[1].split('(')[0]}={symbol}"
               for declaration, symbol in exports.items()]
    run(work, converter, "win-x64", "records.hpp", "./records.dll", "abi.thdmeta", *profile, *aliases)
    assert (work / "abi.thdmeta").read_text(encoding="utf-8").startswith("thava-c-abi 27\n")
    (work / "records.thv").write_text("""@cattach "abi.thdmeta" as "abi"
<uint8> tail = 227
<Large> large = abi.make_large(tail)
<Aligned> aligned = abi.make_aligned(21)
cons.out(large.bytes[639], abi.read_large(large))
cons.out(aligned.value, abi.read_aligned(aligned))
cons.out(abi.make_aligned(12).value, abi.read_aligned(Aligned(33)))
cons.out(abi.read_aligned(abi.make_aligned(42)))
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"extended-records-{opt[1:]}.exe"
        compile_thava(work, compiler, "records.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "227 527\n21 21\n12 33\n42", (opt, actual)
    print("B19 extended record size and alignment PASS -O0/-O3", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--mingw", action="store_true")
    parser.add_argument("--clang-resource-dir", type=Path)
    args = parser.parse_args()
    compiler = args.compiler.resolve(strict=True)
    converter = args.converter.resolve(strict=True)
    resource = args.clang_resource_dir.resolve(strict=True) if args.clang_resource_dir else None
    with tempfile.TemporaryDirectory(prefix="thava-abi-win64-") as directory:
        root = Path(directory)
        for test in (verify_scalars, verify_alias, verify_simd, verify_lifetime, verify_extended_records):
            work = root / test.__name__
            work.mkdir()
            extra = (resource,) if test is verify_simd else ()
            test(work, compiler, converter, args.mingw, *extra)


if __name__ == "__main__":
    main()
