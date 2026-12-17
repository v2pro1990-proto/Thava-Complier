"""Check transparent Win64 unwind across several native Thava frames."""
from pathlib import Path
import shutil
from struct import unpack_from
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


PROGRAM = """
@cattach "unwind.thdmeta" as "abi"

<int> func foreign_call(<int> mode) {
    return abi.unwind_raise(mode, 10, 20, 30, 40, 50)
}

class Relay {
    <int> bias = 0
    func Relay() {
        locvar.bias = 1
    }

    <int> func dispatch(<int> mode) {
        return foreign_call(mode) + locvar.bias
    }
}

<int> func callback(<int> mode) {
    <Relay> relay = Relay()
    <int> result = 0
    try {
        result = relay.dispatch(mode)
    } except UnrelatedError {
        result = -100
    }
    return result
}

func run_cases() {
    cons.out(abi.unwind_catch(callback, 1), abi.unwind_trace())
    cons.out(abi.unwind_catch(callback, 2), abi.unwind_trace())
    cons.out(abi.unwind_catch(callback, 0), abi.unwind_trace())
    cons.out(abi.unwind_catch(callback, 1), abi.unwind_trace())
    cons.out(abi.unwind_catch(callback, 0), abi.unwind_trace())
}

try {
    run_cases()
    <int> zero = abi.unwind_trace() - 12
    cons.out(10 / zero)
} except RuntimeError {
    cons.out("Thava handler still active")
}
"""


def verify_exception_directory(file):
    image = file.read_bytes()
    pe = unpack_from("<I", image, 0x3C)[0]
    machine, section_count = unpack_from("<HH", image, pe + 4)
    assert machine == 0x8664
    opt_size = unpack_from("<H", image, pe + 20)[0]
    opt = pe + 24
    table, size = unpack_from("<II", image, opt + 112 + 3 * 8)
    assert size >= 6 * 12 and size % 12 == 0
    sections = [unpack_from("<IIII", image, opt + opt_size + 40 * i + 8)
                for i in range(section_count)]

    def raw(rva):
        for _, address, length, offset in sections:
            if address <= rva < address + length:
                return offset + rva - address
        raise AssertionError(f"Unmapped RVA {rva:#x}")

    first = raw(table)
    previous_end = 0
    frame_based = stack_based = 0
    for offset in range(first, first + size, 12):
        begin, end, unwind = unpack_from("<III", image, offset)
        assert previous_end <= begin < end and unwind % 4 == 0
        previous_end = end
        version, prolog_size, count, fp = unpack_from("<BBBB", image, raw(unwind))
        assert version in (1, 0x19) and 0 < prolog_size < end - begin and count > 0
        if fp:
            assert fp & 15 == 5  # RBP
            frame_based += 1
        else:
            stack_based += 1
    assert frame_based >= 5 and stack_based >= 1


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["1150 12", "2151 12", "151 12", "1150 12", "151 12"], expected
    expected.append("Thava handler still active")
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "unwind.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "unwind_fixture.thv"
        source.write_text(PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"unwind_fixture{level}.exe"
            built = run([compiler, source, "--target", "win-x64", "--native", level, "-o", output], work)
            assert "Success! Native PE executable" in built.stdout, built
            verify_exception_directory(output)
            result = run([output], work)
            assert result.stdout.splitlines()[:len(expected)] == expected, (level, expected, result)


if __name__ == "__main__":
    verify(*(Path(path).resolve() for path in sys.argv[1:]))
    print("C++ exceptions crossed native callback, function, and class method frames with ordered cleanup.")
