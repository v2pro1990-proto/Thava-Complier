import argparse
import ctypes
from pathlib import Path
import tempfile

from cattach_cpp26_verify import compile_thava, output, run
from cattach_cpp29_verify import stl_flags

HEADER = """#include <functional>
#include <typeinfo>
namespace lab {
struct Capture {
    int (*invoke)(int, int);
    long long value;
    int operator()(int arg) const { return invoke(arg, static_cast<int>(value)); }
};
__declspec(dllexport) int keep(const std::function<int(int)>&);
__declspec(dllexport) int load(int);
__declspec(dllexport) void reset();
}
extern "C" __declspec(dllexport) const std::type_info* const capture_rtti = &typeid(lab::Capture);
"""
SOURCE = """#include "fixture.hpp"
#include <utility>
namespace lab {
static std::function<int(int)> saved;
int keep(const std::function<int(int)>& f) {
    const auto* target = f.target<Capture>();
    if (!target || target->value < 1 || !target->invoke) return -300;
    saved = f;
    auto moved = std::move(saved);
    saved = std::move(moved);
    return f(4);
}
int load(int arg) { return saved ? saved(arg) : -999; }
void reset() { saved = {}; }
}
"""
PROGRAM = """@cattach "abi.thdmeta" as "abi"
<int> func callback(<int> arg, <int> capture) {
    return arg * 10 + capture
}
<int> capture = 7
cons.out(abi.keep(callback, capture))
capture = 13
cons.out(abi.load(-2))
cons.out(abi.keep(callback, capture))
cons.out(abi.load(8))
abi.reset()
cons.out(abi.load(8))
"""

def verify(work, compiler, converter, mingw, resources, metadata_only):
    (work / "fixture.hpp").write_text(HEADER, encoding="utf-8")
    (work / "fixture.cpp").write_text(SOURCE, encoding="utf-8")
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/EHsc", "/MD",
            "/LD", "fixture.cpp", "/Fe:fixture.dll")
    profile = ["--mingw"] if mingw else []
    flags = stl_flags(work, mingw, resources)
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll", *flags)
    selectors = []
    for line in listed.splitlines():
        label, symbol = line.split("\t", 1)
        if label.startswith(("lab::keep(", "lab::load(", "lab::reset(")):
            alias = label.split("::")[1].split("(", 1)[0]
            selectors.append(f"{alias}={symbol}")
    assert len(selectors) == 3, listed
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "abi.thdmeta",
        *profile, "--cpp-capture", "keep=capture_rtti", *selectors, *flags)
    metadata = (work / "abi.thdmeta").read_text(encoding="utf-8")
    assert "thava-c-abi 32" in metadata and "capture32:capture_rtti" in metadata, metadata
    if metadata_only:
        print(metadata, flush=True)
        return
    (work / "main.thv").write_text(PROGRAM, encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"capture-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        assert (actual := output(work, str(work / exe))) == "47\n-13\n53\n93\n-999", (opt, actual)
    print("D08 captured std::function PASS -O0/-O3", flush=True)

OBSERVER_HEADER = """#include <typeinfo>
namespace lab {
struct __declspec(dllexport) Problem {
    int marker;
    explicit Problem(int);
    Problem(const Problem&) = default;
    Problem(Problem&&) = default;
    ~Problem() noexcept;
    const char* what() const noexcept;
};
using Bridge = void (*)();
__declspec(dllexport) void explode();
__declspec(dllexport) int expect(Bridge);
__declspec(dllexport) int expect_other(Bridge);
__declspec(dllexport) void reset();
__declspec(dllexport) int destructed();
__declspec(dllexport) int same(const void*);
}
extern "C" __declspec(dllexport) const std::type_info* const problem_rtti = &typeid(lab::Problem);
"""
OBSERVER_SOURCE = """#include "fixture.hpp"
namespace lab {
static const Problem* original;
static int destroyed;
static bool other_type;
Problem::Problem(int value) : marker(value) {}
Problem::~Problem() noexcept { ++destroyed; }
const char* Problem::what() const noexcept { return "original-message"; }
void explode() {
    if (other_type) throw 88;
    try {
        throw Problem(117);
    } catch (const Problem& value) {
        original = &value;
        throw;
    }
}
int expect(Bridge run) {
    try {
        run();
        return -3;
    } catch (const Problem& value) {
        return original == &value && value.marker == 117 && destroyed == 0 ? 42 : -1;
    } catch (...) {
        return -2;
    }
}
int expect_other(Bridge run) {
    other_type = true;
    try {
        run();
    } catch (const int& value) {
        other_type = false;
        return value;
    }
    other_type = false;
    return -1;
}
void reset() { destroyed = 0; original = nullptr; other_type = false; }
int destructed() { return destroyed; }
int same(const void* value) { return original == value; }
}
"""
OBSERVER_PROGRAM = """@cattach "abi.thdmeta" as "abi"
<int> func inspect(<int64> address, <str> name, <str> message) {
    cons.out(abi.same(address), clib.peek32(address, 0), name, message)
    return 1
}
<int> func swallow(<int64> address, <str> name, <str> message) {
    cons.out(abi.same(address), clib.peek32(address, 0), name, message)
    return 0
}
func bridge() {
    abi.explode(inspect)
}
abi.reset()
cons.out(abi.explode(swallow), abi.destructed())
abi.reset()
cons.out(abi.expect(bridge), abi.destructed())
cons.out(abi.expect_other(bridge))
"""

def verify_observer(work, compiler, converter, mingw, resources, metadata_only):
    work.mkdir()
    (work / "fixture.hpp").write_text(OBSERVER_HEADER, encoding="utf-8")
    (work / "fixture.cpp").write_text(OBSERVER_SOURCE, encoding="utf-8")
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/EHsc", "/MD",
            "/LD", "fixture.cpp", "/Fe:fixture.dll")
    profile = ["--mingw"] if mingw else []
    flags = stl_flags(work, mingw, resources)
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll", *flags)
    names = {"lab::explode(": "explode", "lab::expect(": "expect", "lab::expect_other(": "expect_other",
             "lab::reset(": "reset",
             "lab::destructed(": "destructed", "lab::same(": "same", "lab::Problem::what(": "what"}
    selectors = []
    for line in listed.splitlines():
        decl, symbol = line.split("\t", 1)
        for prefix, name in names.items():
            if decl.startswith(prefix):
                selectors.append(f"{name}={symbol}")
    assert len(selectors) == len(names), listed
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "abi.thdmeta", *profile,
        "--cpp-observe", "explode=problem_rtti,what", "--function-type", "Bridge", *selectors, *flags)
    metadata = (work / "abi.thdmeta").read_text(encoding="utf-8")
    assert "thava-c-abi 33" in metadata and "cpp-observe explode problem_rtti what" in metadata, metadata
    if metadata_only:
        print(metadata, flush=True)
        return
    (work / "main.thv").write_text(OBSERVER_PROGRAM, encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"observer-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        lines = actual.splitlines()
        assert len(lines) == 5, (opt, actual)
        for line in (lines[0], lines[2]):
            assert line.startswith("1 117 ") and "Problem" in line and line.endswith(" original-message"), (opt, line)
        assert lines[1] == "1 1" and lines[3:] == ["42 1", "88"], (opt, actual)
    print("E09 original C++ exception identity PASS -O0/-O3", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--mingw", action="store_true")
    parser.add_argument("--clang-resource-dir", type=Path)
    parser.add_argument("--metadata-only", action="store_true")
    args = parser.parse_args()
    ctypes.windll.kernel32.SetErrorMode(3)
    with tempfile.TemporaryDirectory(prefix="thava-abi-capture-") as temp:
        verify(Path(temp), args.compiler.resolve(), args.converter.resolve(), args.mingw,
               args.clang_resource_dir, args.metadata_only)
        verify_observer(Path(temp) / "observer", args.compiler.resolve(), args.converter.resolve(), args.mingw,
                        args.clang_resource_dir, args.metadata_only)
