"""Run the Windows x64 ABI fixtures and, optionally, audit installed DLLs."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run
from cattach_cpp_verify import cpp_converter_args
from cattach_cpp19_verify import cpp19_converter_args
from cattach_cpp20_verify import converter_args as cpp20_converter_args
from cattach_cpp22_verify import converter_args as cpp22_converter_args
from cattach_cpp23_verify import converter_args as cpp23_converter_args
from cattach_mingw25_verify import converter_args as mingw25_converter_args, verify as verify_mingw25_calls
from cattach_msvc24_verify import converter_args as msvc24_converter_args, verify as verify_msvc24_calls


TESTS = Path(__file__).resolve().parent
REAL = TESTS / "win64_abi"
MSVC = ["cl.exe", "/nologo", "/O2", "/std:c17", "/MT", "/W4", "/WX"]

GCC_FIXTURES = [
    ("g++", "c++17", "cattach_fixture.cpp", "fixture", "cattach_fixture", "cattach_verify.py", ["win-x64"]),
    ("gcc", "c17", "cattach_record_fixture.c", "record_fixture", "cattach_record_fixture", "cattach_record_verify.py", []),
    ("gcc", "c17", "cattach_layout_fixture.c", "layout_fixture", "cattach_layout_fixture", "cattach_layout_verify.py", []),
]

MSVC_FIXTURES = [
    ("abi12", "abi12_fixture", "THAVA_ABI12_REFERENCE"),
    ("flex", "flex_fixture", "THAVA_FLEX_REFERENCE"),
    ("funcptr", "funcptr_fixture", "THAVA_FUNCPTR_REFERENCE"),
    ("namedptr", "namedptr_fixture", "THAVA_NAMEDPTR_REFERENCE"),
    ("cb16", "cb16_fixture", "THAVA_CB16_REFERENCE"),
    ("cpp", "cpp_fixture", "THAVA_CPP_REFERENCE"),
    ("cpp19", "cpp19_fixture", "THAVA_CPP19_REFERENCE"),
    ("vectorcall", "vectorcall_fixture", "THAVA_VECTORCALL_REFERENCE"),
    ("avx", "avx_fixture", "THAVA_AVX_REFERENCE"),
]

SDL_SIGNATURES = {
    "SDL_GetVersion": "i32",
    "SDL_GetRectIntersection": "bool cref:SDL_Rect cref:SDL_Rect ref:SDL_Rect",
    "SDL_GetRectIntersectionFloat": "bool cref:SDL_FRect cref:SDL_FRect ref:SDL_FRect",
    "SDL_sinf": "f32 f32",
    "SDL_CreateProperties": "u32",
    "SDL_SetNumberProperty": "bool u32 str i64",
    "SDL_GetNumberProperty": "i64 u32 str i64",
    "SDL_EnumerateProperties": "bool u32 cb:void,ptr,u32,ptr ptr",
    "SDL_DestroyProperties": "void u32",
}

SDK_SIGNATURES = {
    "GetACP": "u32",
    "lstrlenA": "i32 str",
    "GetCurrentProcessId": "u32",
    "GetCurrentThreadId": "u32",
    "GetSystemInfo": "void ref:_SYSTEM_INFO",
    "SystemTimeToFileTime": "i32 cref:_SYSTEMTIME ref:_FILETIME",
    "FileTimeToSystemTime": "i32 cref:_FILETIME ref:_SYSTEMTIME",
    "CompareFileTime": "i32 cref:_FILETIME cref:_FILETIME",
    "GetCurrentProcess": "ptr",
    "GetProcessTimes": "i32 ptr ref:_FILETIME ref:_FILETIME ref:_FILETIME ref:_FILETIME",
}


def verify_fixtures(compiler, converter, require_avx, work):
    kernel32 = ctypes.windll.kernel32
    avx = bool(kernel32.IsProcessorFeaturePresent(39))  # PF_AVX_INSTRUCTIONS_AVAILABLE
    if require_avx and not avx:
        raise RuntimeError("The runner must expose AVX to Windows.")

    for cc, standard, source, basename, metadata, verifier, extra in GCC_FIXTURES:
        dll = work / f"{basename}.dll"
        subprocess.run([cc, f"-std={standard}", "-Wall", "-Wextra", "-Werror", "-shared",
                        TESTS / source, "-o", dll], cwd=work, check=True)
        subprocess.run([sys.executable, TESTS / verifier, compiler, TESTS / f"{metadata}.thdmeta",
                        dll, *extra], cwd=work, check=True)

    for family, basename, reference_define in MSVC_FIXTURES:
        stem = f"cattach_{family}_fixture"
        dll = work / f"{basename}.dll"
        cpp = family in ("cpp", "cpp19")
        source = TESTS / (f"{stem}.cpp" if cpp else f"{stem}.c")
        metadata = TESTS / f"{stem}.thdmeta"
        flags = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHsc"] if cpp else MSVC
        if family == "avx":
            flags = [*flags, "/arch:AVX"]
        dll_link = ["/link", f"/DEF:{TESTS / 'cattach_cpp_fixture.def'}"] if family == "cpp" else []
        subprocess.run([*flags, "/LD", source, f"/Fe:{dll.name}", *dll_link], cwd=work, check=True)
        if converter:
            generated = work / f"{stem}.thdmeta"
            types = {
                "namedptr": ("ScaleFn", "OtherFn"),
                "cb16": ("LeafFn", "FactoryFn", "PairFn", "VariadicFn"),
                "avx": ("WideVecFn",),
            }.get(family, ())
            pointer_flags = [arg for name in types for arg in ("--function-type", name)]
            header = TESTS / (f"{stem}.hpp" if cpp else f"{stem}.h")
            if family == "cpp":
                listed = run([converter, "--list-cpp", header, dll], work).stdout
                for symbol in ("?mix@demo@@YAHHH@Z", "?mix@demo@@YANNM@Z", "??0BoostMeter@demo@@QEAA@H@Z"):
                    if symbol not in listed:
                        raise RuntimeError(f"C++ export listing missed {symbol}.")
                incompatible = run([converter, "win-x64", header, dll, work / "bad-class.thdmeta",
                                    "bad=?unsupported_by_value@demo@@YAHVMeter@1@@Z"], work, check=False)
                if incompatible.returncode == 0 or "unsupported C++ parameter" not in incompatible.stderr:
                    raise RuntimeError(f"Unexpected by-value C++ result: {incompatible}")
                mismatched = run([converter, "win-x64", header, dll, work / "bad-slot.thdmeta",
                                   "--cpp-virtual", "bad=1:?score@Meter@demo@@UEBAHH@Z"], work, check=False)
                if mismatched.returncode == 0 or "slot differs" not in mismatched.stderr:
                    raise RuntimeError(f"Unexpected C++ vtable verification result: {mismatched}")
                for spec in ("ord_c=#65535", "ord_c=#65536"):
                    absent = run([converter, "win-x64", header, dll, work / "bad-ordinal.thdmeta", spec], work, check=False)
                    if absent.returncode == 0 or "ordinal" not in absent.stderr:
                        raise RuntimeError(f"Invalid ordinal was accepted: {absent}")
                flags_for_header = [*cpp_converter_args(metadata), "--", "-x", "c++", "-std=c++17"]
            elif family == "cpp19":
                flags_for_header = [*cpp19_converter_args(metadata), "--", "-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH"]
            else:
                flags_for_header = ["--all-exports", *pointer_flags, "--", "-x", "c", "-std=c17"]
            run([converter, "win-x64", header, dll, generated, *flags_for_header], work)
            if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
                raise RuntimeError(f"{stem} generated metadata differs from the checked-in sidecar.")
            metadata = generated

        reference = work / f"{basename}-reference.exe"
        args = [sys.executable, TESTS / f"cattach_{family}_verify.py", compiler, metadata, dll]
        if family != "avx" or avx:
            subprocess.run([*flags, f"/D{reference_define}", source, f"{basename}.lib",
                            f"/Fe:{reference.name}"], cwd=work, check=True)
            args.append(reference)
        subprocess.run(args, cwd=work, check=True)


def verify_cpp20(compiler, converter, work):
    source = TESTS / "cattach_cpp20_fixture.cpp"
    header = source.with_suffix(".hpp")
    gnu = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
           "-static-libstdc++", "-static-libgcc"]
    msvc = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHsc"]

    for mode, basename in (("mingw", "cpp20_fixture"), ("msvc", "cpp20_guard")):
        dll = work / f"{basename}.dll"
        reference = work / f"{basename}-reference.exe"
        metadata = TESTS / f"cattach_{basename}.thdmeta"
        if mode == "mingw":
            import_lib = work / f"lib{basename}.dll.a"
            run([*gnu, "-shared", source, "-Xlinker", "--out-implib", "-Xlinker", import_lib,
                 "-o", dll], work)
            run([*gnu, "-DTHAVA_CPP20_REFERENCE", source, import_lib, "-o", reference], work)
        else:
            run([*msvc, "/LD", source, f"/Fe:{dll.name}"], work)
            run([*msvc, "/DTHAVA_CPP20_REFERENCE", source, f"{basename}.lib",
                 f"/Fe:{reference.name}"], work)

        if converter:
            generated = work / metadata.name
            run([converter, "win-x64", header, dll, generated,
                 *cpp20_converter_args(metadata, mode == "mingw")], work)
            if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
                raise RuntimeError(f"{basename} generated metadata differs from the checked-in sidecar.")
            if mode == "mingw":
                listing = run([converter, "--list-cpp", "--mingw", header, dll], work).stdout
                for symbol in ("_ZN4lab43mixEii", "_ZN4lab43mixEdd", "_ZN4lab412VirtualOwnerD1Ev"):
                    if symbol not in listing:
                        raise RuntimeError(f"MinGW export listing missed {symbol}.")
                wrong_abi = run([converter, "win-x64", header, dll, work / "wrong-abi.thdmeta",
                                 "mix=_ZN4lab43mixEii"], work, check=False)
                if wrong_abi.returncode == 0 or "--mingw" not in wrong_abi.stderr:
                    raise RuntimeError(f"MinGW symbol accepted in MSVC mode: {wrong_abi}")
            metadata = generated
        subprocess.run([sys.executable, TESTS / "cattach_cpp20_verify.py", compiler, metadata, dll,
                        reference, mode], cwd=work, check=True)


def mingw_header_flags(work):
    search = subprocess.run(["g++", "-E", "-x", "c++", "-v", "-"], cwd=work, input="",
                            text=True, capture_output=True, check=True).stderr
    _, marker, includes = search.partition("#include <...> search starts here:")
    paths, end, _ = includes.partition("End of search list.")
    if not marker or not end or not paths.strip():
        raise RuntimeError("Could not read the MinGW C++ include paths.")
    return [flag for path in paths.splitlines() if path.strip() for flag in ("-isystem", path.strip())]


def verify_cpp21(compiler, converter, work):
    source = TESTS / "cattach_cpp19_fixture.cpp"
    metadata = TESTS / "cattach_cpp21_fixture.thdmeta"
    dll = work / "cpp19_fixture.dll"
    import_lib = work / "libcpp21_fixture.dll.a"
    reference = work / "cpp21-reference.exe"
    flags = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-static-libstdc++", "-static-libgcc"]
    run([*flags, "-shared", source, "-Xlinker", "--out-implib", "-Xlinker", import_lib,
         "-o", dll], work)
    run([*flags, "-DTHAVA_CPP19_REFERENCE", source, import_lib, "-o", reference], work)
    if converter:
        generated = work / metadata.name
        run([converter, "win-x64", source.with_suffix(".hpp"), dll, generated, "--mingw",
             *cpp19_converter_args(metadata), "--", *mingw_header_flags(work)], work)
        if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
            raise RuntimeError("MinGW v21 metadata differs from the checked-in sidecar.")
        metadata = generated
    subprocess.run([sys.executable, TESTS / "cattach_cpp19_verify.py", compiler, metadata,
                    dll, reference, "--mingw"], cwd=work, check=True)


def verify_cpp22(compiler, converter, work):
    source = TESTS / "cattach_cpp22_fixture.cpp"
    gnu = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
           "-static-libstdc++", "-static-libgcc"]
    msvc = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHsc"]

    for mode in ("msvc", "mingw"):
        basename = f"cpp22_{mode}"
        dll = work / f"{basename}.dll"
        reference = work / f"{basename}-reference.exe"
        metadata = TESTS / f"cattach_{basename}.thdmeta"
        if mode == "mingw":
            import_lib = work / f"lib{basename}.dll.a"
            run([*gnu, "-shared", source, "-Xlinker", "--out-implib", "-Xlinker", import_lib,
                 "-o", dll], work)
            run([*gnu, "-DTHAVA_CPP22_REFERENCE", source, import_lib, "-o", reference], work)
        else:
            run([*msvc, "/LD", source, f"/Fe:{dll.name}"], work)
            run([*msvc, "/DTHAVA_CPP22_REFERENCE", source, f"{basename}.lib", f"/Fe:{reference.name}"], work)

        if converter:
            generated = work / metadata.name
            options = ["--mingw"] if mode == "mingw" else []
            command = [converter, "win-x64", source.with_suffix(".hpp"), dll]
            run([*command, generated, *options, *cpp22_converter_args()], work)
            if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
                raise RuntimeError(f"{basename} metadata differs from the checked-in sidecar.")
            invalid = run([*command, work / f"{basename}-invalid.thdmeta", *options,
                           "--cpp-data", "method=field_test::Method"], work, check=False)
            if invalid.returncode == 0 or "unsupported C++ data member type" not in invalid.stderr:
                raise RuntimeError(f"Member-function pointer accepted as data: {invalid}")
            metadata = generated
        subprocess.run([sys.executable, TESTS / "cattach_cpp22_verify.py", compiler, metadata, dll, reference],
                       cwd=work, check=True)


def verify_msvc24(compiler, converter, work):
    source = TESTS / "cattach_msvc24_fixture.cpp"
    dll = work / "msvc24_fixture.dll"
    reference = work / "msvc24_fixture-reference.exe"
    metadata = source.with_suffix(".thdmeta")
    msvc = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHsc"]
    build = run([*msvc, "/LD", *(["/d1reportAllClassLayout"] if converter else []),
                 source, f"/Fe:{dll.name}"], work)
    run([*msvc, "/DTHAVA_MSVC24_REFERENCE", source, dll.with_suffix(".lib"), f"/Fe:{reference.name}"], work)
    if converter:
        generated = work / metadata.name
        base = [converter, "win-x64", source.with_suffix(".hpp"), dll, generated]
        flags = ["--", "-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH"]
        options = msvc24_converter_args(metadata)
        layout = work / "msvc-layout.txt"
        layout.write_text(build.stdout, encoding="utf-8")
        run([*base, *options, "--msvc-layout", layout, *flags], work)
        if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
            raise RuntimeError("MSVC v24 metadata differs from the checked-in sidecar.")
        metadata = generated
        explicit_options = [arg.replace("msvc24::VirtualField", "msvc24::VirtualField@8")
                            for arg in options]
        explicit = work / "explicit-msvc24.thdmeta"
        run([*base[:-1], explicit, *explicit_options, *flags], work)
        assert explicit.read_text(encoding="utf-8") == generated.read_text(encoding="utf-8")
        unsupported = work / "complex-vbptr.hpp"
        unsupported.write_text(
            "struct Root { int value; }; struct Prefix { int gap; }; "
            "struct Owner : Prefix, virtual Root { int member; }; using PMD = int Owner::*;\n",
            encoding="ascii")
        rejected = run([converter, "win-x64", unsupported, dll, work / "invalid-msvc24.thdmeta",
                        "--cpp-data", "field=PMD"], work, check=False)
        if rejected.returncode == 0 or "TYPEDEF@VBPTR" not in rejected.stderr:
            raise RuntimeError(f"unsupported vbptr layout was not diagnosed: {rejected}")
    verify_msvc24_calls(compiler, metadata, dll, reference)


def verify_cpp23(compiler, converter, work):
    source = TESTS / "cattach_cpp23_fixture.cpp"
    tracked = TESTS / "cattach_cpp19_fixture.cpp"
    gnu = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
           "-static-libstdc++", "-static-libgcc"]
    msvc = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHsc"]
    for mode in ("msvc", "mingw"):
        basename = f"cpp23_{mode}"
        dll = work / f"{basename}.dll"
        reference = work / f"{basename}-reference.exe"
        metadata = TESTS / f"cattach_{basename}.thdmeta"
        if mode == "mingw":
            import_lib = work / f"lib{basename}.dll.a"
            run([*gnu, "-shared", source, tracked, "-Xlinker", "--out-implib", "-Xlinker",
                 import_lib, "-o", dll], work)
            run([*gnu, "-DTHAVA_CPP23_REFERENCE", source, import_lib, "-o", reference], work)
        else:
            run([*msvc, "/LD", source, tracked, f"/Fe:{dll.name}"], work)
            run([*msvc, "/DTHAVA_CPP23_REFERENCE", source, f"{basename}.lib", f"/Fe:{reference.name}"], work)
        if converter:
            generated = work / metadata.name
            flags = mingw_header_flags(work) if mode == "mingw" else ["-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH"]
            run([converter, "win-x64", source.with_suffix(".hpp"), dll, generated,
                 *cpp23_converter_args(metadata, mode == "mingw"), "--", *flags], work)
            if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
                raise RuntimeError(f"{basename} metadata differs from the checked-in sidecar.")
            metadata = generated
        subprocess.run([sys.executable, TESTS / "cattach_cpp23_verify.py", compiler, metadata, dll, reference, mode],
                       cwd=work, check=True)


def verify_mingw25(compiler, converter, work):
    source = TESTS / "cattach_mingw25_fixture.cpp"
    dll = work / "mingw25_fixture.dll"
    reference = work / "mingw25-reference.exe"
    archive = work / "libmingw25.dll.a"
    metadata = source.with_suffix(".thdmeta")
    flags = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
             "-static-libstdc++", "-static-libgcc"]
    run([*flags, "-shared", source, "-Xlinker", "--out-implib", "-Xlinker", archive, "-o", dll], work)
    run([*flags, "-DTHAVA_MINGW25_REFERENCE", source, archive, "-o", reference], work)
    if converter:
        generated = work / metadata.name
        run([converter, "win-x64", source.with_suffix(".hpp"), dll, generated,
             *mingw25_converter_args(metadata)], work)
        if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
            raise RuntimeError("MinGW-w64 v25 metadata differs from the checked-in sidecar.")
        metadata = generated
    verify_mingw25_calls(compiler, metadata, dll, reference)


def verify_exception_bridge(compiler, converter, work):
    source = TESTS / "cattach_msvc_eh.cpp"
    metadata = source.with_suffix(".thdmeta")
    program_text = source.with_suffix(".thv").read_text(encoding="utf-8")
    msvc = [flag for flag in MSVC if flag not in {"/std:c17", "/MT"}] + ["/std:c++17", "/EHs"]
    gnu = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror"]
    static_gnu = ["-static-libstdc++", "-static-libgcc"]
    success = "[Thava Native] Build and run successful!"

    for runtime in ("MT", "MD", "gnu-shared", "gnu-static", "gnu-hidden"):
        case = work / runtime
        case.mkdir()
        dll = case / "bridge.dll"
        reference = case / "bridge-reference.exe"
        mingw = runtime.startswith("gnu")
        if mingw:
            archive = case / "libbridge.dll.a"
            flags = [*gnu, *(static_gnu if runtime != "gnu-shared" else [])]
            exports = []
            if runtime == "gnu-static":
                definition = case / "runtime.def"
                definition.write_text("EXPORTS\n    __cxa_begin_catch\n    __cxa_end_catch\n", encoding="ascii")
                exports.append(definition)
            run([*flags, "-shared", source, *exports, "-Xlinker", "--out-implib", "-Xlinker", archive,
                 "-o", dll], case)
            if runtime != "gnu-hidden":
                run([*flags, "-DTHAVA_EH_REFERENCE", source, archive, "-o", reference], case)
        else:
            run([*msvc, f"/{runtime}", "/LD", source, f"/Fe:{dll.name}"], case)
            run([*msvc, f"/{runtime}", "/DTHAVA_EH_REFERENCE", source, dll.with_suffix(".lib"),
                 f"/Fe:{reference.name}"], case)

        sidecar = case / "bridge.thdmeta"
        if converter:
            run([converter, "win-x64", source.with_suffix(".hpp"), dll, sidecar, "--all-exports"], case)
            assert sidecar.read_text(encoding="utf-8") == metadata.read_text(encoding="utf-8")
        else:
            shutil.copyfile(metadata, sidecar)

        if runtime == "gnu-hidden":
            expected = ["inner 80 15284"]
            program = """
@cattach "bridge.thdmeta" as "abi"

<int> func leaf(<int> mode) {
    defer abi.bridge_mark(5)
    try {
        return abi.bridge_origin(mode)
    } except RuntimeError {
        return -1
    }
}

<int> result = abi.bridge_inner_catch(leaf, 1)
cons.out("inner", result, abi.bridge_trace())
"""
        else:
            expected = run([reference], case).stdout.splitlines()
            program = program_text
            if mingw:
                program = program.replace("C++ DLL raised an MSVC exception.",
                                          "C++ DLL raised a MinGW-w64 exception.")
                # Check the throwing CRT's TLS, including after rethrow.
                program = program.replace("        mode += 1", """
        if abi.bridge_uncaught() != 0 {
            cons.out("unexpected uncaught count", abi.bridge_uncaught())
        }
        mode += 1""")

        input_file = case / "bridge.thv"
        input_file.write_text(program, encoding="utf-8")
        for level in ("-O0", "-O3"):
            executable = case / f"bridge{level}.exe"
            result = run([compiler, input_file, "--target", "win-x64", "--native", level, "-o", executable], case)
            assert "Success! Native PE executable" in result.stdout, result
            result = run([executable], case)
            actual = [line for line in result.stdout.splitlines() if line and line != success]
            assert actual == expected, (runtime, level, expected, actual)

    print("MSVC and MinGW-w64 SEH catches, C++ destructors and Thava defers match the C++ reference.")


def verify_unwind(compiler, converter, work):
    source = TESTS / "cattach_unwind_fixture.cpp"
    gnu = ["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
           "-static-libstdc++", "-static-libgcc"]
    # The fixture deliberately throws from an extern C export.
    msvc = [flag for flag in MSVC if flag != "/std:c17"] + ["/std:c++17", "/EHs"]
    for mode in ("msvc", "mingw"):
        basename = f"unwind_{mode}"
        dll = work / f"{basename}.dll"
        reference = work / f"{basename}-reference.exe"
        metadata = TESTS / f"cattach_{basename}.thdmeta"
        if mode == "mingw":
            import_lib = work / f"lib{basename}.dll.a"
            run([*gnu, "-shared", source, "-Xlinker", "--out-implib", "-Xlinker", import_lib,
                 "-o", dll], work)
            run([*gnu, "-DTHAVA_UNWIND_REFERENCE", source, import_lib, "-o", reference], work)
        else:
            run([*msvc, "/LD", source, f"/Fe:{dll.name}"], work)
            run([*msvc, "/DTHAVA_UNWIND_REFERENCE", source, f"{basename}.lib",
                 f"/Fe:{reference.name}"], work, check=True)
        if converter:
            generated = work / metadata.name
            run([converter, "win-x64", source.with_suffix(".hpp"), dll, generated,
                 "unwind_raise", "unwind_catch", "unwind_trace"], work)
            if generated.read_text(encoding="utf-8") != metadata.read_text(encoding="utf-8"):
                raise RuntimeError(f"{basename} metadata differs from the checked-in sidecar.")
            metadata = generated
        subprocess.run([sys.executable, TESTS / "cattach_unwind_verify.py", compiler, metadata, dll, reference],
                       cwd=work, check=True)


def audit_dll(compiler, converter, name, header, dll, includes, link_lib, signatures, work, report):
    local_dll = work / dll.name
    if name == "sdl3":
        shutil.copyfile(dll, local_dll)
    metadata = work / f"{name}.thdmeta"
    clang_args = [f"-I{path}" for path in includes]
    conversion = run([converter, "win-x64", header, dll, metadata, "--all-exports", "--skip-unsupported",
                      "--", "-x", "c", "-std=c17", *clang_args], work)
    log = conversion.stdout + conversion.stderr
    if report:
        (report / f"{name}.log").write_text(log, encoding="utf-8")
        shutil.copyfile(metadata, report / metadata.name)
    counts = re.search(r"imported (\d+) function\(s\), skipped (\d+) unsupported function\(s\)", log)
    if not counts:
        raise RuntimeError(f"{name} converter did not report coverage.")
    imported, skipped = map(int, counts.groups())
    entries = {}
    for line in metadata.read_text(encoding="utf-8").splitlines():
        parts = line.split(maxsplit=3)
        if parts and parts[0] in {"fn", "vcfn"}:
            entries[parts[1]] = parts[3]
    skip_prefix = "cattach-meta: skipped "
    skipped_calls = [line[len(skip_prefix):] for line in log.splitlines() if line.startswith(skip_prefix)]
    if len(entries) != imported or len(skipped_calls) != skipped:
        raise RuntimeError(f"{name} converter summary disagrees with its output.")
    for function, expected in signatures.items():
        if entries.get(function) != expected:
            raise RuntimeError(f"{name} {function}: expected {expected}, got {entries.get(function)}")

    reference = work / f"{name}-reference.exe"
    subprocess.run([*MSVC, *(f"/I{path}" for path in includes), REAL / f"{name}.c",
                    link_lib, f"/Fe:{reference.name}"], cwd=work, check=True)
    expected = run([reference], work).stdout.splitlines()
    source = work / f"{name}.thv"
    shutil.copyfile(REAL / source.name, source)
    levels = ["-O0", "-O3"]
    for level in levels:
        executable = work / f"{name}{level}.exe"
        run([compiler, source, "--target", "win-x64", "--native", level,
             "-o", executable], work)
        result = run([executable], work)
        actual = [line for line in result.stdout.splitlines()
                  if line and line != "[Thava Native] Build and run successful!"]
        if actual != expected:
            raise AssertionError((name, level, expected, actual))

    return {
        "library": name,
        "functions_converted": imported,
        "functions_matched": imported + skipped,
        "skipped": skipped_calls,
        "functions_executed": sorted(signatures),
        "optimization_levels": levels,
        "msvc_reference_output": expected,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("--converter", type=Path, help="Regenerate MSVC sidecars and audit the Windows SDK")
    parser.add_argument("--sdl3", type=Path, help="SDL3 VC development package root")
    parser.add_argument("--report-dir", type=Path, help="Save generated real-library metadata, logs and JSON")
    parser.add_argument("--real-only", action="store_true", help="Run only real-library checks")
    parser.add_argument("--require-avx", action="store_true", help="Fail if the Windows host lacks AVX")
    args = parser.parse_args()
    if (args.sdl3 or args.report_dir or args.real_only) and not args.converter:
        parser.error("--sdl3, --real-only and --report-dir require --converter")
    compiler = args.compiler.resolve(strict=True)
    converter = args.converter.resolve(strict=True) if args.converter else None
    report = args.report_dir.resolve() if args.report_dir else None
    if report:
        report.mkdir(parents=True, exist_ok=True)

    with TemporaryDirectory(prefix="thava-win64-abi-") as temp:
        work = Path(temp)
        if not args.real_only:
            verify_fixtures(compiler, converter, args.require_avx, work)
            verify_cpp20(compiler, converter, work)
            verify_cpp21(compiler, converter, work)
            verify_cpp22(compiler, converter, work)
            verify_cpp23(compiler, converter, work)
            verify_msvc24(compiler, converter, work)
            verify_mingw25(compiler, converter, work)
            verify_unwind(compiler, converter, work)
            verify_exception_bridge(compiler, converter, work)

        summaries = []
        if converter:
            sdk = work / "windows_sdk.h"
            sdk.write_text("#define WIN32_LEAN_AND_MEAN\n#include <windows.h>\n", encoding="utf-8")
            dll = Path(os.environ["SystemRoot"]) / "System32" / "kernel32.dll"
            summaries.append(audit_dll(compiler, converter, "windows_sdk", sdk, dll, (),
                                       "kernel32.lib", SDK_SIGNATURES, work, report))
        if args.sdl3:
            sdl3 = args.sdl3.resolve(strict=True)
            include = sdl3 / "include"
            lib = sdl3 / "lib" / "x64"
            summaries.append(audit_dll(compiler, converter, "sdl3", include / "SDL3" / "SDL.h",
                                       lib / "SDL3.dll", (include,), lib / "SDL3.lib",
                                       SDL_SIGNATURES, work, report))
        for item in summaries:
            print(f"{item['library']}: converted {item['functions_converted']}/{item['functions_matched']}, "
                  f"executed {len(item['functions_executed'])} against MSVC at -O0 and -O3.")
        if report:
            (report / "coverage.json").write_text(json.dumps(summaries, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
