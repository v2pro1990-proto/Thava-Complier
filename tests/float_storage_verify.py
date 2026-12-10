"""Verify binary32 rounding at scalar float storage boundaries."""
from pathlib import Path
import subprocess


SOURCE = """<fl> value = 16777217.0
<dbl> precise = 16777217.0
<fl> shared = 0.0
<fl> func result(<dbl> arg) {
    return arg
}
<bl> func check(<fl> arg) {
    return arg == 16777216.0
}
func update(<dbl> arg) {
    global <fl> shared
    shared = arg
    <fl> local = 16777216.0
    local += 1.0
    cons.out(local == 16777216.0)
}
cons.out(value == 16777216.0)
cons.out(precise == 16777217.0)
value = precise
cons.out(value == 16777216.0)
cons.out(result(precise) == 16777216.0)
cons.out(check(precise))
update(precise)
cons.out(shared == 16777216.0)
"""


def verify_float_storage(compiler, tmp, backend, runner):
    source = Path(tmp, "float_storage.thv")
    suffix = ".exe" if backend.startswith("pe") or compiler.suffix == ".exe" else ""
    source.write_text(SOURCE, encoding="utf-8")
    for level in ("-O0", "-O3"):
        output = Path(tmp, "float_storage_" + level[1:] + suffix)
        subprocess.run([str(compiler), str(source), "--backend", backend, level, "-o", str(output)],
                       cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True, capture_output=True,
                                encoding="utf-8", timeout=10)
        lines = [line for line in result.stdout.splitlines() if line and not line.startswith("[Thava Native]")]
        assert lines == ["true"] * 7, (backend, level, lines)
