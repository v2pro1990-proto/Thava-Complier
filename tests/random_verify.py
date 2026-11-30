"""Verify wide random ranges and initial values across launches."""
import subprocess
from pathlib import Path


def verify_random(compiler, tmp, backend, runner):
    source = Path(tmp, "random_ranges.thv")
    source.write_text(
        '<int64> low = -9223372036854775807 - 1\n'
        '<int64> high = 9223372036854775807\n'
        '<int64> full = randint(low, high)\n'
        '<int> above = 0\n'
        '<int> below = 0\n'
        '<int> i = 0\n'
        'while i < 128 {\n'
        '    <int> n = randint(32768, 99999)\n'
        '    if n < 32768 or n > 99999 { exit(1) }\n'
        '    if n > 65535 { above += 1 } else { below += 1 }\n'
        '    <dbl> unit = rand()\n'
        '    if unit < 0.0 or unit >= 1.0 { exit(2) }\n'
        '    <dbl> scaled = rand(-2.5, 4)\n'
        '    if scaled < -2.5 or scaled > 4.0 { exit(3) }\n'
        '    i += 1\n'
        '}\n'
        'if above == 0 or below == 0 { exit(4) }\n'
        'if randint(17, 17) != 17 { exit(5) }\n'
        '<int> reversed = randint(9, -9)\n'
        'if reversed < -9 or reversed > 9 { exit(6) }\n'
        'cons.out(full)\n',
        encoding="utf-8",
    )
    binary = Path(tmp, "random_ranges.exe" if backend.startswith("pe") or compiler.suffix == ".exe"
                  else "random_ranges")
    subprocess.run([str(compiler), str(source), "--backend", backend, "-O0", "-o", str(binary)],
                   cwd=tmp, check=True)
    values = set()
    for _ in range(4):
        result = subprocess.run([*runner, str(binary)], capture_output=True, text=True, cwd=tmp,
                                check=True, timeout=15)
        values.add(int(result.stdout.splitlines()[0]))
    assert len(values) == 4, (backend, values)
