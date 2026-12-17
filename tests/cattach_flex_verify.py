"""Check that managed flexible C records match an MSVC DLL."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "flex.thdmeta" as "abi"\n'
PROGRAM = """
<int> calls = 0
<int> func capacity() {
    global <int> calls
    calls += 1
    return 128
}

<FlexPacket> packet = FlexPacket(capacity(), 0xFEDCBA9876543210, 7)
<FlexPacket> empty
<FlexRows> rows = FlexRows(3)
cons.out(calls)
cons.out(empty.marker)
cons.out(abi.flex_packet_layout())
cons.out(packet.payload[127])
cons.out(packet.marker)
cons.out(packet.stamp)
abi.flex_fill_packet(packet, 128)
cons.out(packet.payload[127])
cons.out(abi.flex_read_packet(packet, 127))
abi.flex_fill_rows(rows, 3)
cons.out(rows.count)
<int> row = 2
<int> column = 1
cons.out(rows.points[row][column].x)
cons.out(rows.points[row][column].y)
cons.out(abi.flex_read_point(rows, 2, 1))
"""


def verify(compiler, metadata, dll, reference):
    c_output = run([reference], reference.parent).stdout.splitlines()
    assert c_output == ["1609", "0", "7", "18364758544493064720", "218", "247",
                        "103", "-3", "60021", "60018"], c_output
    expected = ["1", "0", *c_output]
    with TemporaryDirectory() as directory:
        work = Path(directory)
        sidecar = work / "flex.thdmeta"
        shutil.copyfile(metadata, sidecar)
        shutil.copyfile(dll, work / dll.name)
        source = work / "flex.thv"
        output = work / "flex.exe"
        build = [compiler, source.name, "--target", "win-x64", "--native", "-o", output.name]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            level_output = work / f"flex{level}.exe"
            run([*build[:-1], level_output, level], work)
            actual = run([level_output], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, (level, expected, actual)

        for index, (bad, diagnostic) in enumerate([
            ("<FlexPacket> p = FlexPacket(-1)", "capacity out of range"),
            ("<FlexRows> r = FlexRows(9223372036854775807)", "capacity out of range"),
            ("<FlexPacket> p = FlexPacket()\ncons.out(p.payload[0])", "index out of bounds"),
            ("<FlexPacket> p\ncons.out(p.payload[0])", "index out of bounds"),
            ("<FlexRows> r = FlexRows(3)\nabi.flex_fill_rows(r, 3)\ncons.out(r.points[3][0].x)", "index out of bounds"),
            ("<FlexRows> r = FlexRows(3)\ncons.out(r.points[0][2].x)", "index out of bounds"),
        ]):
            source.write_text(ATTACH + bad + "\n", encoding="utf-8")
            invalid_output = work / f"flex-invalid{index}.exe"
            run([*build[:-1], invalid_output], work)
            result = run([invalid_output], work, check=False)
            assert result.returncode != 0 and diagnostic in result.stdout + result.stderr, result

        source.write_text(ATTACH + '<FlexPacket> p = FlexPacket("bad")\n', encoding="utf-8")
        result = run(build, work, check=False)
        assert result.returncode != 0 and "capacity must be an integer" in result.stderr, result

        original = sidecar.read_text(encoding="utf-8")
        source.write_text(ATTACH + "skip\n", encoding="utf-8")
        for invalid, diagnostic in [
            (original.replace("flex:u8:0 9", "flex:u8:0 9 extra u8 10"), "must be the last field"),
            (original.replace("flex:u8:0 9", "flex:u8:1 9"), "invalid flexible C array extent"),
            (original.replace("ref:FlexPacket", "record:FlexPacket", 1), "require a pointer parameter"),
        ]:
            assert invalid != original
            sidecar.write_text(invalid, encoding="utf-8")
            result = run(build, work, check=False)
            assert result.returncode != 0 and diagnostic in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("Flexible C array layout and bounds match MSVC")
