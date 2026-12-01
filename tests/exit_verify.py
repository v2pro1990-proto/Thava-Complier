"""Verify early exit and status codes on each backend."""
import os
from pathlib import Path
import subprocess


def verify_exit(compiler, work, backend, runner=()):
    work = Path(work)
    source = work / "exit_case.thv"
    binary = work / ("exit_case.exe" if os.name == "nt" else "exit_case")
    options = ["--cxx", "missing-compiler"] if backend != "cpp" else []
    banner = b"[Thava Native] Build and run successful!"
    cases = [
        ('cons.out("before")\nexit()\ncons.out("after")\n', 0),
        ('''func stop(<int> code) {
    defer { cons.out("deferred") }
    exit(code)
    cons.out("inside")
}
{<dbl>; <str>} value = 2.5
<str> message = "value=@{value}"
cons.clear()
cons.out(message)
value = "Tiếng Việt"
cons.out("value=@{value}")
stop(0)
cons.out("after")
''', 0),
        ('''func stop(<int> code) {
    defer { cons.out("deferred") }
    exit(code + 1)
    cons.out("inside")
}
cons.out("before")
stop(6)
cons.out("after")
''', 7),
    ]
    for i, (code, status) in enumerate(cases):
        source.write_text(code, encoding="utf-8")
        subprocess.run([str(compiler), str(source), "--backend", backend, *options,
                        "-O2", "-o", str(binary)], cwd=work, check=True, timeout=120)
        result = subprocess.run([*runner, str(binary)], cwd=work, capture_output=True, timeout=10)
        expected = [b"before"] if i != 1 else [b"\x1b[2J\x1b[Hvalue=2.5", "value=Tiếng Việt".encode()]
        if status == 0:
            expected.extend([b"", banner])
        assert result.returncode == status and result.stdout.splitlines() == expected, result

    source.write_text('exit("bad")\n', encoding="utf-8")
    bad = subprocess.run([str(compiler), str(source), "--backend", backend, *options,
                          "-o", str(binary)], cwd=work, capture_output=True, timeout=30)
    assert bad.returncode and b"exit() expects an integer status" in bad.stderr, bad
    print(backend, "exit() and exit(code) OK", flush=True)
