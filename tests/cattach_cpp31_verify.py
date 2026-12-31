import argparse
import ctypes
from pathlib import Path
import tempfile

from cattach_cpp26_verify import compile_thava, output, run

HEADER = """namespace lab {
struct __declspec(dllexport) Tracked {
    int value;
    explicit Tracked(int);
    Tracked(const Tracked&);
    Tracked(Tracked&&);
    ~Tracked() noexcept;
};
__declspec(dllexport) Tracked make();
__declspec(dllexport) int take(Tracked);
__declspec(dllexport) void reset(int);
__declspec(dllexport) int trace();
}
"""
SOURCE = """#include "fixture.hpp"
namespace lab {
static int log_value, mode;
static void log(int value) { log_value = log_value * 10 + value; }
Tracked::Tracked(int n) : value(n) { log(1); }
Tracked::Tracked(const Tracked& from) : value(from.value) {
    log(2);
    if (mode == 3) throw 13;
}
Tracked::Tracked(Tracked&& from) : value(from.value) {
    log(3);
    if (mode == 1) throw 11;
    from.value = -1;
}
Tracked::~Tracked() noexcept { log(4); }
Tracked make() {
    if (mode == 2) { log(6); throw 12; }
    return Tracked(7);
}
int take(Tracked value) {
    log(5);
    if (mode == 4) throw 14;
    return value.value;
}
void reset(int next) { log_value = 0; mode = next; }
int trace() { return log_value; }
}
"""

PROGRAM = """@cattach "abi.thdmeta" as "abi"
<int64> source = clib.alloc(abi.make_result_size)
abi.make(source)
abi.reset(0)
cons.out(abi.take(source), abi.trace())
abi.reset(0)
cons.out(abi.take(abi.make()), abi.trace())
abi.reset(1)
try {
    abi.take_move(source)
} except RuntimeError {
    cons.out(abi.trace())
}
abi.reset(2)
try {
    abi.take(abi.make())
} except RuntimeError {
    cons.out(abi.trace())
}
abi.reset(3)
try {
    abi.take(source)
} except RuntimeError {
    cons.out(abi.trace())
}
abi.reset(4)
try {
    abi.take(abi.make())
} except RuntimeError {
    cons.out(abi.trace())
}
abi.reset(0)
cons.out(abi.take_move(source), abi.trace())
abi.reset(0)
abi.drop(source)
clib.free_mem(source)
cons.out(abi.trace())
"""

def verify(work, compiler, converter, mingw):
    (work / "fixture.hpp").write_text(HEADER, encoding="utf-8")
    (work / "fixture.cpp").write_text(SOURCE, encoding="utf-8")
    if mingw:
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/EHsc", "/MD",
            "/LD", "fixture.cpp", "/Fe:fixture.dll")
    profile = ["--mingw"] if mingw else []
    listed = output(work, converter, "--list-cpp", *profile, "fixture.hpp", "./fixture.dll")
    exports = [line.split("\t", 1) for line in listed.splitlines()]
    chosen = {}
    for alias, spelling in [
        ("make", "make("), ("take", "take("), ("reset", "reset("), ("trace", "trace("),
        ("copy", "Tracked::Tracked(const"), ("move", "Tracked::Tracked(Tracked &&"),
        ("drop", "Tracked::~Tracked("),
    ]:
        matches = [symbol for decl, symbol in exports if decl.startswith("lab::" + spelling)]
        assert len(matches) == 1, (alias, listed)
        chosen[alias] = matches[0]
    chosen["take_move"] = chosen["take"]
    selectors = [f"{name}={symbol}" for name, symbol in chosen.items()]
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "abi.thdmeta", *profile,
        "--cpp-value", "make", "--cpp-value", "take", "--cpp-temporary", "take=make,copy,move,drop",
        "--cpp-value", "take_move", "--cpp-temporary-move", "take_move=make,copy,move,drop", *selectors)
    assert "cpp-temp take copy 4 4 make copy move drop" in (work / "abi.thdmeta").read_text(encoding="utf-8")
    (work / "main.thv").write_text(PROGRAM, encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"temp-{opt[1:]}.exe"
        compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "7 254\n7 154\n3\n6\n2\n154\n7 354\n4", (opt, actual)
    print("C18 C++ temporary lifetime PASS -O0/-O3", flush=True)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--mingw", action="store_true")
    args = parser.parse_args()
    ctypes.windll.kernel32.SetErrorMode(3)
    with tempfile.TemporaryDirectory(prefix="thava-abi-temp-") as temp:
        verify(Path(temp), args.compiler.resolve(), args.converter.resolve(), args.mingw)

if __name__ == "__main__":
    main()
