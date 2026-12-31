"""Compare fixed C array layouts and record callbacks with MSVC."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "abi12.thdmeta" as "abi"\n'

PROGRAM = """
<AbiCell> func adjust(<AbiCell> tag, <int> bump) {
    return AbiCell(tag.value + bump, tag.flags)
}

<AbiGrid> func update(<int> marker, <dbl> factor, <AbiCell> tag, <AbiGrid> grid, <fl> tail, <int> extra) {
    if factor == 2.5 {
        if tail == 3.5 {
            grid.marker = grid.marker + marker + tag.value + tag.flags - 50000 + extra + grid.ids[0][1][1]
        }
    }
    return grid
}

<AbiOverlay> func flip(<AbiOverlay> value) {
    <AbiOverlay> result = AbiOverlay()
    result.word = value.matrix[1][1] + 1
    return result
}

<AbiGrid> grid = AbiGrid()
cons.out(grid.ids[1][2][1])
abi.abi_fill_grid(grid)
<int> row = 1
<int> col = 2
<int> depth = 1
cons.out(grid.ids[row][col][depth])
cons.out(grid.cells[row][col].value)
cons.out(grid.cells[row][col].flags)
cons.out(grid.wide[1][1])
<AbiCell> small = abi.abi_run_cell(adjust)
cons.out(small.value)
cons.out(small.flags)
<AbiGrid> changed = abi.abi_run_grid(update, grid)
cons.out(changed.marker)
cons.out(changed.ids[1][2][1])
cons.out(grid.marker)
cons.out(abi.abi_run_overlay(flip).word)
"""


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["0", "121", "-18", "50012", "18446744073709551615",
                        "-7", "50000", "39", "121", "9", "18"], expected
    with TemporaryDirectory() as directory:
        work = Path(directory)
        shutil.copyfile(metadata, work / "abi12.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "abi12.thv"
        output = work / "abi12.exe"
        build = [compiler, source.name, "--target", "win-x64", "--native", "-o", output.name]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            level_output = work / f"abi12{level}.exe"
            run([*build[:-1], level_output, level], work)
            actual = run([level_output], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, (level, expected, actual)

        for index, expression in enumerate(("[2][0][0]", "[0][3][0]", "[0][0][-1]")):
            source.write_text(ATTACH + "<AbiGrid> g = AbiGrid()\n" +
                              f"cons.out(g.ids{expression})\n", encoding="utf-8")
            invalid_output = work / f"abi12-invalid{index}.exe"
            run([*build[:-1], invalid_output], work)
            result = run([invalid_output], work, check=False)
            assert result.returncode != 0 and "C array index out of bounds" in result.stdout + result.stderr, result

        for bad, diagnostic in [
            ("<AbiGrid> g = AbiGrid()\ncons.out(g.ids[1][1])", "requires 3 indices"),
            ("<AbiGrid> g = AbiGrid()\ncons.out(g.ids[1][1][true])", "index must be an integer"),
            ("<AbiCell> func bad() { return AbiOverlay() }", "Expected C record <AbiCell>"),
            ("<AbiGrid> func bad() { skip }", "needs a return value"),
            ("<AbiOverlay> func bad(<AbiCell> x, <int> bump) { return AbiOverlay() }\nabi.abi_run_cell(bad)",
             "C callback signature does not match"),
        ]:
            source.write_text(ATTACH + bad + "\n", encoding="utf-8")
            result = run(build, work, check=False)
            assert result.returncode != 0 and diagnostic in result.stderr, result

        sidecar = work / "abi12.thdmeta"
        invalid = sidecar.read_text(encoding="utf-8").replace("arrayN:u16:2x3x2", "arrayN:u16:2x3x0")
        sidecar.write_text(invalid, encoding="utf-8")
        source.write_text(ATTACH + "skip\n", encoding="utf-8")
        result = run(build, work, check=False)
        assert result.returncode != 0 and "invalid C record field extent" in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("Multidimensional C arrays and record callbacks match MSVC")
