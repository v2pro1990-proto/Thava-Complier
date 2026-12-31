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


def string_lifetime(work, compiler, converter, mingw, resource_dir, debug_msvc=False, legacy_gnu=False):
    work.mkdir()
    header = """#include <string>
namespace probe {
__declspec(dllexport) std::string make(const char* p);
__declspec(dllexport) unsigned length(const std::string& p);
__declspec(dllexport) const char* data(const std::string& p);
}
"""
    layout = ""
    if legacy_gnu:
        layout = "static_assert(_GLIBCXX_USE_CXX11_ABI == 0 && sizeof(std::string) == 8);\n"
    if debug_msvc:
        layout = "static_assert(_ITERATOR_DEBUG_LEVEL == 2 && sizeof(std::string) == 40);\n"
        # Older libclang may parse the newer MSVC debug STL without this builtin.
        header = """#ifdef __clang__
#if !__has_builtin(__builtin_verbose_trap)
#define __builtin_verbose_trap(...) __builtin_trap()
#endif
#endif
""" + header
    (work / "fixture.hpp").write_text(header + layout, encoding="utf-8")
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
    if debug_msvc:
        if not clang_flags:
            clang_flags = ["--"]
        clang_flags.extend(["-D_DEBUG", "-D_DLL", "-D_MT", "-D_ITERATOR_DEBUG_LEVEL=2"])
    if legacy_gnu:
        clang_flags.append("-D_GLIBCXX_USE_CXX11_ABI=0")
    lifetime_dll = "./fixture.dll"
    if mingw:
        gxx = shutil.which("g++")
        assert gxx, "MinGW-w64 g++ not found"
        lifetime_dll = str(Path(gxx).resolve().with_name("libstdc++-6.dll"))
        assert Path(lifetime_dll).is_file(), lifetime_dll
        run(work, "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            *(["-D_GLIBCXX_USE_CXX11_ABI=0"] if legacy_gnu else []),
            "-shared", "fixture.cpp", "-o", "fixture.dll")
    else:
        run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/wd4251", "/MDd" if debug_msvc else "/MD",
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
    case = "F18 legacy GNU STL" if legacy_gnu else "F19 MSVC debug STL" if debug_msvc else "C20"
    print(f"{case} std::string copy and destruction PASS -O0/-O3", flush=True)


def msvc_avx_lifetime(work, compiler, converter, resource_dir):
    work.mkdir()
    (work / "fixture.hpp").write_text("""#include <immintrin.h>
namespace avx_lifetime {
struct WidePair { __m256 first, second; };
struct Ticket {
    int value;
    explicit Ticket(int n) : value(n) {}
    __declspec(dllexport) ~Ticket();
};
__declspec(dllexport) Ticket __vectorcall create(int tag, WidePair pair);
__declspec(dllexport) int value(const Ticket& ticket);
__declspec(dllexport) int destroyed();
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
namespace avx_lifetime {
static int last_destroyed;
Ticket::~Ticket() { last_destroyed = value; }
Ticket __vectorcall create(int tag, WidePair pair) {
    float first[8], second[8];
    _mm256_storeu_ps(first, pair.first);
    _mm256_storeu_ps(second, pair.second);
    last_destroyed = 0;
    return Ticket(tag + 2 * static_cast<int>(first[7]) + 3 * static_cast<int>(second[6]));
}
int value(const Ticket& ticket) { return ticket.value; }
int destroyed() { return last_destroyed; }
}
""", encoding="utf-8")
    run(work, "cl", "/nologo", "/std:c++17", "/arch:AVX", "/O2", "/W4", "/WX",
        "/MD", "/EHsc", "/LD", "fixture.cpp", "/Fe:fixture.dll")
    flags = stl_flags(work, False, resource_dir)
    listed = output(work, converter, "--list-cpp", "fixture.hpp", "./fixture.dll", *flags)
    symbols = dict(line.split("\t", 1) for line in listed.splitlines())
    selectors = []
    for name, symbol in symbols.items():
        for prefix, alias in (("create(", "create"), ("value(", "value"),
                              ("destroyed(", "destroyed"), ("Ticket::~Ticket(", "drop")):
            if name.startswith("avx_lifetime::" + prefix):
                selectors.append(f"{alias}={symbol}")
    assert len(selectors) == 4, listed
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "wide.thdmeta",
        "--cpp-value", "create", *selectors, *flags)
    (work / "wide.thv").write_text("""@cattach "wide.thdmeta" as "wide"
<__m256> a = __m256(1, 2, 3, 4, 5, 6, 7, 8)
<__m256> b = __m256(10, 20, 30, 40, 50, 60, 70, 80)
<WidePair> pair = WidePair(a, b)
<int64> ticket = clib.alloc(wide.create_result_size)
wide.create(ticket, 5, pair)
cons.out(wide.value(ticket), wide.destroyed())
wide.drop(ticket)
cons.out(wide.destroyed())
clib.free(ticket)
""", encoding="utf-8")
    avx = bool(ctypes.windll.kernel32.IsProcessorFeaturePresent(39))
    for opt in ("-O0", "-O3"):
        exe = f"wide-{opt[1:]}.exe"
        compile_thava(work, compiler, "wide.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        if avx:
            actual = output(work, str(work / exe))
            assert actual == "231 0\n231", (opt, actual)
        else:
            guarded = subprocess.run([str(work / exe)], cwd=work, text=True, capture_output=True)
            assert guarded.returncode == 1 and "requires AVX support" in guarded.stdout, guarded
    print("F06 MSVC HVA-256 and C++ lifetime " + ("PASS -O0/-O3" if avx else "AVX guard only"), flush=True)


def msvc_general_member(work, compiler, converter):
    work.mkdir()
    (work / "fixture.hpp").write_text("""struct Root { int value; int score(int n) const; };
struct Prefix { long long prefix; };
struct General;
using Member = int (General::*)(int) const;
static_assert(sizeof(Member) == 24);
struct General : Prefix, virtual Root {
    int own;
    __declspec(dllexport) int score(int n) const;
};
extern "C" __declspec(dllexport) const General* owner();
extern "C" __declspec(dllexport) const void* member(int use_base);
extern "C" __declspec(dllexport) int reference(int use_base, int n);
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#include <cstring>
#include <cstddef>
struct MemberWords {
    int (Root::*target)(int) const;
    int offset, vbptr, vdisp;
};
static_assert(sizeof(MemberWords) == sizeof(Member) && sizeof(MemberWords::target) == 8);
static_assert(offsetof(MemberWords, vbptr) == 12 && offsetof(MemberWords, vdisp) == 16);
int Root::score(int n) const { return value * 10 + n; }
int General::score(int n) const { return own * 10 + n; }
const General* owner() {
    static const General g = [] { General item{}; item.own = 3; item.value = 7; return item; }();
    return &g;
}
const void* member(int use_base) {
    static const Member direct = &General::score;
    // MSVC does not express a conversion through a virtual base in C++.
    // Compare against the C++ typed call using the MSVC general representation.
    static const Member virtual_base = [] {
        const MemberWords words{&Root::score, 0, sizeof(Prefix), 4};
        Member result;
        std::memcpy(&result, &words, sizeof(result));
        return result;
    }();
    return use_base ? &virtual_base : &direct;
}
int reference(int use_base, int n) {
    return (owner()->**static_cast<const Member*>(member(use_base)))(n);
}
""", encoding="utf-8")
    run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/MD",
        "/EHsc", "/LD", "fixture.cpp", "/Fe:fixture.dll")
    listed = output(work, converter, "--list-cpp", "fixture.hpp", "./fixture.dll")
    score, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("General::score(")]
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "general.thdmeta",
        "--cpp-member", "score=general", f"score={score}", "owner", "member", "reference")
    (work / "general.thv").write_text("""@cattach "general.thdmeta" as "abi"
<int64> obj = abi.owner()
cons.out(abi.score(obj, abi.member(0), 1), abi.reference(0, 1))
cons.out(abi.score(obj, abi.member(1), 2), abi.reference(1, 2))
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"general-{opt[1:]}.exe"
        compile_thava(work, compiler, "general.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "31 31\n72 72", (opt, actual)
    print("F07 MSVC general 24-byte PMF PASS -O0/-O3", flush=True)


def msvc_vtordisp(work, compiler, converter):
    work.mkdir()
    (work / "fixture.hpp").write_text("""struct Virtual {
    __declspec(dllexport) virtual int score() const;
};
using Callback = int (*)(const Virtual*);
extern "C" __declspec(dllexport) int during_lifetime(Callback callback);
extern "C" __declspec(dllexport) int reference();
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#include <cstring>
static int during_construction, during_destruction;
int Virtual::score() const { return -100; }
static int get_vtordisp(const Virtual* base) {
    int result;
    std::memcpy(&result, reinterpret_cast<const char*>(base) - sizeof(result), sizeof(result));
    return result;
}
struct Middle : virtual Virtual {
    Callback cb;
    int payload = 37;
    explicit Middle(Callback callback) : cb(callback) {
        during_construction = get_vtordisp(this) ? cb(this) : -1;
    }
    ~Middle() {
        payload = 43;
        during_destruction = get_vtordisp(this) ? cb(this) : -1;
    }
    int score() const override { return payload; }
};
struct Complete : Middle {
    long long padding[8]{};
    using Middle::Middle;
    int score() const override { return -200; }
};
int during_lifetime(Callback callback) {
    { Complete object(callback); }
    return 100 * during_construction + during_destruction;
}
__declspec(noinline) static int call(const Virtual* base) { return base->score(); }
int reference() { return during_lifetime(call); }
""", encoding="utf-8")
    run(work, "cl", "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/MD", "/vd2",
        "/EHsc", "/LD", "fixture.cpp", "/Fe:fixture.dll")
    listed = output(work, converter, "--list-cpp", "fixture.hpp", "./fixture.dll")
    score, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("Virtual::score(")]
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "lifetime.thdmeta",
        "--cpp-virtual", f"score=0:{score}", "--function-type", "Callback", "during_lifetime", "reference")
    (work / "lifetime.thv").write_text("""@cattach "lifetime.thdmeta" as "abi"
<int> func call(<int64> base) {
    return abi.score(base)
}
cons.out(abi.during_lifetime(call), abi.reference())
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"lifetime-{opt[1:]}.exe"
        compile_thava(work, compiler, "lifetime.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "3743 3743", (opt, actual)
    print("F20 MSVC vtordisp in construction and destruction PASS -O0/-O3", flush=True)


def gnu_hidden_catch(work, compiler, converter):
    work.mkdir()
    tools = Path(__file__).resolve().parents[1] / "tools"
    (work / "fixture.hpp").write_text("""using Action = int (*)();
extern "C" {
__declspec(dllexport) int hidden_origin();
__declspec(dllexport) void mark() noexcept;
__declspec(dllexport) int run_action(Action callback) noexcept;
__declspec(dllexport) int guarded_origin() noexcept;
__declspec(dllexport) int state() noexcept;
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#include "cattach_exception_guard.hpp"
static int trace;
struct Local { ~Local() { trace = trace * 10 + 1; } };
int hidden_origin() { Local local; throw 24; }
void mark() noexcept { trace = trace * 10 + 2; }
int run_action(Action callback) noexcept {
    trace = 0;
    try { return callback(); }
    catch (int value) { return value; }
}
int guarded_origin() noexcept { return thava::cppGuard([] { hidden_origin(); }); }
int state() noexcept { return trace * 10 + std::uncaught_exceptions(); }
""", encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "-I", tools, "-static-libstdc++", "-static-libgcc", "fixture.cpp", "-o", "fixture.dll")
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "hidden.thdmeta",
        "--mingw", "--cpp-private-eh", "hidden_origin", "mark", "run_action", "state")
    run(work, "strip", "--strip-all", "-o", "stripped.dll", "fixture.dll")
    names = ("hidden_origin", "mark", "run_action", "state")
    run(work, converter, "win-x64", "fixture.hpp", "./stripped.dll", "stripped.thdmeta",
        "--mingw", "--cpp-private-eh-symbols", "./fixture.dll", *names)
    missing = run(work, converter, "win-x64", "fixture.hpp", "./stripped.dll", "missing.thdmeta",
                  "--mingw", "--cpp-private-eh", *names, ok=False)
    assert missing.returncode and "unstripped PE symbol table" in missing.stderr, missing
    changed = (work / "fixture.cpp").read_text(encoding="utf-8").replace("throw 24", "throw 25")
    (work / "other.cpp").write_text(changed, encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-static-libstdc++", "-static-libgcc",
        "-I", tools, "other.cpp", "-o", "other.dll")
    wrong = run(work, converter, "win-x64", "fixture.hpp", "./stripped.dll", "wrong.thdmeta",
                "--mingw", "--cpp-private-eh-symbols", "./other.dll", *names, ok=False)
    assert wrong.returncode and "does not match" in wrong.stderr, wrong
    metadata = (work / "hidden.thdmeta").read_text(encoding="utf-8")
    private = next(line for line in metadata.splitlines() if line.startswith("gnu-private-eh "))
    stale = private.split()
    stale[3] = str(int(stale[3]) ^ 1)
    (work / "stale.thdmeta").write_text(metadata.replace(private, " ".join(stale)), encoding="utf-8")
    source = """@cattach "METADATA.thdmeta" as "abi"
<int> func leaf() {
    defer abi.mark()
    return abi.hidden_origin()
}
<int> func catch_native() {
    try {
        return leaf()
    } except RuntimeError {
        return -1
    }
}
cons.out(abi.run_action(catch_native), abi.state())
"""
    for sidecar, expected in (("hidden", "-1 120"), ("stripped", "-1 120"), ("stale", "24 120")):
        (work / "main.thv").write_text(source.replace("METADATA", sidecar), encoding="utf-8")
        for opt in ("-O0", "-O3"):
            exe = f"{sidecar}-{opt[1:]}.exe"
            compile_thava(work, compiler, "main.thv", "--target", "win-x64", "--native", opt, "-o", exe)
            actual = output(work, str(work / exe))
            assert actual == expected, (sidecar, opt, actual)
    guard_args = (converter, "win-x64", "fixture.hpp", "./stripped.dll", "guarded.thdmeta",
                  "--mingw", "--all-exports", "--skip-unsupported", "--cpp-guard")
    for guard, diagnostic in (
        ("missing_guard", "requires a selected C declaration"),
        ("hidden_origin", "requires an extern C fixed int function declared noexcept"),
    ):
        failed = run(work, *guard_args, guard, ok=False)
        assert failed.returncode and diagnostic in failed.stderr, failed
        assert not (work / "guarded.thdmeta").exists()
    run(work, *guard_args, "guarded_origin")
    guarded = (work / "guarded.thdmeta").read_text(encoding="utf-8")
    assert "cppguard guarded_origin guarded_origin void" in guarded, guarded
    assert "gnu-private-eh " not in guarded, guarded
    (work / "guarded.thv").write_text("""@cattach "guarded.thdmeta" as "abi"
try {
    abi.guarded_origin()
} except RuntimeError as message {
    cons.out(message)
}
cons.out(abi.state())
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"guarded-{opt[1:]}.exe"
        compile_thava(work, compiler, "guarded.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "C++ DLL reported an unknown exception.\n10", (opt, actual)
    print("F14 static GNU catch, stripped DLL, stale metadata and guard fallback PASS -O0/-O3", flush=True)


def gnu_sysv(work, compiler, converter):
    work.mkdir()
    # Interleave argument classes and exhaust both independent register banks.
    pairs = [("int", f"a{i}") for i in range(8)] + [("double", f"d{i}") for i in range(10)]
    pairs = [item for group in zip(pairs[:8], pairs[8:16]) for item in group] + pairs[16:]
    args = ", ".join(f"{kind} {name}" for kind, name in pairs)
    decl = "__declspec(dllexport) double __attribute__((sysv_abi)) mix"
    (work / "fixture.hpp").write_text(f"namespace probe {{ {decl}({args}) noexcept; }}\n", encoding="utf-8")
    body = " + ".join(f"{i + 1} * {name}" for i, (_, name) in enumerate(pairs))
    (work / "fixture.cpp").write_text(
        f'#include "fixture.hpp"\nnamespace probe {{ {decl}({args}) noexcept {{ return {body}; }} }}\n',
        encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "fixture.cpp", "-o", "fixture.dll")
    listed = output(work, converter, "--list-cpp", "--mingw", "fixture.hpp", "./fixture.dll")
    symbol, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("probe::mix(")]
    run(work, converter, "win-x64", "fixture.hpp", "./fixture.dll", "sysv.thdmeta", "--mingw", f"mix={symbol}")
    metadata = (work / "sysv.thdmeta").read_text(encoding="utf-8")
    assert f"gnusysvfn mix {symbol} f64 " in metadata, metadata
    values = [i + (0.25 if kind == "double" else 0) for i, (kind, _) in enumerate(pairs, 1)]
    expected = str(sum(i * value for i, value in enumerate(values, 1)))
    (work / "sysv.thv").write_text(
        '@cattach "sysv.thdmeta" as "probe"\ncons.out(probe.mix(' + ", ".join(map(str, values)) + "))\n",
        encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"sysv-{opt[1:]}.exe"
        compile_thava(work, compiler, "sysv.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert float(actual) == float(expected), (opt, actual, expected)
    (work / "var.hpp").write_text(
        "namespace probe { __declspec(dllexport) double __attribute__((sysv_abi)) "
        "variadic(int count, ...) noexcept; }\n", encoding="utf-8")
    (work / "var.cpp").write_text("""#include "var.hpp"
namespace probe {
double __attribute__((sysv_abi)) variadic(int count, ...) noexcept {
    __builtin_sysv_va_list args;
    __builtin_sysv_va_start(args, count);
    double result = 0;
    for (int i = 0; i < count; ++i) {
        const double value = __builtin_va_arg(args, double);
        const int factor = __builtin_va_arg(args, int);
        result += value * factor;
    }
    __builtin_sysv_va_end(args);
    return result;
}
}
""", encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "var.cpp", "-o", "var.dll")
    listed = output(work, converter, "--list-cpp", "--mingw", "var.hpp", "./var.dll")
    symbol, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("probe::variadic(")]
    run(work, converter, "win-x64", "var.hpp", "./var.dll", "var.thdmeta", "--mingw", f"mix={symbol}")
    assert (work / "var.thdmeta").read_text(encoding="utf-8").startswith("thava-c-abi 36\n")
    variadic_values = ", ".join(f"{i}.5, {i}" for i in range(1, 11))
    (work / "var.thv").write_text(
        f'@cattach "var.thdmeta" as "abi"\ncons.out(abi.mix(10, {variadic_values}))\n', encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"var-{opt[1:]}.exe"
        compile_thava(work, compiler, "var.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        assert float(output(work, str(work / exe))) == 412.5
    cb_signature = ", ".join(kind for kind, _ in pairs)
    cb_decl = "__declspec(dllexport) double __attribute__((sysv_abi)) invoke(ProbeCallback callback) noexcept"
    (work / "callback.hpp").write_text(
        f"using ProbeCallback = double (__attribute__((sysv_abi)) *)({cb_signature}) noexcept;\n"
        f"namespace probe {{ {cb_decl}; }}\n", encoding="utf-8")
    numeric_args = ", ".join(map(str, values))
    (work / "callback.cpp").write_text(
        f'#include "callback.hpp"\nnamespace probe {{ {cb_decl} {{ return callback({numeric_args}); }} }}\n',
        encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "callback.cpp", "-o", "callback.dll")
    listed = output(work, converter, "--list-cpp", "--mingw", "callback.hpp", "./callback.dll")
    symbol, = [line.split("\t", 1)[1] for line in listed.splitlines() if line.startswith("probe::invoke(")]
    run(work, converter, "win-x64", "callback.hpp", "./callback.dll", "callback.thdmeta", "--mingw",
        "--function-type", "ProbeCallback", f"invoke={symbol}")
    assert (work / "callback.thdmeta").read_text(encoding="utf-8").startswith("thava-c-abi 36\n")
    thava_args = ", ".join(f"<{'dbl' if kind == 'double' else 'int'}> {name}" for kind, name in pairs)
    (work / "callback.thv").write_text(
        '@cattach "callback.thdmeta" as "abi"\n'
        f'<dbl> func cb({thava_args}) {{\n    return {body}\n}}\n'
        '<ProbeCallback> wrapped = ProbeCallback(cb)\n'
        'cons.out(abi.invoke(wrapped))\n'
        f'cons.out(wrapped.call({numeric_args}))\n', encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"callback-{opt[1:]}.exe"
        compile_thava(work, compiler, "callback.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe)).splitlines()
        assert list(map(float, actual)) == [float(expected), float(expected)], (opt, actual)
    header = """struct Mixed { double x; long long y; };
struct Big { long long x, y, z; };
namespace probe {
#define ABI __declspec(dllexport) __attribute__((sysv_abi))
ABI Mixed mixed(Mixed value, int tag) noexcept;
ABI double spill(int a, int b, int c, int d, int e, int f, Mixed value, double tail) noexcept;
ABI Big big(Big value, int delta) noexcept;
#undef ABI
}
"""
    (work / "record.hpp").write_text(header, encoding="utf-8")
    (work / "record.cpp").write_text("""#include "record.hpp"
namespace probe {
Mixed __attribute__((sysv_abi)) mixed(Mixed value, int tag) noexcept {
    return {value.x + tag, value.y - tag};
}
double __attribute__((sysv_abi)) spill(int a, int b, int c, int d, int e, int f,
                                        Mixed value, double tail) noexcept {
    return a + b + c + d + e + f + value.x + 2 * value.y + tail;
}
Big __attribute__((sysv_abi)) big(Big value, int delta) noexcept {
    return {value.x + delta, value.y - delta, 2 * value.z};
}
}
""", encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "record.cpp", "-o", "record.dll")
    listed = output(work, converter, "--list-cpp", "--mingw", "record.hpp", "./record.dll")
    selectors = [name.split("::")[-1].split("(")[0] + "=" + symbol
                 for name, symbol in (line.split("\t", 1) for line in listed.splitlines())
                 if name.startswith("probe::")]
    assert len(selectors) == 3, listed
    run(work, converter, "win-x64", "record.hpp", "./record.dll", "record.thdmeta", "--mingw", *selectors)
    assert (work / "record.thdmeta").read_text(encoding="utf-8").startswith("thava-c-abi 38\n")
    (work / "record.thv").write_text("""@cattach "record.thdmeta" as "abi"
<Mixed> small = abi.mixed(abi.mixed(Mixed(8.5, 10), 2), 5)
cons.out(small.x, small.y)
cons.out(abi.spill(1, 2, 3, 4, 5, 6, small, 0.25))
<Big> large = abi.big(Big(41, 52, 63), 3)
cons.out(large.x, large.y, large.z)
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"record-{opt[1:]}.exe"
        compile_thava(work, compiler, "record.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "15.5 3\n42.75\n44 49 126", (opt, actual)
    print("F17 GNU sysv_abi direct, variadic, callback and flat record PASS -O0/-O3", flush=True)



def gnu_sysv_extended(work, compiler, converter):
    work.mkdir()
    header = """struct Prefix { double x; };
struct Nested { Prefix prefix; int tag; };
union Choice { double real; long long integer; };
union SseChoice { double real; float scalar; };
struct __attribute__((packed)) Packed { unsigned char tag; int value; };
using Register = Nested (__attribute__((sysv_abi)) *)(Choice, Nested) noexcept;
using Aggregate = Packed (__attribute__((sysv_abi)) *)(int, int, int, int, int,
                                                        Nested, Choice, Packed) noexcept;
using Variadic = Packed (__attribute__((sysv_abi)) *)(int, Nested, Packed, ...) noexcept;
namespace probe {
#define ABI __declspec(dllexport) __attribute__((sysv_abi))
ABI Nested nested(Nested value, Choice change) noexcept;
ABI Choice integer_union(Choice value, int delta) noexcept;
ABI SseChoice sse_union(SseChoice value, double delta) noexcept;
ABI Packed packed(Packed value, int delta) noexcept;
ABI Packed invoke_aggregate(Aggregate callback) noexcept;
ABI Packed invoke_variadic(Variadic callback, int count) noexcept;
__declspec(dllexport) int read_args(void* address, int count) noexcept;
#undef ABI
}
"""
    source = """#include "extended.hpp"
namespace probe {
Nested __attribute__((sysv_abi)) nested(Nested value, Choice change) noexcept {
    return {{value.prefix.x + 0.5}, value.tag + static_cast<int>(change.integer)};
}
Choice __attribute__((sysv_abi)) integer_union(Choice value, int delta) noexcept {
    Choice result{};
    result.real = value.real + delta;
    return result;
}
SseChoice __attribute__((sysv_abi)) sse_union(SseChoice value, double delta) noexcept {
    SseChoice result{};
    result.real = value.real + delta;
    return result;
}
Packed __attribute__((sysv_abi)) packed(Packed value, int delta) noexcept {
    return {value.tag, value.value + delta};
}
Packed __attribute__((sysv_abi)) invoke_aggregate(Aggregate callback) noexcept {
    Choice change{};
    change.integer = 9;
    return callback(1, 2, 3, 4, 5, {{12.5}, 21}, change, {7, 41});
}
int read_args(void* address, int count) noexcept {
    auto& args = *static_cast<__builtin_sysv_va_list*>(address);
    int total = 0;
    for (int i = 0; i < count; ++i) {
        const double real = __builtin_va_arg(args, double);
        const int integer = __builtin_va_arg(args, int);
        total += static_cast<int>(real * 2) * integer;
    }
    return total;
}
Packed __attribute__((sysv_abi)) invoke_variadic(Variadic callback, int count) noexcept {
    const Nested fixed{{5.5}, 13};
    const Packed memory{3, 17};
    if (count == 1) return callback(count, fixed, memory, 2.5, 19);
    return callback(count, fixed, memory, 1.5, 1, 2.5, 2, 3.5, 3, 4.5, 4, 5.5, 5,
                    6.5, 6, 7.5, 7, 8.5, 8, 9.5, 9, 10.5, 10);
}
}
"""
    reference = """#include "extended.hpp"
#include <cstdio>
Packed __attribute__((sysv_abi)) aggregate(int a, int b, int c, int d, int e,
                                           Nested value, Choice change, Packed memory) noexcept {
    return {memory.tag, memory.value + a + b + c + d + e + value.tag +
                       static_cast<int>(value.prefix.x) + static_cast<int>(change.integer)};
}
Packed __attribute__((sysv_abi)) variadic(int count, Nested fixed, Packed memory, ...) noexcept {
    __builtin_sysv_va_list args;
    __builtin_sysv_va_start(args, memory);
    const auto sum = probe::read_args(args, count);
    __builtin_sysv_va_end(args);
    return {memory.tag, memory.value + fixed.tag + static_cast<int>(fixed.prefix.x) + sum};
}
int main() {
    Choice choice{};
    choice.integer = 9;
    const auto nested = probe::nested({{2.75}, 10}, choice);
    std::printf("%g %d\\n", nested.prefix.x, nested.tag);
    const auto via_registers = probe::nested({{1.25}, 4}, choice);
    std::printf("%g %d\\n", via_registers.prefix.x, via_registers.tag);
    choice.real = 7.25;
    SseChoice sse{};
    sse.real = 3.5;
    std::printf("%g %g\\n", probe::integer_union(choice, 2).real, probe::sse_union(sse, 1.25).real);
    for (const Packed value : {probe::packed({4, 30}, 12), probe::invoke_aggregate(aggregate),
                               probe::invoke_variadic(variadic, 1), probe::invoke_variadic(variadic, 10),
                               variadic(1, {{5.5}, 13}, {3, 17}, 2.5, 19)})
        std::printf("%u %d\\n", static_cast<unsigned>(value.tag), value.value);
}
"""
    for name, contents in (("extended.hpp", header), ("extended.cpp", source),
                           ("reference.cpp", "#include <initializer_list>\n" + reference)):
        (work / name).write_text(contents, encoding="utf-8")
    cxx = ("g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror")
    run(work, *cxx, "-shared", "extended.cpp", "-o", "extended.dll")
    run(work, *cxx, "reference.cpp", "extended.cpp", "-o", "reference.exe")
    expected = output(work, str(work / "reference.exe"))
    listing = output(work, converter, "--list-cpp", "--mingw", "extended.hpp", "./extended.dll")
    selectors = [name.split("::")[-1].split("(")[0] + "=" + symbol
                 for name, symbol in (line.split("\t", 1) for line in listing.splitlines())
                 if name.startswith("probe::")]
    assert len(selectors) == 7, listing
    run(work, converter, "win-x64", "extended.hpp", "./extended.dll", "extended.thdmeta", "--mingw",
        "--function-type", "Register", "--function-type", "Aggregate", "--function-type", "Variadic", *selectors)
    metadata = (work / "extended.thdmeta").read_text(encoding="utf-8")
    assert metadata.startswith("thava-c-abi 38\n"), metadata
    assert "fntype Aggregate fnsys:record:Packed," in metadata, metadata
    assert "fntype Variadic fnsva:record:Packed," in metadata, metadata
    (work / "extended.thv").write_text("""@cattach "extended.thdmeta" as "abi"
<Packed> func aggregate(<int> a, <int> b, <int> c, <int> d, <int> e,
                        <Nested> value, <Choice> change, <Packed> memory) {
    return Packed(memory.tag, memory.value + a + b + c + d + e + value.tag +
                   <int>value.prefix.x + change.integer)
}
<Packed> func variadic(<int> count, <Nested> fixed, <Packed> memory, <int64> args) {
    return Packed(memory.tag, memory.value + fixed.tag + <int>fixed.prefix.x + abi.read_args(args, count))
}
<Choice> choice = Choice()
choice.integer = 9
<Nested> value = abi.nested(Nested(Prefix(2.75), 10), choice)
cons.out(value.prefix.x, value.tag)
<Nested> func registerCallback(<Choice> change, <Nested> input) {
    return abi.nested(input, change)
}
<Register> throughRegisters = Register(registerCallback)
<Nested> viaRegisters = throughRegisters.call(choice, Nested(Prefix(1.25), 4))
cons.out(viaRegisters.prefix.x, viaRegisters.tag)
choice.real = 7.25
<SseChoice> sse = SseChoice()
sse.real = 3.5
<Choice> integerResult = abi.integer_union(choice, 2)
<SseChoice> sseResult = abi.sse_union(sse, 1.25)
cons.out(integerResult.real, sseResult.real)
<Packed> packed = abi.packed(Packed(4, 30), 12)
cons.out(packed.tag, packed.value)
<Aggregate> aggregateCallback = Aggregate(aggregate)
<Packed> aggregateResult = abi.invoke_aggregate(aggregateCallback)
cons.out(aggregateResult.tag, aggregateResult.value)
<Variadic> variadicCallback = Variadic(variadic)
<Packed> first = abi.invoke_variadic(variadicCallback, 1)
<Packed> second = abi.invoke_variadic(variadicCallback, 10)
cons.out(first.tag, first.value)
cons.out(second.tag, second.value)
<Packed> selfCall = variadicCallback.call(1, Nested(Prefix(5.5), 13), Packed(3, 17), 2.5, 19)
cons.out(selfCall.tag, selfCall.value)
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"extended-{opt[1:]}.exe"
        compile_thava(work, compiler, "extended.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == expected, (opt, actual, expected)
    print("F17 nested POD, unions, aggregate and variadic callbacks match MinGW-w64 -O0/-O3", flush=True)


def gnu_virtuals(work, compiler, converter):
    work.mkdir()
    (work / "fixture.hpp").write_text("""namespace special {
struct __declspec(dllexport) Base {
    virtual int score(int) const;
    virtual ~Base();
};
__declspec(dllexport) Base* create(void* storage);
__declspec(dllexport) int state();
}
""", encoding="utf-8")
    (work / "fixture.cpp").write_text("""#include "fixture.hpp"
#include <new>
namespace special {
int trail;
int Base::score(int n) const { return n + 1; }
Base::~Base() { trail = trail * 10 + 2; }
struct Derived final : Base {
    int score(int n) const override { return n + 41; }
    ~Derived() override { trail = 1; }
};
static_assert(sizeof(Derived) <= 32 && alignof(Derived) <= 8);
Base* create(void* storage) { trail = 0; return new (storage) Derived; }
int state() { return trail; }
}
""", encoding="utf-8")
    run(work, "g++", "-shared", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
        "fixture.cpp", "-o", "fixture.dll")
    args = (converter, "win-x64", "fixture.hpp", "./fixture.dll")
    score = "_ZNK7special4Base5scoreEi"
    drop = "_ZN7special4BaseD1Ev"
    run(work, *args, "virtual.thdmeta", "--mingw",
        "--cpp-virtual", f"score={score}", "--cpp-virtual", f"drop=1:{drop}",
        "create=_ZN7special6createEPv", "state=_ZN7special5stateEv")
    metadata = (work / "virtual.thdmeta").read_text(encoding="utf-8")
    assert f"gnucppvirtual score {score} 0 " in metadata and f"gnucppvirtual drop {drop} 1 " in metadata, metadata
    wrong = subprocess.run([*args, "bad.thdmeta", "--mingw", "--cpp-virtual", f"score=1:{score}"],
                           cwd=work, text=True, capture_output=True)
    assert wrong.returncode and "vtable slot" in wrong.stderr, wrong
    (work / "virtual.thv").write_text("""@cattach "virtual.thdmeta" as "abi"
<int64> storage = clib.alloc(32)
<int64> obj = abi.create(storage)
cons.out(abi.score(obj, 1))
abi.drop(obj)
cons.out(abi.state())
clib.free(storage)
""", encoding="utf-8")
    for opt in ("-O0", "-O3"):
        exe = f"virtual-{opt[1:]}.exe"
        compile_thava(work, compiler, "virtual.thv", "--target", "win-x64", "--native", opt, "-o", exe)
        actual = output(work, str(work / exe))
        assert actual == "42\n12", (opt, actual)
    print("F15/F16 MinGW virtual destructor and inferred slot PASS -O0/-O3", flush=True)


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
        if args.mingw:
            gnu_virtuals(Path(temp) / "gnu-virtuals", compiler, converter)
            gnu_sysv(Path(temp) / "gnu-sysv", compiler, converter)
            gnu_sysv_extended(Path(temp) / "gnu-sysv-extended", compiler, converter)
            gnu_hidden_catch(Path(temp) / "gnu-hidden", compiler, converter)
            string_lifetime(Path(temp) / "string-legacy", compiler, converter, True,
                            args.clang_resource_dir, legacy_gnu=True)
        else:
            from cattach_win64_matrix import verify_msvc24
            verify_msvc24(compiler, converter, Path(temp))
            msvc_avx_lifetime(Path(temp) / "avx-lifetime", compiler, converter, args.clang_resource_dir)
            msvc_general_member(Path(temp) / "general-member", compiler, converter)
            msvc_vtordisp(Path(temp) / "vtordisp", compiler, converter)
            string_lifetime(Path(temp) / "string-alternate", compiler, converter, False,
                            args.clang_resource_dir, debug_msvc=True)
        array_lists(Path(temp) / "array", compiler, converter, args.mingw, args.clang_resource_dir)


if __name__ == "__main__":
    main()
