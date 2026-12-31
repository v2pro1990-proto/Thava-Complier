"""Compare Windows x64 __vectorcall from Thava with MSVC calling the same DLL."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == [
        "300.5", "140", "4.5", "18446744073709551615",
        "22", "44", "4.75", "6.75", "18446744073709551615", "123",
        "33", "80", "26", "9", "40",
    ], expected
    with TemporaryDirectory() as directory:
        work = Path(directory)
        shutil.copyfile(metadata, work / "vectorcall.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "vectorcall.thv"
        attach = '@cattach "vectorcall.thdmeta" as "vc"\n'
        source.write_text(attach + """
<int64> payload = clib.alloc(4)
clib.poke32(payload, 0, 3)
cons.out(vc.vc_mixed(1, 2.5, payload, 4.25, 5.5, 6.5, 7.5, 8, 9.5))
cons.out(vc.vc_spaced(1.0, 2.0, 3.0, 4.0, 5, 6.0, 7.0))
cons.out(vc.vc_float(1.5, 3.0))
cons.out(vc.vc_mask(0xFFFFFFFFFFFFFFFE))
clib.free_mem(payload)
<__m128> a = __m128(1, 2, 3, 4)
<__m128> b = __m128(10, 20, 30, 40)
<__m128> sum = vc.vc_add128(a, b)
cons.out(sum.y)
cons.out(vc.vc_add128(a, b).w)
<__m128d> doubles = vc.vc_addpd(__m128d(1.25, 2.5), __m128d(3.5, 4.25))
cons.out(doubles.x)
cons.out(doubles.y)
<__m128i> integers = vc.vc_identity_i(__m128i(0xFFFFFFFFFFFFFFFF, 123))
cons.out(integers.lo)
cons.out(integers.hi)
<VcPair> pair = VcPair(a, b)
<VcPair> mixed = vc.vc_hva_mixed(7, b, pair, b, 1.25)
cons.out(mixed.first.z)
cons.out(mixed.second.w)
cons.out(vc.vc_spilled(a, a, a, a, a, pair, b).x)
<VcArray> vectors = vc.vc_array(a)
cons.out(vectors.values[2].z)
cons.out(vc.vc_sum_array(vc.vc_array(a)).w)
""", encoding="utf-8")
        for level in ("-O0", "-O3"):
            executable = work / f"vectorcall{level}.exe"
            run([compiler, source, "--target", "win-x64", "--native", level, "-o", executable], work)
            actual = run([executable], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, (level, expected, actual)


if __name__ == "__main__":
    verify(*(Path(value).resolve() for value in sys.argv[1:5]))
    print("Windows x64 __vectorcall matches MSVC")
