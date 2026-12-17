"""Compare Native Win64 object ABI calls with an MSVC C++ executable."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "cpp19.thdmeta" as "abi"\n'
PROGRAM = """
<int64> both = clib.alloc(abi.open_both_size)
abi.open_both(both)
cons.out(abi.right_offset(both), abi.left(both, 2), abi.right(both, 3))
cons.out(abi.base_right(both, 3), abi.left_pmf(both, abi.left_pointer(), 4), abi.right_pmf(both, abi.right_pointer(), 5))

<int64> source = clib.alloc(abi.open_track_size)
<int64> temp = clib.alloc(abi.open_track_size)
abi.open_track(source, 7)
abi.copy_track(temp, source)
<int> copied = abi.consume(temp)
{drop_temp}
cons.out(copied, abi.counts())
abi.move_track(temp, source)
<int> moved = abi.consume(temp)
{drop_temp}
cons.out(moved, abi.track_get(source), abi.counts())
<int64> result = clib.alloc(abi.make_result_size)
abi.make(result, 11)
cons.out({get_result}, abi.counts())
abi.copy_track(temp, result)
<int64> changed = clib.alloc(abi.transform_result_size)
abi.transform(both, changed, temp, 3)
{drop_temp}
cons.out(abi.track_get(changed), abi.counts())
abi.close_track(changed)
abi.close_track(result)
abi.close_track(source)
abi.close_both(both)
clib.free_mem(changed)
clib.free_mem(result)
clib.free_mem(temp)
clib.free_mem(source)
clib.free_mem(both)
cons.out(abi.counts())

<int64> object = clib.alloc(abi.open_virtual_size)
abi.open_virtual(object, 70)
cons.out(abi.vquery(object, 5), abi.base_query(object, 5), abi.vpm(object, abi.virtual_pointer(), 5))
abi.close_virtual(object)
clib.free_mem(object)
cons.out(abi.root_destructed())

<int64> text = clib.alloc(abi.make_text_result_size)
<int64> text_copy = clib.alloc(abi.make_text_result_size)
abi.make_text(text, "Thava C++ handles a nontrivial STL string")
abi.cpp19_copy_text(text_copy, text)
cons.out(abi.consume_text(text_copy))
{drop_text}
abi.cpp19_drop_text(text)
clib.free_mem(text_copy)
clib.free_mem(text)
"""


def cpp19_converter_args(metadata):
    options = []
    for line in metadata.read_text(encoding="utf-8").splitlines():
        fields = line.split()
        if not fields or fields[0] not in ("fn", "cppfn", "cppmethod", "cppvirtual",
                                             "gnucppfn", "gnucppmethod", "gnucppvirtual"):
            continue
        kind, name, symbol, *attributes = fields
        if kind in ("cppvirtual", "gnucppvirtual"):
            slot = attributes.pop(0)
            options.extend(("--cpp-virtual", f"{name}={slot}:{symbol}"))
        else:
            options.append(f"{name}={symbol}")
        for attribute in attributes:
            if attribute.startswith("this:"):
                options.extend(("--cpp-this", f"{name}={attribute[5:]}"))
            if attribute.startswith("pmf:"):
                options.extend(("--cpp-member", f"{name}={attribute[4:]}"))
        if any(attribute.startswith("obj:") for attribute in attributes):
            options.extend(("--cpp-value", name))
    return options


def verify(compiler, metadata, dll, reference, mingw=False):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert len(expected) == 10 and expected[-3:] == ["175 75 175", "1", "41"], expected
    with TemporaryDirectory() as folder:
        work = Path(folder)
        shutil.copyfile(metadata, work / "cpp19.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "cpp19.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        program = PROGRAM.format(
            get_result='abi.track_pmf(result, abi.tracked_pointer())' if mingw else 'abi.track_get(result)',
            drop_temp="abi.close_track(temp)" if mingw else "",
            drop_text="abi.cpp19_drop_text(text_copy)" if mingw else "",
        )
        source.write_text(ATTACH + program, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"cpp19{level}.exe"
            built = run([*command, level, "-o", output], work)
            assert "Success! Native PE executable" in built.stdout, built
            actual = run([output], work).stdout.splitlines()
            assert actual[:len(expected)] == expected, (level, expected, actual)

        allocate = "<int64> object = clib.alloc(abi.open_both_size)\nabi.open_both(object)\n"
        for index, expression in enumerate([
            allocate + "abi.right_pmf(object, abi.null_pointer(), 1)",
            allocate + "abi.right_pmf(object, none, 1)",
            "abi.consume(none)",
            "abi.consume(1)",
        ]):
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            output = work / f"invalid-{index}.exe"
            run([*command, "-o", output], work)
            failure = run([output], work, check=False)
            assert failure.returncode == 1, (expression, failure)


if __name__ == "__main__":
    mingw = sys.argv[5:] == ["--mingw"]
    verify(*(Path(arg).resolve() for arg in sys.argv[1:5]), mingw=mingw)
    compiler = "MinGW" if mingw else "MSVC"
    print(f"Multiple and virtual inheritance, member pointers and nontrivial object lifetime match {compiler}")
