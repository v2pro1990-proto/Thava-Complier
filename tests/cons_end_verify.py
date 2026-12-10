"""Verify cons.out endings on one Thava backend."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys


SOURCE = """<str> suffix = " / "
<str> func finish() {
    return "%! "
}
cons.out("A", end="")
cons.out(2, end=suffix)
cons.out("B@{3}", end=finish())
cons.out(true, end=" ")
cons.out(1.25, end="|")
cons.out([1, 2], end="|")
cons.out(end="C")
cons.out()
cons.out("D")
cons.out("E", end="@{4}")
cons.out("F")
"""


def verify_cons_end(compiler, backend, runner):
    with TemporaryDirectory() as tmp:
        source = Path(tmp, "ending.thv")
        output = Path(tmp, "ending.exe" if backend.startswith("pe") or sys.platform == "win32" else "ending")
        command = [compiler, str(source), "--backend", backend, "-o", str(output)]
        source.write_text(SOURCE, encoding="utf-8")
        for level in ("-O0", "-O3"):
            subprocess.run([*command, level], cwd=tmp, check=True)
            result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                    capture_output=True, encoding="utf-8", timeout=10)
            assert result.stdout.splitlines()[:3] == [
                "A2 / B3%! true 1.25|[1, 2]|C", "D", "E4F",
            ], (backend, level, result.stdout)

        for code, diagnostic in (
            ('cons.out("A", end=1)', b"end must be a <str>"),
            ('cons.out("A", sep="")', b"Expected 'end='"),
            ('cons.out("A", end "")', b"Expected '='"),
        ):
            source.write_text(code + "\n", encoding="utf-8")
            result = subprocess.run(command, cwd=tmp, capture_output=True)
            assert result.returncode != 0 and diagnostic in result.stderr, (code, result.stderr)


if __name__ == "__main__":
    verify_cons_end(str(Path(sys.argv[1]).resolve()), sys.argv[2], sys.argv[3:])
