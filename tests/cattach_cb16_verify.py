"""Verify higher-order callbacks, MSVC vectorcall and C-owned worker threads."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "callback.thdmeta" as "abi"\n'
PROGRAM = """
<int64> base = 100

<int64> func shift(<int64> value) {
    return value + base
}

<LeafFn> func choose(<LeafFn> fn, <int64> value) {
    if value > 0 {
        return fn
    }
    return LeafFn(shift)
}

<CallbackPair> func transform(<int> delta, <CallbackPair> pair, <fl> a, <fl> b, <fl> c, <fl> d) {
    return CallbackPair(__m128(pair.first.x + a, pair.first.y + b, pair.first.z + c, pair.first.w + d),
                        __m128(pair.second.x + delta, pair.second.y + delta,
                               pair.second.z + delta, pair.second.w + delta))
}

<int64> func worker(<int64> value) {
    try {
        if value < 0 {
            throw "worker test"
        }
        return value + base
    } except Exception {
        return 11
    }
    return 0
}

<LeafFn> leaf = LeafFn(shift)
cons.out(abi.cb16_get_factory().call(leaf, 1).call(4))
cons.out(abi.cb16_invoke_factory(choose, leaf, 5))
<fl> single = 1.5
<VariadicFn> sum = abi.cb16_get_sum()
cons.out(sum.call(4, single, 2.25, 3.75, 4.5))

<CallbackPair> data = CallbackPair(__m128(1, 2, 3, 4), __m128(5, 6, 7, 8))
<PairFn> direct = abi.cb16_get_pair()
<CallbackPair> intermediate = direct.call(10, data, 1, 2, 3, 4)
cons.out(intermediate.first.x, intermediate.first.w, intermediate.second.x)
<PairFn> reverse = PairFn(transform)
<CallbackPair> final_pair = abi.cb16_invoke_pair(reverse, data)
cons.out(final_pair.first.x, final_pair.first.w, final_pair.second.x)

cons.out(abi.cb16_set_worker(worker))
cons.out(abi.cb16_run_workers(20))
cons.out(abi.cb16_set_worker(none))
"""


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["104", "105", "12", "2 8 15", "2 8 15", "1", "131", "0"], expected
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "callback.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "callback.thv"
        output = work / "callback.exe"
        command = [compiler, source, "--target", "win-x64", "--native", "-o", output]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            level_output = work / f"callback{level}.exe"
            run([*command[:-1], level_output, level], work)
            actual = run([level_output], work).stdout.splitlines()
            assert actual[:len(expected)] == expected, (level, expected, actual)
        for expression, diagnostic in [
            ("abi.cb16_get_factory().call(22, 2)", "Expected C function pointer <LeafFn>"),
            ("<LeafFn> wrong = LeafFn(abi.cb16_get_pair())", "requires an address"),
            ("<dbl> func fixed(<int> x) { return 1.0 }\n<VariadicFn> bad = VariadicFn(fixed)", "signature does not match"),
            ("abi.cb16_get_sum().call()", "Wrong argument count"),
            ("<dbl> func bad(<int64> x) { return 1.0 }\n<LeafFn> wrong = LeafFn(bad)", "signature does not match"),
        ]:
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            failure = run(command, work, check=False)
            assert failure.returncode != 0 and diagnostic in failure.stderr, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("Higher-order callbacks, __vectorcall and foreign worker callbacks match MSVC")
