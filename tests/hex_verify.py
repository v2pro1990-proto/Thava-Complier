"""Check hexadecimal integer literals and their diagnostics."""
from pathlib import Path
import subprocess


def verify_hex(compiler, tmp, backend, runner):
    source = Path(tmp, "hex.thv")
    output = Path(tmp, "hex.exe" if compiler.suffix == ".exe" else "hex")
    command = [str(compiler), str(source), "--backend", backend, "-o", str(output)]
    source.write_text("""<int> mask = 0x7fFFffff
<int16> offset = -0x8000
<int64> const wide = 0x12A05F200
<int64> smallest = -0x8000000000000000
<int64> largest = 0x7fffffffffffffff
<int16> bits = 0xFFFF
enum Code { BASE = 0x29, NEXT }
cons.out("@{mask} @{offset} @{wide} @{smallest} @{largest} @{bits}")
cons.out((0X2a & 0x0f) + Code.NEXT)
""", encoding="utf-8")
    for level in ("-O0", "-O3"):
        subprocess.run([*command, level], cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                capture_output=True, encoding="utf-8", timeout=10)
        assert result.stdout.splitlines()[:2] == [
            "2147483647 -32768 5000000000 -9223372036854775808 9223372036854775807 -1",
            "52",
        ], (backend, level, result.stdout)

    for literal, diagnostic in (
        ("0x", b"Invalid hexadecimal integer literal"),
        ("0x2G", b"Invalid hexadecimal integer literal"),
        ("0x8000000000000000", b"outside the signed 64-bit range"),
        ("-0x8000000000000001", b"outside the signed 64-bit range"),
        ("0x10000000000000000", b"outside the signed 64-bit range"),
    ):
        source.write_text(f"<int64> value = {literal}\n", encoding="utf-8")
        result = subprocess.run(command, cwd=tmp, capture_output=True)
        assert result.returncode and diagnostic in result.stderr, (backend, literal, result.stderr)
