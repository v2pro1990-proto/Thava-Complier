"""Compare calls through DLL-returned function pointers with MSVC."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "funcptr.thdmeta" as "abi"\n'
PROGRAM = """
<FnResult> before = FnResult(10000000000, 2.25, 7)
<FnResult> after = abi.get_record().call(before, 3)
cons.out(abi.get_mixed(1).call(1, 1.5, 2.25, 4, 3.5, 6))
cons.out(after.large)
cons.out(after.real)
cons.out(abi.get_record().call(before, 3).tail)
cons.out(abi.get_text().call("abc", none))
<int64> address = abi.get_address()
cons.out(1 if address != 0 else 0)
cons.out(abi.get_fetch_count())
"""


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["80.25", "10000000003", "6.75", "4", "18446744073709551612", "1", "1"], expected
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "funcptr.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "case.thv"
        executable = work / "case.exe"
        build = [compiler, source, "--target", "win-x64", "--native", "-o", executable]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            level_output = work / f"case{level}.exe"
            run([*build[:-1], level_output, level], work)
            output = run([level_output], work).stdout.splitlines()
            assert output[:len(expected)] == expected, (level, expected, output)

        for expression, diagnostic in [
            ('abi.get_mixed(1).call(1)', 'Wrong argument count'),
            ('abi.get_text().call(55, none)', 'Expected <str>'),
            ('abi.get_address().call()', 'no supported call signature'),
        ]:
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            failure = run(build, work, check=False)
            assert failure.returncode != 0 and diagnostic in failure.stderr, failure

        source.write_text(ATTACH + "abi.get_mixed(0).call(1, 1.5, 2.25, 4, 3.5, 6)\n", encoding="utf-8")
        run(build, work)
        failure = run([executable], work, check=False)
        assert failure.returncode != 0 and "null C function pointer" in failure.stdout + failure.stderr, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("C function-pointer returns and calls match MSVC")
