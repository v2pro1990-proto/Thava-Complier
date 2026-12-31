"""Compare named C function pointers and address binding with MSVC."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "namedptr.thdmeta" as "abi"\n'
PROGRAM = """
<ScaleFn> func relay(<ScaleFn> function) {
    return function
}

<dbl> func callback(<fl> value, <int> factor) {
    return value * factor + 1.5
}

<ScaleFn> pointer = relay(abi.named_get())
cons.out(pointer.call(2.5, 4))
cons.out(abi.named_invoke(pointer, 2.5, 2))
cons.out(abi.named_invoke(callback, 2.5, 2))
<FnHolder> holder = abi.named_holder()
cons.out(holder.action.call(2.5, 3))
pointer = ScaleFn(abi.named_address(1))
holder.action = pointer
cons.out(holder.action.call(3.5, 4))
"""


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["10.25", "5.25", "6.5", "6", "8"], expected
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "namedptr.thdmeta")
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
            ("<ScaleFn> p = abi.named_get()\np.call(1)", "Wrong argument count"),
            ("<OtherFn> p = abi.named_get()", "ScaleFn"),
            ('<ScaleFn> p = ScaleFn("string")', "requires an address"),
            ('ScaleFn("string").call(2.5, 4)', "requires an address"),
        ]:
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            failure = run(build, work, check=False)
            assert failure.returncode != 0 and diagnostic in failure.stderr, failure

        source.write_text(ATTACH + "<ScaleFn> p = ScaleFn(abi.named_address(0))\np.call(2.5, 4)\n",
                          encoding="utf-8")
        run(build, work)
        failure = run([executable], work, check=False)
        assert failure.returncode != 0 and "null C function pointer" in failure.stdout + failure.stderr, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("Named C function pointers and address binding match MSVC")
