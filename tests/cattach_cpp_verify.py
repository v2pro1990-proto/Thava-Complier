"""Compare native calls into MSVC C++ exports with a C++ reference executable."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "cpp.thdmeta" as "demo"\n'
PROGRAM = """
cons.out(demo.mix_int(20, 22))
cons.out(demo.mix_real(4.5, 2.5))
<Packet> work = Packet(10000000000, 1.5, 7)
<Packet> result = demo.update(work, 5)
cons.out(result.total, result.value, result.state)
<int64> object = clib.alloc(demo.open_meter_size)
demo.open_meter(object, 40)
cons.out(demo.alive(), demo.add(object, 2))
cons.out(demo.read_ref(demo.current(object)))
cons.out(demo.read_tiny(demo.snapshot(object, 8)))
<Packet> report = demo.report(object, 5, 0.5)
cons.out(report.total, report.value, report.state)
cons.out(demo.score(object, 7), demo.weight(object, 2.0, 0.5), demo.base_score(object, 7))
<__m128> v = __m128(1, 2, 3, 4)
<__m128> blended = demo.blend(10, v, 1, 2, 3, 4)
cons.out(blended.x, blended.y, blended.z, blended.w)
<__m128> shifted = demo.lanes(object, v, 1, 2, 3, 4)
cons.out(shifted.x, shifted.y, shifted.z, shifted.w)
<CppPair> pair = demo.pairs(object, CppPair(v, v), 1.5)
cons.out(pair.first.x, pair.first.y, pair.first.z, pair.first.w)
cons.out(pair.second.x, pair.second.y, pair.second.z, pair.second.w)
<fl> single = 1.5
<uint16> small = 5
cons.out(demo.tally(2, single, 2.25, 3.75, 4.5, small),
         demo.member_tally(object, 3, single, 2.25, 3.75, 4.5, 2))
cons.out(demo.ord_c(9), demo.ord_cpp(9))
demo.close_meter(object)
clib.free_mem(object)
cons.out(demo.alive())
"""


def cpp_converter_args(metadata):
    options = []
    for line in metadata.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] in ("cppvirtual", "cppvcvirtual"):
            _, name, symbol, slot, *_ = fields
            options.extend(["--cpp-virtual", f"{name}={symbol}" if name in ("score", "pairs") else f"{name}={slot}:{symbol}"])
        elif fields[0] in ("fn", "cppfn", "cppmethod", "cppvcfn", "cppvcmethod"):
            _, name, symbol, *_ = fields
            if name == "ord_cpp":
                symbol = "?ord_cpp@demo@@YAHH@Z" + symbol
            options.append(f"{name}={symbol}")
    return options


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == [
        "42", "11.25", "10000000005 7.5 2", "1 42", "42", "50", "47 21 5", "149 84.75 49",
        "12 14 16 18", "44 46 48 50", "143 144 145 146", "2.5 3.5 4.5 5.5", "29 59", "16 27", "0",
    ], expected
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "cpp.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "cpp.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"cpp{level}.exe"
            run([*command, level, "-o", output], work)
            actual = run([output], work).stdout.splitlines()
            assert actual[:len(expected)] == expected, (level, expected, actual)
        for index, expression in enumerate(("demo.add(none, 1)", "demo.score(none, 1)")):
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            output = work / f"cpp-invalid{index}.exe"
            run([*command, "-o", output], work)
            failure = run([output], work, check=False)
            assert failure.returncode == 1 and "null object" in failure.stdout + failure.stderr, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("C++ overloads, POD records, references, lifetime and virtual dispatch match MSVC")
