"""Check function selection against a fixture DLL with cattach-meta."""

from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(generator, dll, target):
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(dll, work / "fixture.dll")
        fixture = Path(__file__).with_name("cattach_fixture.hpp").read_text(encoding="utf-8")
        header = work / "fixture.hpp"
        output = work / "fixture.thdmeta"

        def generate(*options, library="./fixture.dll", error=None, selected_target=target, report=()):
            result = run([generator, selected_target, header, library, output, *options],
                         work, check=error is None)
            if error is not None:
                assert result.returncode != 0 and error in result.stderr, result
                assert not output.exists(), result
                return []
            for line in report:
                assert line in result.stderr, result
            records = output.read_text(encoding="utf-8").splitlines()
            output.unlink()
            return records

        header.write_text(fixture + '\nextern "C" int fixture_alias(int);\n', encoding="utf-8")
        explicit = generate("fixture_signed")
        assert explicit == ["thava-c-abi 1", f"target {target}", "library fixture.dll",
                            "fn fixture_signed fixture_signed i32 i32"]
        selected = generate("--all-exports", "--constant", "FIXTURE_FLAGS")
        assert selected[:3] == ["thava-c-abi 2", *explicit[1:3]]
        assert {line.split()[1] for line in selected if line.startswith("fn ")} == {
            "fixture_signed", "fixture_unsigned", "fixture_mixed", "fixture_pointer",
            "fixture_check", "fixture_reset", "fixture_mode", "fixture_wide", "fixture_u64", "fixture_size",
        }
        assert "const FIXTURE_FLAGS 36" in selected
        assert "fn fixture_u64 fixture_u64 u64 u64" in selected
        assert "fn fixture_size fixture_size u64 i32 i32 i32 i32 i32 i32 i32 i32 u64" in selected
        alias = generate("fixture_alias=fixture_signed")
        assert alias == [*explicit[:3], "fn fixture_alias fixture_signed i32 i32"]
        combined = generate("fixture_alias=fixture_signed", "--all-exports", "--constant", "FIXTURE_FLAGS")
        assert set(combined) == set(selected) | {alias[-1]}
        generate("fixture_alias=missing", error="missing named export missing for fixture_alias")
        generate("fixture_alias=", error="invalid export name")
        generate("fixture_cpp_only=fixture_signed", error="expected external C linkage")
        generate("--all-exports", library="absent.dll", error="requires a local DLL")
        wrong = "win-arm64" if target == "win-x64" else "win-x64"
        generate("--all-exports", selected_target=wrong, error="expected a Windows")

        header.write_text('extern "C" int fixture_signed(int, ...);\n', encoding="utf-8")
        if target == "win-x64":
            assert generate("--all-exports") == [
                "thava-c-abi 7", *explicit[1:3], "fn fixture_signed fixture_signed i32 i32 ...",
            ]
        else:
            generate("--all-exports", error="variadic C functions require win-x64")
        header.write_text('extern "C" int fixture_signed(long double, ...);\n', encoding="utf-8")
        generate("--all-exports", error="fixture_signed:")
        generate("--all-exports", "--skip-unsupported", error="no supported functions remain")
        generate("--skip-unsupported", error="--skip-unsupported requires --all-exports")
        header.write_text(
            'struct Unsupported { unsigned long long field : 40; };\n'
            'extern "C" int fixture_signed(long double);\n'
            'extern "C" Unsupported fixture_unsigned();\n'
            'extern "C" bool fixture_check(const void*, bool);\n',
            encoding="utf-8",
        )
        partial = generate("--all-exports", "--skip-unsupported", report=(
            "skipped fixture_signed: unsupported parameter 1",
            "fixture.hpp:",
            "skipped fixture_unsigned: unsupported return type Unsupported",
            "imported 1 function(s), skipped 2 unsupported function(s)",
        ))
        assert partial == [*explicit[:3], "fn fixture_check fixture_check bool ptr bool"]
        generate("--all-exports", "--skip-unsupported", "fixture_unsigned",
                 error="fixture_unsigned: unsupported return type Unsupported")
        if target == "win-x64":
            header.write_text('extern "C" { extern int fixture_signed; }\n', encoding="utf-8")
            generate("--variable", "fixture_signed", error="expected a named data export")
            generate("--variable", "fixture_signed", library="absent.dll", error="requires a local DLL")
            generate("--variable", error="--variable requires a name")
        header.write_text('extern "C" int unknown(int);\n', encoding="utf-8")
        generate("--all-exports", error="no DLL exports match")


if __name__ == "__main__":
    generator, dll = (Path(arg).resolve() for arg in sys.argv[1:3])
    verify(generator, dll, sys.argv[3])
    print(f"{sys.argv[3]} generator selection checks passed")
