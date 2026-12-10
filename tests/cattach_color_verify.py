"""Check C ABI Color arguments against Raylib 6.2 for Windows x64."""

from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, metadata, raylib):
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "colors.thdmeta")
        shutil.copyfile(raylib, work / "raylib.dll")
        source = work / "color.thv"
        base = '@cattach "colors.thdmeta"\n'
        settings = [compiler, source, "--target", "win-x64", "--native"]

        source.write_text(base + "\n".join((
            "cons.out(c.ColorToInt(c.BLACK))",
            "cons.out(c.ColorToInt(c.RAYWHITE))",
            "cons.out(c.ColorToInt(c.RED))",
            "cons.out(c.ColorIsEqual(c.RED, c.BLUE))",
            "cons.out(c.ColorIsEqual(c.WHITE, c.WHITE))",
            "<Color> imported = c.RAYWHITE",
            "imported.a = 160",
            "cons.out(c.ColorToInt(imported))",
            "<Color> fresh = Color(12, 34, 56, 78)",
            "cons.out(c.ColorToInt(fresh))",
            "cons.out(c.ColorToInt(Color(0, 0, 0, 160)))",
            "cons.out(c.ColorIsEqual(c.RAYWHITE, Color(245, 245, 245, 255)))",
            "cons.out(c.RAYWHITE.a)",
            "cons.out(c.KEY_SPACE)",
        )), encoding="utf-8")
        for level in ("-O0", "-O3"):
            program = work / f"color{level}.exe"
            build = run([*settings, level, "-o", program], work)
            assert "Native" in build.stdout and "Transpiler" not in build.stdout, build
            expected = ["255", "-168430081", "-433506305", "false", "true",
                        "-168430176", "203569230", "160", "true", "255", "32"]
            assert run([program], work).stdout.splitlines()[:len(expected)] == expected

        for bad, message in (
            ("c.ColorToInt(0)", "Expected C record <Color>"),
            ("c.ColorToInt(c.KEY_SPACE)", "Expected C record <Color>"),
        ):
            source.write_text(base + bad + "\n", encoding="utf-8")
            result = run([*settings, "-o", work / "bad.exe"], work, check=False)
            assert result.returncode != 0 and message in result.stderr, result


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:4]))
    print("Windows x64 Raylib Color checks passed")
