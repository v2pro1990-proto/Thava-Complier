"""Check that Linux backends agree on terminal message box choices."""
import os
from pathlib import Path
import subprocess


def verify_messagebox(compiler, tmp, backend, runner):
    source = Path(tmp, "linux_messagebox.thv")
    source.write_text(
        'cons.out(os.showmessagebox(None, "Tiêu đề %s", "Lỗi 100%", OK))\n'
        'cons.out(os.showmessagebox(Warning, "Thava", "Nội dung", OKCancel, W, E))\n'
        'cons.out(os.showmessagebox(Question, "Thava", "Nội dung", YesNo, A, D))\n'
        '<str> buttons = "Yes/No/Cancel"\n'
        'cons.out(os.showmessageboxtop(Question, "Thava", "Nội dung", buttons))\n'
        'cons.out(os.showmessagebox(Error, "Thava", "Nội dung", "RetryCancel"))\n'
        'cons.out(os.showmessagebox(Information, "Thava", "Nội dung", OKCancel))\n'
        'cons.out(os.showmessagebox(Question, "Thava", "Nội dung", YesNoCancel))\n'
        'cons.out(os.showmessagebox(Question, "Thava", "Nội dung", YesNoCancel))\n',
        encoding="utf-8",
    )
    binary = Path(tmp, "linux_messagebox")
    subprocess.run([str(compiler), str(source), "--backend", backend, "-O0", "-o", str(binary)],
                   cwd=tmp, check=True)
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    result = subprocess.run([*runner, str(binary)], cwd=tmp, check=True, env=env,
                            input="\ninvalid\n C \r\nyes\nno\nr\nok\ncancel\n",
                            capture_output=True, encoding="utf-8", timeout=15)
    text = result.stdout
    assert "Tiêu đề %s" in text and "Lỗi 100%" in text, text
    assert text.count("[OK/Cancel] (o/c): ") == 3, text
    prompts = ("[OK] (Enter): 1", "[OK/Cancel] (o/c): 2", "[Yes/No] (y/n): 6",
               "[Yes/No/Cancel] (y/n/c): 7", "[Retry/Cancel] (r/c): 4",
               "[OK/Cancel] (o/c): 1", "[Yes/No/Cancel] (y/n/c): 2", "[Yes/No/Cancel] (y/n/c): 0")
    assert all(line + "\n" in text for line in prompts), text

    if backend == "cpp":
        zenity = Path(tmp, "zenity")
        zenity.write_text(
            '#!/bin/sh\n'
            'case "$*" in\n'
            '  *--extra-button=No*) printf "No\\n"; exit 1 ;;\n'
            '  *--ok-label=Retry*) exit 0 ;;\n'
            '  *--cancel-label=Cancel*) exit 1 ;;\n'
            '  *) exit 0 ;;\n'
            'esac\n',
            encoding="utf-8",
        )
        zenity.chmod(0o755)
        env.update(DISPLAY=":thava-test", PATH=str(tmp) + os.pathsep + env.get("PATH", ""))
        result = subprocess.run([str(binary)], cwd=tmp, check=True, env=env,
                                capture_output=True, encoding="utf-8", timeout=15)
        lines = [line for line in result.stdout.splitlines() if line and not line.startswith("[Thava Native]")]
        assert lines == ["1", "2", "6", "7", "4", "2", "7", "7"], result.stdout
