"""Check integer literals, unsigned types and byte buffers."""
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
cons.out((0X2a % 0x10) + Code.NEXT)
<int64> operand = 0x100000001
<int64> factor = 3
cons.out(operand == 0x100000001)
cons.out(operand > -0x80000001)
cons.out(operand + 0x100000000)
cons.out(operand - 0x100000000)
cons.out(factor * 0x100000000)
""", encoding="utf-8")
    for level in ("-O0", "-O3"):
        subprocess.run([*command, level], cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                capture_output=True, encoding="utf-8", timeout=10)
        assert result.stdout.splitlines()[:7] == [
            "2147483647 -32768 5000000000 -9223372036854775808 9223372036854775807 -1",
            "52", "true", "true", "8589934593", "1", "12884901888",
        ], (backend, level, result.stdout)

    for literal, diagnostic in (
        ("0x", b"Invalid hexadecimal integer literal"),
        ("0x2G", b"Invalid hexadecimal integer literal"),
        ("0x8000000000000000", b"outside the signed 64-bit range"),
        ("-0x8000000000000001", b"outside the signed 64-bit range"),
        ("0x10000000000000000", b"outside the unsigned 64-bit range"),
    ):
        source.write_text(f"<int64> value = {literal}\n", encoding="utf-8")
        result = subprocess.run(command, cwd=tmp, capture_output=True)
        assert result.returncode and diagnostic in result.stderr, (backend, literal, result.stderr)


    source.write_text("""<uint8> byte = 255
<uint16> word = 0xFFFF
<uint32> dword = 4294967295
<uint64> qword = 0xFFFFFFFFFFFFFFFF
<uint64> floor = 9223372036854775808
<uint64> func identity(<uint64> value) {
    return value
}
cons.out("@{byte} @{word} @{dword} @{qword}")
cons.out("@{qword > floor} @{floor > 0} @{qword == -1} @{floor < -1}")
cons.out("@{qword / 3} @{qword // 2} @{qword % 10} @{qword bshr 63}")
cons.out(identity(qword))
cons.out("@{type(byte)} @{type(qword)} @{type(qword / 3)} @{type(qword) is <uint64>}")
<str> as_text = <str>(qword)
cons.out(as_text)
<str> expanded = "uint64=@{qword}"
cons.out(expanded)
cons.out("@{<uint8>(258)} @{<int16>(word)} @{<int64>(qword)}")
byte += 2
word += 2
dword += 2
qword += 2
cons.out("@{byte} @{word} @{dword} @{qword}")
<uint64> z = 0
try { cons.out(floor / z) } except RuntimeError { cons.out("caught") }
""", encoding="utf-8")
    for level in ("-O0", "-O3"):
        subprocess.run([*command, level], cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                capture_output=True, encoding="utf-8", timeout=10)
        assert result.stdout.splitlines()[:10] == [
            "255 65535 4294967295 18446744073709551615",
            "true true true true",
            "6148914691236517205 9223372036854775807 5 1",
            "18446744073709551615",
            "<uint8> <uint64> <uint64> true",
            "18446744073709551615",
            "uint64=18446744073709551615",
            "2 -1 -1",
            "1 1 1 1",
            "caught",
        ], (backend, level, result.stdout)

    verify_bytes(compiler, tmp, backend, runner)


def verify_bytes(compiler, tmp, backend, runner):
    source = Path(tmp, "bytes_case.thv")
    output = Path(tmp, "bytes_case.exe" if compiler.suffix == ".exe" else "bytes_case")
    source.write_text(r'''<bytes> func identity(<bytes> value) {
    return value
}
<bytes> data = identity(b"A\x00\xFF")
cons.out("@{data.len()} @{data[0]} @{data[1]} @{data[2]} @{type(data[2]) is <uint8>}")
<bytes> joined = data.slice(1, 3) + b"\n"
joined += b"B"
cons.out(bytes.write("payload.bin", joined))
<bytes> copy = bytes.read("input.bin")
cons.out("@{copy.len()} @{copy[0]} @{copy[2048]}")
<bytes> text = bytes.from_utf8("Chào 🙂")
cons.out(text.to_utf8())
<bytes> empty = b""
cons.out(empty.len())
try { cons.out(data[3]) } except RuntimeError { cons.out("bounds") }
try { cons.out(data.to_utf8()) } except RuntimeError { cons.out("cannot decode") }
''', encoding="utf-8")
    Path(tmp, "input.bin").write_bytes(bytes(range(256)) * 8 + b"\xff")
    for level in ("-O0", "-O3", "-Os"):
        subprocess.run([str(compiler), str(source), "--backend", backend,
                        "-o", str(output), level], cwd=tmp, check=True)
        result = subprocess.run([*runner, str(output)], cwd=tmp, check=True,
                                capture_output=True, encoding="utf-8", timeout=10)
        assert result.stdout.splitlines()[:7] == [
            "3 65 0 255 true", "4", "2049 0 255", "Chào 🙂", "0", "bounds", "cannot decode",
        ], (backend, level, result.stdout)
        assert Path(tmp, "payload.bin").read_bytes() == b"\x00\xff\nB", (backend, level)

    for invalid, diagnostic in (
        (r'<bytes> data = b"\xZ0"', b"hexadecimal"),
        ('<bytes> data = "text"', b"<bytes>"),
        ('<bytes> data = b"a"\ncons.out(data)', b".to_utf8()"),
        ('<bytes> data = b"a"\ndata[0] = 66', b"immutable"),
    ):
        source.write_text(invalid + "\n", encoding="utf-8")
        result = subprocess.run([str(compiler), str(source), "--backend", backend,
                                 "-o", str(output)], cwd=tmp, capture_output=True)
        assert result.returncode and diagnostic in result.stderr, (backend, invalid, result.stderr)
