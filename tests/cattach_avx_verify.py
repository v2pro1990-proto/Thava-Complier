"""Compare Thava's AVX __vectorcall calls against the same DLL called by MSVC."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, dll, reference=None):
    if reference is not None:
        expected = run([reference], reference.parent).stdout.splitlines()
        assert expected == [
            "88", "4.75", "10.75", "18446744073709551615", "9223372036854775808",
            "16.25", "160", "208", "24", "80", "128", "88", "88",
        ], expected
    with TemporaryDirectory() as directory:
        work = Path(directory)
        shutil.copyfile(metadata, work / "avx.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "avx.thv"
        source.write_text("""@cattach "avx.thdmeta" as "av"
<__m256> a = __m256(1, 2, 3, 4, 5, 6, 7, 8)
<__m256> b = __m256(10, 20, 30, 40, 50, 60, 70, 80)
<__m128> low = __m128(1, 2, 3, 4)
<VcWidePair> pair = VcWidePair(a, b)
cons.out(av.avx_add(a, b).x7)
<__m256d> doubles = av.avx_add_d(__m256d(1.25, 2.5, 3.5, 4.25), __m256d(3.5, 4.25, 5.25, 6.5))
cons.out(doubles.x)
cons.out(doubles.w)
<__m256i> bits = av.avx_bits(__m256i(0xFFFFFFFFFFFFFFFF, 123, 0x8000000000000000, 456))
cons.out(bits.x)
cons.out(bits.z)
<VcWidePair> mixed = av.avx_mix(7, low, pair, b, 1.25)
cons.out(mixed.first.x6)
cons.out(mixed.second.x7)
cons.out(av.avx_spill(a, a, a, a, a, pair, b).x7)
<VcWideQuad> quad = av.avx_quad(a)
cons.out(quad.values[3].x5)
cons.out(av.avx_fold(av.avx_quad(a)).x7)
cons.out(av.avx_cascade(quad, b, low, pair, pair, 2.0).x)
<__m256> func sum_vectors(<__m256> x, <__m256> y) {
    return __m256(x.x0 + y.x0, x.x1 + y.x1, x.x2 + y.x2, x.x3 + y.x3,
                  x.x4 + y.x4, x.x5 + y.x5, x.x6 + y.x6, x.x7 + y.x7)
}
<WideVecFn> add = av.avx_get_add()
cons.out(add.call(a, b).x7)
<WideVecFn> callback = WideVecFn(sum_vectors)
cons.out(av.avx_call_add(callback, a, b).x7)
""", encoding="utf-8")
        for level in ("-O0", "-O3"):
            executable = work / f"avx{level}.exe"
            run([compiler, source, "--target", "win-x64", "--native", level, "-o", executable], work)
            if reference is None:
                result = run([executable], work, check=False)
                assert result.returncode == 1, result
                assert "requires AVX support from the CPU and operating system" in result.stdout, result
            else:
                actual = run([executable], work).stdout.splitlines()[:len(expected)]
                assert actual == expected, (level, expected, actual)


if __name__ == "__main__":
    verify(*(Path(value).resolve() for value in sys.argv[1:]))
    print("AVX __vectorcall matches MSVC" if len(sys.argv) == 5 else "AVX guard rejects unsupported hardware")
