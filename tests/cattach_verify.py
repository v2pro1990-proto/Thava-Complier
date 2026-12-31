"""Run the metadata generator and verify native calls against a fixture DLL."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


PROGRAM = """@cattach "fixture.thdmeta"
cons.out(c.fixture_signed(1))
<int64> wide = c.fixture_unsigned()
cons.out(wide)
cons.out(c.fixture_mixed(c.fixture_signed(4), 1.25, 2.5, "x", 3.25, 4.5))
<int64> handle = c.fixture_pointer()
cons.out(c.fixture_check(handle, true))
cons.out(c.fixture_check(handle, false))
c.fixture_reset()
cons.out(c.fixture_signed(1))
"""

UINT64_PROGRAM = """cons.out(c.fixture_u64(1))
cons.out(c.fixture_u64(c.fixture_u64(1)))
cons.out(c.fixture_u64(1) > 0)
cons.out(type(c.fixture_u64(1)) is <uint64>)
<uint64> near_max = 18446744073709551579
cons.out(c.fixture_size(1, 2, 3, 4, 5, 6, 7, 8, near_max))
"""


ENUM_PROGRAM = """cons.out(c.FIXTURE_OFF)
cons.out(c.fixture_mode(c.FIXTURE_ON))
<int64> enum_wide = c.fixture_wide(c.FIXTURE_WIDE)
cons.out(enum_wide)
"""


def run(args, cwd, check=True):
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True, encoding="utf-8",
                            errors="replace", timeout=60)
    if check:
        assert result.returncode == 0, (args, result.stdout, result.stderr)
    return result


def verify(compiler, metadata, dll, target, execute):
    with TemporaryDirectory() as temp:
        work = Path(temp)
        local_dll = work / dll.name
        local_dll.write_bytes(dll.read_bytes())
        sidecar = work / "fixture.thdmeta"
        sidecar.write_bytes(metadata.read_bytes())
        source = work / "fixture.thv"
        metadata_text = metadata.read_text(encoding="utf-8")
        enum_support = metadata_text.startswith("thava-c-abi 2\n")
        uint64_support = "fn fixture_u64 " in metadata_text and "fn fixture_size " in metadata_text
        source.write_text(PROGRAM + (ENUM_PROGRAM if enum_support else "") +
                          (UINT64_PROGRAM if uint64_support else ""), encoding="utf-8")
        program = work / "fixture.exe"
        build = [compiler, source, "--target", target, "--native", "-o", program]
        for level in ("-O0", "-O3"):
            level_program = work / f"fixture{level}.exe"
            result = run([*build[:-1], level_program, level], work)
            assert "Native" in result.stdout and "Transpiler" not in result.stdout, result.stdout
            if execute:
                result = run([level_program], work)
                expected = ["-2", "4000000000", "22.5", "true", "false", "-7"]
                if enum_support:
                    expected.extend(["-9", "-9", "4000000000"])
                if uint64_support:
                    expected.extend(["9223372036854775809", "1", "true", "true", "18446744073709551615"])
                assert result.stdout.splitlines()[:len(expected)] == expected, result

        if "const FIXTURE_FLAGS " in metadata_text:
            source.write_text('@cattach "fixture.thdmeta"\n'
                              'cons.out(c.FIXTURE_FLAGS)\ncons.out(c.FIXTURE_NEGATIVE)\n'
                              '<int64> wide = c.FIXTURE_LARGE\ncons.out(wide)\n', encoding="utf-8")
            for level in ("-O0", "-O3"):
                level_program = work / f"macro{level}.exe"
                run([*build[:-1], level_program, level], work)
                if execute:
                    assert run([level_program], work).stdout.splitlines()[:3] == ["36", "-5", "1099511627776"]

        if "fn fixture_alias " in metadata_text:
            source.write_text('@cattach "fixture.thdmeta"\ncons.out(c.fixture_alias(9))\n', encoding="utf-8")
            for level in ("-O0", "-O3"):
                alias_program = work / f"alias{level}.exe"
                result = run([compiler, source, "--target", target, "--native", level, "-o", alias_program], work)
                assert "Native" in result.stdout and "Transpiler" not in result.stdout, result.stdout
                if execute:
                    assert run([alias_program], work).stdout.splitlines()[0] == "6"

        for bad, message in (
            ("c.fixture_mixed(1)", "Wrong argument count"),
            ("c.fixture_signed(\"bad\")", "Invalid argument 1"),
            ("c.no_such_function()", "No C metadata declaration"),
            ("cons.out(c.NO_SUCH_CONSTANT)", "No C metadata constant"),
        ):
            source.write_text('@cattach "fixture.thdmeta"\n' + bad + "\n", encoding="utf-8")
            result = run(build, work, check=False)
            assert result.returncode != 0 and message in result.stderr, result
        source.write_text(PROGRAM, encoding="utf-8")
        wrong_target = "win-arm64" if target == "win-x64" else "win-x64"
        sidecar.write_text(metadata.read_text(encoding="utf-8").replace("target " + target,
                                                                       "target " + wrong_target), encoding="utf-8")
        result = run(build, work, check=False)
        assert result.returncode != 0 and f"expected {target}" in result.stderr, result

        if enum_support:
            sidecar.write_text(f"thava-c-abi 2\ntarget {target}\nlibrary missing.dll\n"
                               "const MIN -9223372036854775808\n", encoding="utf-8")
            source.write_text('@cattach "fixture.thdmeta"\n<int64> value = c.MIN\ncons.out(value)\n',
                              encoding="utf-8")
            run(build, work)
            if execute:
                assert run([program], work).stdout.splitlines()[0] == "-9223372036854775808"
            sidecar.write_text(sidecar.read_text(encoding="utf-8") + "const BIG 9223372036854775808\n",
                               encoding="utf-8")
            result = run(build, work, check=False)
            assert result.returncode != 0 and "must fit in a signed 64-bit integer" in result.stderr, result


if __name__ == "__main__":
    compiler, metadata, dll = (Path(value).resolve() for value in sys.argv[1:4])
    verify(compiler, metadata, dll, sys.argv[4], "--compile-only" not in sys.argv[5:])
    print(f"{sys.argv[4]} C metadata checks passed")
