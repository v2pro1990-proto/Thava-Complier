"""Exercise direct and indirect Win64 C record arguments and results."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, dll):
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "records.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "records.thv"
        attach = '@cattach "records.thdmeta" as "abi"\n'
        source.write_text(attach + """
<Pair> point = Pair(3, 4.5)
cons.out(abi.pair_total(point))
cons.out(abi.pair_total(Pair(8, 0.25)))
cons.out(abi.pair_total(abi.make_pair(1.25, -2.5)))
<ByteValue> tiny = abi.make_byte(253)
cons.out(abi.read_byte(tiny))
cons.out(abi.read_byte(abi.make_byte(250)))
<Wide> first = abi.make_wide(1.5, 10, 2.5, 20, 30)
cons.out(first.id)
cons.out(first.width)
cons.out(first.height)
cons.out(first.bias)
cons.out(first.ready)
cons.out(first.tag)
cons.out(abi.make_wide(1, 2, 3, 4, 42).format)
first.bias -= 2
first.width += 1
cons.out(abi.mix_records(0.5, first, 2, 3.25, 4, abi.make_wide(5, 6, 7, 8, 40)))
cons.out(first.width)
cons.out(first.bias)
cons.out(first.tag)
""", encoding="utf-8")
        expected = ["7.5", "8.25", "-1.25", "253", "250", "4000000000", "11", "22",
                    "-7", "true", "200", "42", "64.75", "12", "-9", "200"]
        build = [compiler, source, "--target", "win-x64", "--native"]
        for level in ("-O0", "-O3"):
            exe = work / f"records{level}.exe"
            run([*build, level, "-o", exe], work)
            actual = run([exe], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, actual
        for code, error in (
            ("abi.pair_total(abi.make_byte(1))", "Expected C record <Pair>"),
            ("<Wide> nope = abi.make_pair(1, 2)", "Cannot initialize <Wide> with <Pair>"),
            ('<Pair> nope = Pair("x", 2)', "Invalid initializer for C record field 'x'"),
        ):
            source.write_text(attach + code + "\n", encoding="utf-8")
            result = run([*build, "-o", work / "bad.exe"], work, check=False)
            assert result.returncode != 0 and error in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:4]))
    print("Win64 C record ABI checks passed")
