"""Verify MinGW C++ calls and guarded C++ exceptions against native references."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "cpp20.thdmeta" as "api"\n'
MINGW = """
cons.out(api.mix_int(17, 25), api.mix_double(3.5, 2.0))
<int64> both = clib.alloc(api.open_both_size)
api.open_both(both, 5)
cons.out(api.alive(), api.right_offset(both), api.left(both, 1), api.right(both, 2))
<Big> dynamic = api.report(both, 3)
<Small> small = api.small(both, 4)
<Big> big = api.big(both, 5)
cons.out(dynamic.a, dynamic.b, small.n, big.a, big.b)
cons.out(api.right_base(both, 2))
api.close_both(both)
clib.free_mem(both)

<int64> owner = clib.alloc(api.open_virtual_size)
api.open_virtual(owner, 70)
cons.out(api.alive(), api.virtual_left(owner, 5))
api.close_virtual(owner)
clib.free_mem(owner)
cons.out(api.alive(), api.destroyed())
"""
GUARDS = """
api.cpp20_try(0)
cons.out(0, api.cpp20_cleaned(), api.cpp20_result())
try {
    api.cpp20_try(1)
    cons.out("uncaught standard exception")
} except RuntimeError as message {
    cons.out(message)
    cons.out(1, api.cpp20_cleaned(), api.cpp20_result())
}
try {
    api.cpp20_try(2)
    cons.out("uncaught nonstandard exception")
} except RuntimeError as message {
    cons.out(message)
    cons.out(2, api.cpp20_cleaned(), api.cpp20_result())
}
api.cpp20_try(0)
cons.out(0, api.cpp20_cleaned(), api.cpp20_result())
"""


def converter_args(metadata, mingw):
    options = ["--mingw"] if mingw else []
    for line in metadata.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields or fields[0] not in ("fn", "cppguard", "gnucppfn", "gnucppmethod", "gnucppvirtual"):
            continue
        kind, name, symbol, *attributes = fields
        if kind == "gnucppvirtual":
            slot = attributes.pop(0)
            options.extend(("--cpp-virtual", f"{name}={slot}:{symbol}"))
        else:
            options.append(f"{name}={symbol}" if name != symbol else name)
        if kind == "cppguard":
            options.extend(("--cpp-guard", name))
        for attribute in attributes:
            if attribute.startswith("this:"):
                options.extend(("--cpp-this", f"{name}={attribute[5:]}"))
    return options


def verify(compiler, metadata, dll, reference, mingw):
    oracle = run([reference], reference.parent).stdout.splitlines()
    assert oracle[-4:] == ["0 1 10", "1 2 10", "2 3 10", "0 4 20"], oracle
    statuses = oracle[-4:]
    expected = [
        statuses[0], "C++ DLL caught a std::exception.", statuses[1],
        "C++ DLL reported an unknown exception.", statuses[2], statuses[3],
    ]
    if mingw:
        assert oracle[:6] == ["42 7.00", "1 16 116 227", "225 3 19 15 30", "27", "1 375", "0 2"], oracle
        expected = ["42 7", *oracle[1:6], *expected]
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "cpp20.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "cpp20.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        source.write_text(ATTACH + (MINGW if mingw else "") + GUARDS, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"cpp20{level}.exe"
            build = run([*command, level, "-o", output], work)
            assert "Success! Native PE executable" in build.stdout, build
            actual = run([output], work).stdout.splitlines()
            assert actual[:len(expected)] == expected, (level, expected, actual)
        source.write_text(ATTACH + "api.cpp20_try(1)\n", encoding="utf-8")
        output = work / "cpp20-uncaught.exe"
        build = run([*command, "-o", output], work)
        assert "Success! Native PE executable" in build.stdout, build
        failure = run([output], work, check=False)
        assert failure.returncode == 1 and "C++ DLL caught a std::exception." in failure.stdout, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:5]), sys.argv[5] == "mingw")
    print("Native C++ ABI and guarded exception cleanup match the C++ reference")
