"""Verify console output arguments, separators and endings on one backend."""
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
<int> cv = 42
cons.out("Chu vi :", cv, true, [1, 2])
cons.out("Có", 1.25, sep=" | ", end="!")
cons.out("done")
cons.out("a", "b", "c", sep="",)
cons.out(sep="unused")
<str> func trace(<str> item) {
    cons.out(item, end=";")
    return item
}
cons.out(trace("A"), trace("B"), trace("C"), end=trace("!"), sep=trace("/"))
cons.out()
<int> sep = 17
<int> end = 23
cons.out(sep, end)
"""


def verify_cons_end(compiler, target, runner):
    with TemporaryDirectory() as tmp:
        source = Path(tmp, "ending.thv")
        output = Path(tmp, "ending.exe" if target.startswith("win-") or sys.platform == "win32" else "ending")
        backend = ["--cpp"] if target == "cpp" else ["--target", target, "--native"]
        command = [compiler, source.name, *backend, "-o", output.name]
        source.write_text(SOURCE, encoding="utf-8")
        for level in ("-O0", "-O3"):
            subprocess.run([*command, level], cwd=tmp, check=True)
            result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                    capture_output=True, encoding="utf-8", timeout=10)
            expected = [
                "A2 / B3%! true 1.25|[1, 2]|C", "D", "E4F", "Chu vi : 42 true [1, 2]",
                "Có | 1.25!done", "abc", "", "A;B;C;!;/;A/B/C!", "17 23",
            ]
            assert result.stdout.splitlines()[:len(expected)] == expected, (target, level, result.stdout)

        for code, diagnostic in (
            ('cons.out("A", end=1)', b"end must be a <str>"),
            ('cons.out("A", "B", sep=1)', b"sep must be a <str>"),
            ('cons.out("A", sep="", sep="-")', b"Duplicate cons.out option 'sep'"),
            ('cons.out(end="", end="!")', b"Duplicate cons.out option 'end'"),
            ('cons.out("A", style="")', b"Unknown cons.out option 'style'"),
            ('cons.out("A", end="", "B")', b"Put positional cons.out values before"),
            ('cons.out("A" "B")', b"Expected ',' or ')'"),
        ):
            source.write_text(code + "\n", encoding="utf-8")
            result = subprocess.run(command, cwd=tmp, capture_output=True)
            assert result.returncode != 0 and diagnostic in result.stderr, (code, result.stderr)


if __name__ == "__main__":
    verify_cons_end(str(Path(sys.argv[1]).resolve()), sys.argv[2], sys.argv[3:])
    print(f"Console output verified for {sys.argv[2]}")
