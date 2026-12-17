"""Compare combined Win64 C++ object signatures with C++ from each toolchain."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "cpp23.thdmeta" as "abi"\n'
START = """
<int64> owner = clib.alloc(abi.open_owner_size)
<int64> source = clib.alloc(abi.open_track_size)
<int64> temp = clib.alloc(abi.open_track_size)
<int64> member_result = clib.alloc(abi.invoke_result_size)
abi.open_owner(owner, 50)
abi.open_track(source, 7)
abi.copy_track(temp, source)
abi.invoke(owner, abi.member_pointer(), member_result, temp, 5)
{drop_temp}
cons.out(abi.track_get(member_result), abi.counts())
"""
VECTORCALL = """
<int64> free_result = clib.alloc(abi.free_value_result_size)
<int64> method_result = clib.alloc(abi.blend_result_size)
<__m128> vector = __m128(1, 2, 3, 4)
abi.copy_track(temp, source)
abi.free_value(free_result, vector, temp, 2.5, 11)
cons.out(abi.track_get(free_result), abi.counts())
<ComboPair> pair = ComboPair(__m128(3, 4, 5, 6), __m128(7, 8, 9, 10))
abi.copy_track(temp, source)
abi.blend(owner, method_result, temp, pair, 2.5, 9)
cons.out(abi.track_get(method_result), abi.counts())
abi.close_track(method_result)
abi.close_track(free_result)
clib.free_mem(method_result)
clib.free_mem(free_result)
"""
FINISH = """
abi.close_track(member_result)
abi.close_track(source)
abi.close_owner(owner)
clib.free_mem(member_result)
clib.free_mem(source)
clib.free_mem(temp)
clib.free_mem(owner)
cons.out(abi.counts())
"""


def converter_args(metadata, mingw):
    options = ["--mingw"] if mingw else []
    for line in metadata.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields or fields[0] not in (
            "cppfn", "cppmethod", "cppvcfn", "cppvcmethod", "gnucppfn", "gnucppmethod"
        ):
            continue
        _, name, symbol, _, *params = fields
        options.append(f"{name}={symbol}")
        for param in params:
            if param.startswith("pmf:"):
                options.extend(("--cpp-member", f"{name}={param[4:]}"))
        if any(param.startswith("obj:") for param in params):
            options.extend(("--cpp-value", name))
    return options


def verify(compiler, metadata, dll, reference, mingw):
    expected = run([reference], reference.parent).stdout.splitlines()
    if mingw:
        assert expected == ["82 21012", "21030"], expected
    else:
        assert expected == ["82 21012", "53 32023", "821 43034", "43070"], expected
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "cpp23.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "combo.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        start = START.format(drop_temp="abi.close_track(temp)" if mingw else "")
        source.write_text(ATTACH + start + ("" if mingw else VECTORCALL) + FINISH, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"combo{level}.exe"
            built = run([*command, level, "-o", output], work)
            assert "Success! Native PE executable" in built.stdout, built
            actual = run([output], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, (level, expected, actual)
        prepare = start[:start.index("abi.invoke(")]
        for name, pointer, result, reason in (
            ("null-member", "abi.null_pointer()", "member_result", "null C++ member function pointer"),
            ("misaligned-result", "abi.member_pointer()", "1", "incorrect alignment"),
        ):
            source.write_text(ATTACH + prepare + f"abi.invoke(owner, {pointer}, {result}, temp, 5)\n",
                              encoding="utf-8")
            output = work / f"{name}.exe"
            run([*command, "-o", output], work)
            failure = run([output], work, check=False)
            assert failure.returncode == 1 and reason in failure.stdout + failure.stderr, failure


if __name__ == "__main__":
    mode = sys.argv[5]
    verify(*(Path(arg).resolve() for arg in sys.argv[1:5]), mingw=mode == "mingw")
    print(f"Combined C++ object signatures and lifetimes match {mode}.")
