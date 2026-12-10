"""Compare UTF-8 substring results across the compiler backends."""
from pathlib import Path
import subprocess


SOURCE = """<str> mixed = "Aéệ🙂Z"
<int> first = 2
<int64> last = 9223372036854775807
<str> combining = "a\u0301b"
<str> joined = "👩\u200d💻"
cons.out(mixed.getsubstring(first, 4) == "éệ🙂")
cons.out(mixed.getsubstring(3, 3) == "ệ")
cons.out(mixed.getsubstring(4, 4) == "🙂")
cons.out(mixed.getsubstring(-10, 2) == "Aé")
cons.out(mixed.getsubstring(5, last) == "Z")
cons.out(mixed.getsubstring(6, last) == "")
cons.out(mixed.getsubstring(last, last) == "")
cons.out(mixed.getsubstring(4, 3) == "")
cons.out(mixed.getsubstring(0, 0) == "")
cons.out("".getsubstring(1, last) == "")
cons.out(combining.getsubstring(2, 2) == "\u0301")
cons.out(joined.getsubstring(2, 3) == "\u200d💻")
cons.out("abcdef".getsubstring(2, 5) == "bcde")
cons.out(mixed.len() == 11)
"""


def verify_substring(compiler, tmp, backend, runner):
    source = Path(tmp, "substring.thv")
    output = Path(tmp, "substring.exe" if backend.startswith("pe") or compiler.suffix == ".exe" else "substring")
    source.write_text(SOURCE, encoding="utf-8")
    for level in ("-O0", "-O3"):
        subprocess.run([str(compiler), str(source), "--backend", backend, level, "-o", str(output)],
                       cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True, capture_output=True,
                                encoding="utf-8", timeout=10)
        lines = [line for line in result.stdout.splitlines() if line and not line.startswith("[Thava Native]")]
        assert lines == ["true"] * 14, (backend, level, lines)
