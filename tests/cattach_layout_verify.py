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
<ProbeOut> output = ProbeOut()
cons.out(abi.fill_probe(output, 42))
cons.out(output.value)
cons.out(output.marker)
<ProbeOut> const input = ProbeOut(12, 20)
cons.out(abi.check_probe(input))
<int64> probe_handle = abi.get_probe_pointer()
cons.out(abi.check_probe(abi.get_probe_pointer()))
cons.out(abi.fill_probe(probe_handle, 5))
cons.out(abi.check_probe(<int64>(probe_handle)))
cons.out(abi.fill_probe(none, 42))
cons.out(abi.check_probe(none))

<fl> func probe_handler(<int> base, <fl> weight, <int64> data, <dbl> offset, <fl> extra, <uint64> wide) {
    if wide != 0xFFFFFFFFFFFFFFFF {
        return -888.0
    }
    return base + weight + clib.peek_u8(data, 0) + offset + extra
}

<int64> buffer = clib.alloc(4)
cons.out(abi.fill_probe_bytes(buffer, 4))
cons.out(clib.peek_u8(buffer, 1))
cons.out(clib.peek_u8(buffer, 3))
cons.out(abi.call_probe(probe_handler, buffer))
abi.register_probe(probe_handler, buffer)
cons.out(abi.invoke_probe())
cons.out(abi.unregister_probe(probe_handler))
cons.out(abi.invoke_probe())
cons.out(abi.call_probe(none, buffer))
clib.free_mem(buffer)

<fl> first_extra = 2.25
<fl> stack_extra = 3.5
<int16> small = -7
cons.out(abi.probe_variadic(1.5, 0))
cons.out(abi.probe_variadic(1.5, 1, first_extra, small, stack_extra, "THV", 0xFFFFFFFFFFFFFFFF, none, true))
cons.out(abi.read_variadic_wide(1, first_extra, 0xFFFFFFFFFFFFFFFF, stack_extra).count)

cons.out(abi.probe_counter)
abi.change_probe_counter(-2026)
cons.out(abi.probe_counter)
cons.out(c.probe_readonly)
cons.out(abi.probe_mask)
cons.out(type(abi.probe_mask) is <uint64>)
cons.out(abi.probe_fraction)
cons.out(abi.probe_ratio)
cons.out(abi.probe_ready)
cons.out(clib.peek_u8(abi.probe_message, 0))
<PackedProbe> packed = abi.read_packed_probe()
cons.out(packed.tag)
cons.out(packed.serial)
cons.out(packed.delta)
packed.delta = -4
cons.out(abi.check_packed_probe(packed))
""", encoding="utf-8")
        expected = ["1.5", "-2.75", "42", "1", "-7", "2049", "-4.5", "6", "1",
                    "-27", "301", "-9", "-7.5", "11.5", "731", "1", "1", "2.25", "1",
                    "18446744073709551614", "true", "true", "true", "6148914691236517205",
                    "9223372036854775810", "18446744073709551615",
                    "18446744073709551615", "18446744073709551614",
                    "1", "42", "81", "32", "32", "1", "86", "-1", "-2", "4", "255", "64",
                    "32.25", "32.25", "1", "-999", "-999",
                    "1.5", "7.25", "18446744073709551615",
                    "0", "-2026", "-703", "18446744073709551615", "true", "1.25", "-2.5", "true", "84",
                    "7", "18446744073709551615", "-1025", "1"]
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

        for program, message in (
            ("abi.fill_probe(Sample(), 42)", "Expected C record <ProbeOut>"),
            ("abi.fill_probe(1, 42)", "Expected C record <ProbeOut>"),
            ("abi.probe_counter = 1", "Imported C variable 'abi.probe_counter' is read-only"),
            ("c.probe_counter += 1", "Imported C variable 'c.probe_counter' is read-only"),
            ("<ProbeOut> const output = ProbeOut()\nabi.fill_probe(output, 42)", "Cannot modify const variable"),
            ("abi.call_probe(1, 0)", "Expected a named Thava function"),
            ("abi.probe_variadic(1.5)", "Wrong argument count"),
            ("abi.probe_variadic(1.5, 0, [1])", "Invalid variadic C argument 3"),
            ("abi.probe_variadic(1.5, 0" + ", 1" * 31 + ")", "Wrong argument count"),
            ("<int> func wrong() { return 0 }\nabi.call_probe(wrong, 0)", "C callback signature does not match"),
        ):
            source.write_text(attach + program + "\n", encoding="utf-8")
            result = run([*build, "-o", work / "bad.exe"], work, check=False)
            assert result.returncode != 0 and message.lower() in result.stderr.lower(), result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:4]))
    print("Win64 complex C layout checks passed")
