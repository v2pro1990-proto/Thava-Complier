"""Compare MSVC x64 member pointers and small objects with C++ execution."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "msvc24.thdmeta" as "abi"\n'
PROGRAM = """
<int64> owner = abi.abi24_owner()
cons.out(abi.invoke_vector(owner, abi.abi24_vector(), __m128(2, 3, 5, 7), 11, 4.5, 13),
         abi.invoke_variadic(owner, abi.abi24_variadic(), 17, 19, <fl>2.5, 23))
<int64> initial = clib.alloc(abi.small_out_result_size)
<int64> temp = clib.alloc(abi.small_out_result_size)
abi.small_out(initial, 29)
abi.small_copy(temp, initial)
<int> doubled = abi.small_in(temp)
cons.out(abi.abi24_small_get(initial), doubled, abi.abi24_copies())
<int64> composed = clib.alloc(abi.invoke_value_result_size)
<VectorPair> pair = VectorPair(__m128(2, 3, 5, 7), __m128(11, 13, 17, 19))
abi.small_copy(temp, initial)
abi.invoke_value(owner, abi.abi24_value(), composed, pair, temp, __m128(41, 43, 47, 53), 2.5)
cons.out(abi.abi24_small_get(composed), abi.abi24_copies())
clib.free(composed)
clib.free(temp)
clib.free(initial)

<int64> v = abi.abi24_virtual_owner()
<int64> g = abi.abi24_general_owner()
<int64> vo = abi.abi24_virtual_field(0)
<int64> vb = abi.abi24_virtual_field(1)
<int64> go = abi.abi24_general_field(0)
<int64> gb = abi.abi24_general_field(1)
cons.out(abi.virtual_field_get(v, vo), abi.virtual_field_get(v, vb),
         abi.general_field_get(g, go), abi.general_field_get(g, gb))
abi.virtual_field_set(v, vo, 59)
abi.general_field_set(g, gb, 61)
cons.out(abi.virtual_field_get(v, vo), abi.general_field_get(g, gb))

<int64> fields = abi.abi24_fields()
<int64> member = abi.abi24_point()
<Point> copy = abi.point_get(fields, member)
abi.point_set(fields, member, Point(67, 71))
<Point> updated = abi.point_get(fields, member)
cons.out(copy.x, copy.y, updated.x, updated.y)
<int64> slots = abi.abi24_slots()
<int64> read_only = abi.abi24_const_slots()
cons.out(abi.abi24_array_sum(abi.slots_get(fields, slots)),
         abi.abi24_array_sum(abi.const_slots_get(fields, read_only)))
abi.slots_set(fields, slots, abi.abi24_array_input())
cons.out(abi.abi24_array_sum(abi.slots_get(fields, slots)))
"""

DATA_OPTIONS = [
    ("virtual_field", "msvc24::VirtualField@8"),
    ("general_field", "msvc24::GeneralField"),
    ("point", "msvc24::PointField"),
    ("slots", "msvc24::SlotsField"),
    ("const_slots", "msvc24::ConstSlotsField"),
]


def converter_args(metadata):
    options = ["--all-exports"]
    for line in metadata.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if not parts or parts[0] not in {"cppfn", "cppmethod", "cppvcmethod"}:
            continue
        name, symbol = parts[1:3]
        options.append(f"{name}={symbol}")
        if name in {"small_in", "small_out", "invoke_value"}:
            options.extend(["--cpp-value", name])
        if name in {"invoke_vector", "invoke_variadic", "invoke_value"}:
            options.extend(["--cpp-member", f"{name}=single"])
    for name, declaration in DATA_OPTIONS:
        options.extend(["--cpp-data", f"{name}={declaration}"])
    return options


def verify(compiler, sidecar, dll, reference):
    with TemporaryDirectory(prefix="thava-msvc24-") as temp:
        work = Path(temp)
        shutil.copy(dll, work)
        shutil.copy(sidecar, work / "msvc24.thdmeta")
        source = work / "msvc24.thv"
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        expected = run([reference], reference.parent).stdout.splitlines()
        for level in ("-O0", "-O3"):
            exe = work / f"msvc24{level}.exe"
            build = run([compiler, source, "--native", "--target", "win-x64", level, "-o", exe], work)
            if "Success! Native PE executable" not in build.stdout:
                raise AssertionError(build.stdout)
            actual = [line for line in run([exe], work).stdout.splitlines()
                      if line and line != "[Thava Native] Build and run successful!"]
            if actual != expected:
                raise AssertionError((level, expected, actual))

        for model, suffix in (("virtual", "v"), ("general", "g")):
            exe = work / f"{model}-null.exe"
            source.write_text(ATTACH +
                              f"<int64> {suffix} = abi.abi24_{model}_owner()\n"
                              f"cons.out(abi.{model}_field_get({suffix}, abi.abi24_{model}_field(2)))\n",
                              encoding="utf-8")
            run([compiler, source, "--native", "--target", "win-x64", "-o", exe], work)
            rejected = run([exe], work, check=False)
            if rejected.returncode == 0 or "null C++ data member pointer" not in rejected.stdout + rejected.stderr:
                raise AssertionError(rejected)

        source.write_text(ATTACH +
                          "abi.const_slots_set(abi.abi24_fields(), abi.abi24_const_slots(), abi.abi24_array_input())\n",
                          encoding="utf-8")
        exe = work / "const.exe"
        rejected = run([compiler, source, "--native", "--target", "win-x64", "-o", exe], work, check=False)
        if rejected.returncode == 0 or "const_slots_set" not in rejected.stdout + rejected.stderr:
            raise AssertionError(rejected)
        print("MSVC x64 v24 member pointer and small-object calls match the C++ reference.")


if __name__ == "__main__":
    verify(*(Path(value).resolve(strict=True) for value in sys.argv[1:]))
