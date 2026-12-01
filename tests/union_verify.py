"""Typed union storage and narrowing checks for native and C++ targets."""
from pathlib import Path
import subprocess


def verify_union(compiler, tmp, backend, runner):
    fixture = Path(__file__).with_name("union_types.thv")
    output = Path(tmp, "union_types.exe" if backend.startswith("pe") or compiler.suffix == ".exe"
                  else "union_types")
    for level in ("-O0", "-O3"):
        subprocess.run([str(compiler), str(fixture), "--backend", backend, level, "-o", str(output)],
                       cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                capture_output=True, encoding="utf-8", timeout=10)
        values = [line for line in result.stdout.splitlines() if line and not line.startswith("[Thava Native]")]
        assert values[:3] == ["14", "Division by zero !", "11"], (backend, values)
        assert len(values) == 19 and all(abs(float(got) - want) < 1e-5 for got, want in
                  zip(values[3:7], (3.3, 2.5, 5.5, 6.0))), (backend, values)
        assert values[7:] == ["<int>", "<dbl>", "<fl>", "float", "<int16>",
                              "4", "5", "<tple>", "7", "ok", "<str>", "error"], (backend, values)

    source = Path(tmp, "bad_union.thv")
    for code, diagnostic in (
        ('{<dbl>; <str>} x = true', b"is not a member"),
        ('{<dbl>; <str>} x = 1.0\nx = true', b"is not a member"),
        ('{<dbl>; <str>} func invalid() { return true }', b"is not a member"),
        ('{<dbl>; <str>} x = 1.0\ncons.out(x * 2.0)', b"Check the current union member"),
        ('{<dbl>; <str>} x = 1.0\nif type(x) is <bl> { skip }', b"must belong"),
        ('{<dbl>; <str>} x = 1.0\n{<int>; <dbl>} y = x', b"outside the destination union"),
        ('{<dbl> <str>} x = 1.0', b"Expected ';' between union members"),
        ('{<dbl>; <str>} func missing() { skip }', b"needs a return value"),
        ('<tple> func pair() { return 1, "two" }', b"Use <multype> for comma-separated returns"),
    ):
        source.write_text(code + "\n", encoding="utf-8")
        result = subprocess.run([str(compiler), str(source), "--backend", backend, "-o", str(output)],
                                cwd=tmp, capture_output=True)
        assert result.returncode and diagnostic in result.stderr, (backend, code, result.stderr)
