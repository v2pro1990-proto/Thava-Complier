"""Check Win64 C nested structs, unions, bit fields and fixed-size arrays."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, dll):
    with TemporaryDirectory() as directory:
        work = Path(directory)
        sidecar = work / "layout.thdmeta"
        shutil.copyfile(metadata, sidecar)
        shutil.copyfile(dll, work / dll.name)
        source = work / "layout.thv"
        attach = '@cattach "layout.thdmeta" as "abi"\n'
        build = [compiler, source, "--target", "win-x64", "--native"]
        source.write_text(attach + """
<Sample> sample = abi.read_sample()
cons.out(sample.point.x)
cons.out(abi.read_sample().point.y)
cons.out(sample.reading.integer)
cons.out(sample.flags.on)
cons.out(sample.flags.mood)
cons.out(sample.flags.count)
<int> index = 1
cons.out(sample.values[index])
cons.out(abi.read_sample().values[2])
sample.point = Coordinates(7, -8.5)
sample.reading.real = 2.0
sample.flags.mood = -11
sample.flags.count = 3021
cons.out(abi.check_sample(sample))
<Reading> value = Reading(27)
cons.out(abi.flip_reading(value).integer)
<Flags> flags = Flags(1, -9, 300)
cons.out(abi.check_flags(flags).count)
cons.out(flags.mood)
<Batch> batch = abi.read_batch()
cons.out(batch.positions[1].y)
cons.out(abi.read_batch().positions[11].x)
cons.out(batch.marker)
cons.out(abi.check_batch(0.5, batch, 731))
cons.out(abi.check_batch(0.5, abi.read_batch(), 731))
cons.out(batch.positions[1].x)
cons.out(abi.check_array_parameter("THV"))
<WideRecord> wide = abi.read_wide()
cons.out(wide.size)
cons.out(type(wide.count) is <uint64>)
cons.out(type(wide.values[0]) is <uint64>)
cons.out(wide.values[index] > 0)
cons.out(wide.values[0] / 3)
wide.size = 0xFFFFFFFFFFFFFFFF
wide.count += 2
cons.out(abi.roundtrip_wide(wide).count)
cons.out(abi.roundtrip_wide(wide).values[0])
<WideValue> value64 = WideValue(0xFFFFFFFFFFFFFFFF)
cons.out(abi.roundtrip_wide_value(value64).number)
value64.signed_number = -2
cons.out(abi.roundtrip_wide_value(value64).number)
""", encoding="utf-8")
        expected = ["1.5", "-2.75", "42", "1", "-7", "2049", "-4.5", "6", "1",
                    "-27", "301", "-9", "-7.5", "11.5", "731", "1", "1", "2.25", "1",
                    "18446744073709551614", "true", "true", "true", "6148914691236517205",
                    "9223372036854775810", "18446744073709551615",
                    "18446744073709551615", "18446744073709551614"]
        for level in ("-O0", "-O3"):
            program = work / f"layout{level}.exe"
            run([*build, level, "-o", program], work)
            actual = run([program], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, actual
        for index in (-1, 3):
            source.write_text(attach + f"cons.out(abi.read_sample().values[{index}])\n", encoding="utf-8")
            program = work / f"bounds{index}.exe"
            run([*build, "-o", program], work)
            result = run([program], work, check=False)
            assert result.returncode != 0 and "C array index out of bounds" in result.stdout + result.stderr, result
        source.write_text(attach + "cons.out(abi.read_batch().positions[12].x)\n", encoding="utf-8")
        program = work / "record_bounds.exe"
        run([*build, "-o", program], work)
        result = run([program], work, check=False)
        assert result.returncode != 0 and "C array index out of bounds" in result.stdout + result.stderr, result
        source.write_text(attach + "cons.out(abi.read_sample().values)\n", encoding="utf-8")
        result = run([*build, "-o", work / "bad.exe"], work, check=False)
        assert result.returncode != 0 and "Use an index to read a C array field" in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:4]))
    print("Win64 complex C layout checks passed")
