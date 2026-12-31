"""Exercise triple-quoted strings and their source locations."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


SOURCE = r'''<str> name = "Trần"
<int> score = 42
<str> report = """Tên "@{name}"
  Điểm: @{score}"""
cons.out(report)
cons.out("""dấu "" và " giữ nguyên""")
cons.out("""\@{score}\t\\\"\"\"""")
cons.out("""@{("a}" + "b")}""")
cons.out("""[@{\"""one "}" two\"""}]""")
cons.out("""""".len())
cons.out("""
# text inside the string
""" == "\n# text inside the string\n")
<str> func greeting(<str> person) {
    return """Xin chào,
@{person}"""
}
cons.out(greeting(name))
cons.out("done")
'''

EXPECTED = [
    'Tên "Trần"', "  Điểm: 42", 'dấu "" và " giữ nguyên', '@{score}\t\\"""',
    "a}b", '[one "}" two]', "0", "true", "Xin chào,", "Trần", "done",
]


def verify(compiler, target, runner):
    with TemporaryDirectory() as directory:
        root = Path(directory)
        source = root / "triple.thv"
        windows = target.startswith("win-") or sys.platform == "win32"
        binary = root / ("triple.exe" if windows else "triple")
        backend = ["--cpp"] if target == "cpp" else ["--target", target, "--native"]
        build = [str(compiler), source.name, *backend, "-o", binary.name]
        for level, newline in (("-O0", "\r\n"), ("-O3", "\n")):
            source.write_bytes(SOURCE.replace("\n", newline).encode("utf-8"))
            subprocess.run([*build, level], cwd=root, check=True)
            result = subprocess.run([*runner, str(binary)], cwd=root, check=True,
                                    capture_output=True, encoding="utf-8", timeout=15)
            actual = result.stdout.splitlines()[:len(EXPECTED)]
            assert actual == EXPECTED, (target, level, actual)

        for bad, diagnostic, location in [
            ('<str> text = """ok"""\n<str> broken = """open\nstill open', "Unterminated string literal", ":2:16"),
            ('<str> text = """line 1\n  @{unknown}\n"""', "unknown", ":2:5"),
        ]:
            source.write_bytes(bad.replace("\n", "\r\n").encode("utf-8"))
            result = subprocess.run(build, cwd=root, capture_output=True, encoding="utf-8")
            assert result.returncode != 0, result.stdout
            assert diagnostic in result.stderr, result.stderr
            assert f"triple.thv{location}\n" in result.stderr, result.stderr
    print(f"Triple-quoted strings verified for {target}")


if __name__ == "__main__":
    verify(Path(sys.argv[1]).resolve(), sys.argv[2], sys.argv[3:])
