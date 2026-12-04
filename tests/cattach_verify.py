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
        source.write_text(PROGRAM, encoding="utf-8")
        program = work / "fixture.exe"
        build = [compiler, source, "--target", target, "-o", program]
        for level in ("-O0", "-O3"):
            result = run([*build, level], work)
            assert "Native" in result.stdout and "Transpiler" not in result.stdout, result.stdout
            if execute:
                result = run([program], work)
                assert result.stdout.splitlines()[:6] == ["-2", "4000000000", "22.5", "true", "false", "-7"], result

        for bad, message in (
            ("c.fixture_mixed(1)", "Wrong argument count"),
            ("c.fixture_signed(\"bad\")", "Invalid argument 1"),
            ("c.no_such_function()", "No C metadata declaration"),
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


if __name__ == "__main__":
    compiler, metadata, dll = (Path(value).resolve() for value in sys.argv[1:4])
    verify(compiler, metadata, dll, sys.argv[4], "--compile-only" not in sys.argv[5:])
    print(f"{sys.argv[4]} C metadata checks passed")
