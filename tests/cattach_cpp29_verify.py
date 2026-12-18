#!/usr/bin/env python3
"""Verify direct Windows x64 C++ thread-local storage and C++ object lifetimes."""

import argparse
import ctypes
from pathlib import Path
import shutil
import subprocess
import tempfile

from cattach_cpp26_verify import compile_thava, output, run


def verify(work, compiler, converter, mingw):
    (work / "fixture.hpp").write_text("""namespace profile {
extern thread_local int value;
using Worker = int (*)();
__declspec(dllexport) int observed();
__declspec(dllexport) int run_worker(Worker);
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#include <windows.h>
namespace profile {
thread_local int value = 47;
int observed() { return value; }
struct Job { Worker callback; int result; };
static DWORD WINAPI work(void* opaque) {
    auto& job = *static_cast<Job*>(opaque);
    job.result = job.callback();
    return 0;
}
int run_worker(Worker callback) {
    Job job{callback, -1};
    HANDLE thread = CreateThread(nullptr, 0, work, &job, 0, nullptr);
    if (!thread) return -2;
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    return job.result;
}
}
""", encoding="utf-8")

    mangled = "_ZN7profile5valueE" if mingw else "?value@profile@@3HA"
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-c", "fixture.cpp", "-o", "fixture.o")
        symbols = {line.split()[-1] for line in
                   output(work, "nm", "--defined-only", "--extern-only", "fixture.o").splitlines() if line.strip()}
        # GCC installations may lower thread_local to PE TLS or emutls.
        candidates = symbols.intersection((mangled, f"__emutls_v.{mangled}"))
        assert len(candidates) == 1, (mangled, sorted(candidates))
        selected = candidates.pop()
        symbol = f'"{selected}"'
        binding = "static" if selected == mangled else "emulated"
    else:
        symbol = mangled
        binding = "static"
    (work / "fixture.def").write_text(f"EXPORTS\n    {symbol} DATA\n", encoding="utf-8")
    if mingw:
        run(work, "g++", "-shared", "-shared-libgcc", "fixture.o", "fixture.def", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/MD",
            "/LD", "fixture.cpp", "/Fe:fixture.dll", "/link", "/DEF:fixture.def")

    profile = ["--mingw"] if mingw else []
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    selectors = []
    for line in listed.splitlines():
        name, export = line.split("\t", 1)
        alias = name.split("::", 1)[1].split("(", 1)[0]
        selectors.append(f"{alias}={export}")

    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "tls.thdmeta",
        *profile, "--tls-variable", f"value={mangled}", "--function-type", "Worker", *selectors)
    metadata = (work / "tls.thdmeta").read_text(encoding="utf-8")
    assert any(line.startswith("tlsvar value ") and line.split()[5] == binding
               for line in metadata.splitlines()), metadata
    (work / "main.thv").write_text("""@cattach "tls.thdmeta" as "abi"
<int> func worker() {
    <int> initial = abi.value
    abi.value = 231
    return initial * 1000 + abi.observed()
}
cons.out(abi.value, abi.observed())
abi.value = 121
cons.out(abi.value, abi.observed())
cons.out(abi.run_worker(worker))
cons.out(abi.value, abi.observed())
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"tls-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "47 47\n121 121\n47231\n121 121", (opt, actual)
    print(f"A08 {binding} thread-local variable PASS -O0/-O3", flush=True)


def stl_flags(work, mingw, resource_dir):
    flags = []
    if resource_dir:
        flags.append(f"-resource-dir={resource_dir}")
    elif not mingw:
        flags.append("-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH")
    if mingw:
        gxx = shutil.which("g++")
        assert gxx, "MinGW-w64 g++ not found"
        settings = subprocess.run([gxx, "-v", "-E", "-x", "c++", "-"], cwd=work,
                                  input="", capture_output=True, text=True, check=True)
        includes = settings.stderr.split("#include <...> search starts here:\n", 1)[1]
        for entry in includes.split("End of search list.", 1)[0].splitlines():
            path = Path(entry.strip()).resolve()
            option = "-idirafter" if "/lib/gcc/" in path.as_posix() else "-isystem"
            flags.extend((option, str(path)))
    return ["--", *flags] if flags else []


def string_lifetime(work, compiler, converter, mingw, resource_dir):
    work.mkdir()
    (work / "fixture.hpp").write_text("""#include <string>
namespace probe {
__declspec(dllexport) std::string make(const char* p);
__declspec(dllexport) unsigned length(const std::string& p);
__declspec(dllexport) const char* data(const std::string& p);
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#ifdef _MSC_VER
template class __declspec(dllexport) std::basic_string<char>;
#endif
namespace probe {
std::string make(const char* p) { return p; }
unsigned length(const std::string& p) { return static_cast<unsigned>(p.size()); }
const char* data(const std::string& p) { return p.c_str(); }
}
""", encoding="utf-8")

    profile = ["--mingw"] if mingw else []
    clang_flags = stl_flags(work, mingw, resource_dir)
    lifetime_dll = "./fixture.dll"
    if mingw:
        gxx = shutil.which("g++")
        assert gxx, "MinGW-w64 g++ not found"
        lifetime_dll = str(Path(gxx).resolve().with_name("libstdc++-6.dll"))
        assert Path(lifetime_dll).is_file(), lifetime_dll
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/wd4251", "/MD",
            "/EHsc", "/LD", "fixture.cpp", "/Fe:fixture.dll")

    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll", *clang_flags)
    selectors = []
    for line in listed.splitlines():
        name, export = line.split("\t", 1)
        if name.startswith("probe::"):
            alias = name.split("::", 1)[1].split("(", 1)[0]
            selectors.append(f"{alias}={export}")
    assert len(selectors) == 3, listed
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "factory.thdmeta",
        *profile, "--cpp-value", "make", *selectors, *clang_flags)

    lifetime = ["--cpp-lifetime", "std::string"]
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", lifetime_dll,
                    *lifetime, *clang_flags)
    selectors = []
    for line in listed.splitlines():
        name, export = line.split("\t", 1)
        if "::basic_string::basic_string(const basic_string<char" in name:
            selectors.append(f"copy={export}")
        elif "::basic_string::~basic_string()" in name:
            selectors.append(f"drop={export}")
    assert len(selectors) == 2, listed
    run(work, converter, "win-x64", "fixture.hpp", lifetime_dll, "lifetime.thdmeta",
        *profile, *lifetime, *selectors, *clang_flags)

    (work / "main.thv").write_text("""@cattach "factory.thdmeta" as "factory"
@cattach "lifetime.thdmeta" as "life"
func verify(<str> original) {
    <int64> text = clib.alloc(factory.make_result_size)
    <int64> copy = clib.alloc(life.copy_size)
    factory.make(text, original)
    life.copy(copy, text)
    life.drop(text)
    clib.free(text)
    <int64> bytes = factory.data(copy)
    <int> size = factory.length(copy)
    cons.out(size, clib.peek_u8(bytes, 0), clib.peek_u8(bytes, size - 1), clib.peek_u8(bytes, size))
    life.drop(copy)
    clib.free(copy)
}
verify("short")
verify("long enough to force heap allocation")
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"string-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "5 115 116 0\n36 108 110 0", (opt, actual)
    print("C20 std::string copy and destruction PASS -O0/-O3", flush=True)


def array_lists(work, compiler, converter, mingw, resource_dir):
    work.mkdir()
    flags = stl_flags(work, mingw, resource_dir)
    (work / "fixture.hpp").write_text("""#include <array>
namespace seq {
__declspec(dllexport) std::array<int, 1> increment(std::array<int, 1>);
__declspec(dllexport) std::array<int, 2> reverse(std::array<int, 2>);
__declspec(dllexport) std::array<int, 3> rotate(std::array<int, 3>);
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
namespace seq {
std::array<int, 1> increment(std::array<int, 1> a) { return {a[0] + 1}; }
std::array<int, 2> reverse(std::array<int, 2> a) { return {a[1], a[0]}; }
std::array<int, 3> rotate(std::array<int, 3> a) { return {a[2], a[0], a[1]}; }
}
""", encoding="utf-8")
    if mingw:
        run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/MD", "/EHsc",
            "/LD", "fixture.cpp", "/Fe:fixture.dll")
    profile = ["--mingw"] if mingw else []
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll", *flags)
    selectors = []
    for line in listed.splitlines():
        name, export = line.split("\t", 1)
        if name.startswith("seq::"):
            alias = name.split("::", 1)[1].split("(", 1)[0]
            selectors.append(f"{alias}={export}")
    assert len(selectors) == 3, listed
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "array.thdmeta",
        *profile, "--cpp-array", *selectors, *flags)
    metadata = (work / "array.thdmeta").read_text(encoding="utf-8")
    assert metadata.startswith("thava-c-abi 30\n"), metadata
    for i in (1, 2, 3):
        assert f"array32:{i} array32:{i}" in metadata, metadata

    (work / "main.thv").write_text("""@cattach "array.thdmeta" as "seq"
<lst> first = seq.increment([-2])
<lst> second = seq.reverse([12, -44])
<lst> source = [17, -3, 80]
<lst> third = seq.rotate(source)
<lst> nested = seq.rotate(seq.rotate(source))
cons.out(first[0], second[0], second[1], third[0], third[1], third[2])
cons.out(nested[0], nested[1], nested[2])
try {
    seq.rotate([1, 2])
} except RuntimeError {
    cons.out("length caught")
}
try {
    seq.increment([2147483648])
} except RuntimeError {
    cons.out("range caught")
}
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"array-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "-1 -44 12 80 17 -3\n-3 80 17\nlength caught\nrange caught", (opt, actual)
    print("C21 std::array<int, N> list round trips PASS -O0/-O3", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--mingw", action="store_true")
    parser.add_argument("--clang-resource-dir", type=Path)
    args = parser.parse_args()
    ctypes.windll.kernel32.SetErrorMode(3)
    with tempfile.TemporaryDirectory(prefix="thava-abi-tls-") as temp:
        compiler, converter = args.compiler.resolve(), args.converter.resolve()
        verify(Path(temp), compiler, converter, args.mingw)
        string_lifetime(Path(temp) / "string", compiler, converter, args.mingw, args.clang_resource_dir)
        array_lists(Path(temp) / "array", compiler, converter, args.mingw, args.clang_resource_dir)


if __name__ == "__main__":
    main()
