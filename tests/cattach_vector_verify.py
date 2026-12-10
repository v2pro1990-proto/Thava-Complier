"""Check a C ABI Vector2 return and subsequent field access on Windows x64."""

from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, dll):
    with TemporaryDirectory() as directory:
        work = Path(directory)
        shutil.copyfile(metadata, work / "vector.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "vector.thv"
        prefix = '@cattach "vector.thdmeta"\n'
        source.write_text(prefix + """
<Vector2> point = c.vector_fixture(1.25, -2.5)
<Vector2> other = c.vector_fixture(3.75, 4.5)
cons.out(point.x)
cons.out(point.y)
cons.out(other.x)
cons.out(other.y)
cons.out(c.vector_fixture(7.25, 8.5).x)
cons.out(c.vector_fixture(-9.75, -10.25).y)
point.x = 12.5
cons.out(point.x)
cons.out(point.y)
""", encoding="utf-8")
        expected = ["1.25", "-2.5", "3.75", "4.5", "7.25", "-10.25", "12.5", "-2.5"]
        build = [compiler, source, "--target", "win-x64", "--native"]
        for level in ("-O0", "-O3"):
            exe = work / f"vector{level}.exe"
            run([*build, level, "-o", exe], work)
            actual = run([exe], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, actual

        source.write_text(prefix + "cons.out(c.vector_fixture(1, 2).z)\n", encoding="utf-8")
        result = run([*build, "-o", work / "bad.exe"], work, check=False)
        assert result.returncode != 0 and "no member 'z'" in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:4]))
    print("Windows x64 C ABI Vector2 checks passed")
