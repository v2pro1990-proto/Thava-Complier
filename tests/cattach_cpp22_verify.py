"""Compare native C++ data-member access with C++ on both Win64 ABIs."""
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

from cattach_verify import run


ATTACH = '@cattach "cpp22.thdmeta" as "abi"\n'
PROGRAM = """
<int64> plain = abi.cpp22_plain()
<int64> both = abi.cpp22_both()
<int64> number = abi.cpp22_number()
<int64> right = abi.cpp22_right()
<int64> left = abi.cpp22_left()
<int64> weight = abi.cpp22_weight()
cons.out(abi.number_get(plain, number), abi.side_get(both, left), abi.side_get(both, right))
abi.number_set(plain, number, -32)
abi.side_set(both, right, 523)
cons.out(abi.cpp22_observe_plain(), abi.side_get(both, left), abi.cpp22_observe_right())
cons.out(abi.weight_get(plain, weight), abi.limit_get(plain, abi.cpp22_limit()))
abi.weight_set(plain, weight, 6.75)
cons.out(abi.cpp22_observe_weight())
"""
EXPORTS = (
    "cpp22_plain", "cpp22_both", "cpp22_number", "cpp22_weight", "cpp22_limit",
    "cpp22_right", "cpp22_left", "cpp22_null_plain", "cpp22_null_both",
    "cpp22_observe_plain", "cpp22_observe_right", "cpp22_observe_weight",
)
ALIASES = (
    "number=field_test::PlainField", "weight=field_test::WeightField",
    "limit=field_test::ConstField", "side=field_test::BothField",
)


def converter_args():
    return [*EXPORTS, *(arg for name in ALIASES for arg in ("--cpp-data", name))]


def verify(compiler, metadata, dll, reference):
    expected = run([reference], reference.parent).stdout.splitlines()
    assert expected == ["-17 101 202", "-32 101 523", "1.25 99", "6.75"], expected
    with TemporaryDirectory() as temp:
        work = Path(temp)
        shutil.copyfile(metadata, work / "cpp22.thdmeta")
        shutil.copyfile(dll, work / dll.name)
        source = work / "data.thv"
        command = [compiler, source, "--target", "win-x64", "--native"]
        source.write_text(ATTACH + PROGRAM, encoding="utf-8")
        for level in ("-O0", "-O3"):
            output = work / f"data{level}.exe"
            built = run([*command, level, "-o", output], work)
            assert "Success! Native PE executable" in built.stdout, built
            actual = run([output], work).stdout.splitlines()[:len(expected)]
            assert actual == expected, (level, actual)

        for index, (expression, diagnostic) in enumerate((
            ("abi.number_get(abi.cpp22_plain(), abi.cpp22_null_plain())", "null C++ data member pointer."),
            ("abi.side_set(abi.cpp22_both(), abi.cpp22_null_both(), 42)", "null C++ data member pointer."),
            ("abi.number_get(abi.cpp22_plain(), none)", "pointer storage cannot be null."),
            ("abi.number_get(none, abi.cpp22_number())", "object cannot be null."),
        )):
            source.write_text(ATTACH + expression + "\n", encoding="utf-8")
            output = work / f"invalid{index}.exe"
            run([*command, "-o", output], work)
            failure = run([output], work, check=False)
            assert failure.returncode == 1 and diagnostic in failure.stdout + failure.stderr, failure

        source.write_text(ATTACH + "abi.limit_set(abi.cpp22_plain(), abi.cpp22_limit(), 1)\n", encoding="utf-8")
        failure = run([*command, "-o", work / "const.exe"], work, check=False)
        assert failure.returncode != 0 and "limit_set" in failure.stdout + failure.stderr, failure


if __name__ == "__main__":
    verify(*(Path(arg).resolve() for arg in sys.argv[1:]))
    print("Data member reads, writes, secondary base, const and null checks match C++")
