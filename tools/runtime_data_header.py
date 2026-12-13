"""Update one generated section of src/runtime_data.hpp."""
from hashlib import sha256
import os
from pathlib import Path
from tempfile import NamedTemporaryFile, gettempdir


def update_runtime_data(src, section, standalone):
    header = (src / "runtime_data.hpp").resolve()
    begin, end = f"// BEGIN {section}\n", f"// END {section}\n"
    opening = "#pragma once\n"
    if not standalone.startswith(opening):
        raise ValueError(f"Missing header prologue for {section}")
    body = standalone[len(opening):].lstrip("\n")
    for include in ("#include <cstddef>\n", "#include <cstdint>\n"):
        if body.startswith(include):
            body = body[len(include):]
    body = body.strip("\n") + "\n"

    # Individual generators can run together. Lock the whole read/modify/write.
    key = sha256(os.path.normcase(str(header)).encode("utf-8")).hexdigest()
    lock_file = Path(gettempdir()) / f"thava-runtime-{key}.lock"
    with lock_file.open("a+b") as lock:
        lock.seek(0)
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX)
        original = header.read_text(encoding="utf-8")
        if original.count(begin) != 1 or original.count(end) != 1:
            raise ValueError(f"Missing or duplicate generated section {section}")
        start = original.index(begin) + len(begin)
        stop = original.index(end, start)
        result = original[:start] + body + original[stop:]
        if result == original:
            return
        with NamedTemporaryFile(mode="w", encoding="utf-8", newline="\n",
                                dir=header.parent, delete=False) as temporary:
            path = Path(temporary.name)
            temporary.write(result)
        try:
            path.replace(header)
        finally:
            if path.exists():
                path.unlink()
