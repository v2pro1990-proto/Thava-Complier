"""Compare GNU member pointers, object lifetime and callbacks with MinGW-w64."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "mingw25.thdmeta" as "abi"\n'
PROGRAM = """
<int64> func double_value(<int64> value) {
    return value * 2
}
<LeafFn> func choose(<LeafFn> fn, <int64> value) {
    if value > 0 {
        return fn
    }
    return LeafFn(double_value)
}
<Tiny> func tiny(<Tiny> value) {
    return Tiny(value.n + 5)
}
<Pair> func pair(<Pair> value, <int> n) {
    return Pair(value.a + n, value.b * n)
}
<LeafFn> leaf = abi.g25_leaf()
<VariadicFn> sum = abi.g25_variadic()
<fl> single = 1.5
cons.out(leaf.call(5), abi.g25_factory().call(leaf, 3).call(7), abi.g25_invoke(choose, leaf, 11),
         abi.g25_worker(double_value, 9), sum.call(4, single, 2.25, 3.75, 4.75))
<Tiny> a = abi.g25_tiny(tiny, Tiny(8))
<Pair> b = abi.g25_pair(pair, Pair(13, 17), 3)
cons.out(a.n, b.a, b.b)

<int64> initial = clib.alloc(abi.make_small_result_size)
<int64> temp = clib.alloc(abi.make_small_result_size)
abi.make_small(initial, 29)
abi.copy_small(temp, initial)
<int> copied = abi.consume_small(temp)
abi.move_small(temp, initial)
<int> moved = abi.consume_small(temp)
cons.out(copied, moved, abi.g25_small_value(initial), abi.g25_copies())
clib.free(temp)
clib.free(initial)

<int64> owner = abi.g25_owner()
cons.out(abi.invoke(owner, abi.g25_member(), 7, 11, <fl>2.5, 13, 3.5))
<int64> point = abi.g25_point(0)
<Pair> saved = abi.point_get(owner, point)
abi.point_set(owner, point, Pair(37, 41))
<Pair> updated = abi.point_get(owner, point)
cons.out(saved.a, saved.b, updated.a, updated.b)
<int64> slots = abi.g25_slots()
cons.out(abi.g25_array_sum(abi.slots_get(owner, slots)), abi.g25_array_sum(abi.fixed_get(owner, abi.g25_fixed())))
abi.slots_set(owner, slots, abi.g25_array_input())
cons.out(abi.g25_array_sum(abi.slots_get(owner, slots)))
"""

POINTER_OPTIONS = [
    "--function-type", "LeafFn", "--function-type", "FactoryFn", "--function-type", "TinyFn",
    "--function-type", "PairFn", "--function-type", "VariadicFn",
]
DATA_OPTIONS = [
    "--cpp-data", "point=gnu25::PairField", "--cpp-data", "slots=gnu25::SlotsField",
    "--cpp-data", "fixed=gnu25::FixedField",
]
CALL_OPTIONS = [
    "--cpp-member", "invoke=itanium", "--cpp-value", "make_small", "--cpp-value", "consume_small",
]


def converter_args(metadata):
    exports = []
    for line in metadata.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if parts and parts[0] in {"gnucppfn", "gnucppmethod"}:
            exports.append(f"{parts[1]}={parts[2]}")
    return ["--mingw", "--all-exports", *POINTER_OPTIONS, *DATA_OPTIONS, *exports, *CALL_OPTIONS]


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == [
        "105 107 111 18 12.25", "13 16 51", "62 64 -1 1", "118", "2 3 37 41", "23 49", "83",
    ], expected
    with TemporaryDirectory(prefix="thava-mingw25-") as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "mingw25.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "mingw25.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"mingw25{level}.exe"
            built = run([*command, level, "-o", output], work)
            assert "Success! Native PE executable" in built.stdout, built
            actual = [line for line in run([output], work).stdout.splitlines()
                      if line and line != "[Thava Native] Build and run successful!"]
            assert actual == expected, (level, expected, actual)

        source.write_text(ATTACH + "abi.point_get(abi.g25_owner(), abi.g25_point(1))\n", encoding="utf-8")
        output = work / "null.exe"
        run([*command, "-o", output], work)
        result = run([output], work, check=False)
        assert result.returncode == 1 and "null C++ data member pointer" in result.stdout + result.stderr, result

        source.write_text(ATTACH +
                          "abi.fixed_set(abi.g25_owner(), abi.g25_fixed(), abi.g25_array_input())\n",
                          encoding="utf-8")
        result = run([*command, "-o", work / "readonly.exe"], work, check=False)
        assert result.returncode != 0 and "fixed_set" in result.stdout + result.stderr, result

    print("MinGW-w64 v25 member pointers, small objects and callbacks match the C++ reference.")


if __name__ == "__main__":
    verify(*(Path(value).resolve() for value in sys.argv[1:]))
