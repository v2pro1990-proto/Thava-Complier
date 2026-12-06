"""Verify namespaced source, dynamic library, and C metadata calls."""

import argparse
from itertools import count
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from cattach_verify import run


def verify(compiler, target, metadata=None, dll=None, compile_only=False):
    with TemporaryDirectory() as temp:
        work = Path(temp)
        source = work / "app.thv"
        windows = target.startswith("win-")
        lib_extension = ".thdl" if windows else ".so"
        target_options = ["--target", target, "--native"]
        programs = count()

        def write(name, content):
            path = work / name
            path.write_text(content, encoding="utf-8")
            return path

        def execute(content, expected=None, error=None):
            write(source.name, content)
            extension = ".exe" if windows else ""
            program = work / f"app-{next(programs)}{extension}"
            build = run([compiler, source, *target_options, "-o", program], work, check=error is None)
            if error:
                assert build.returncode != 0 and error in build.stderr, build
                return
            if compile_only:
                return
            if not windows:
                program.chmod(0o755)
            assert run([program], work).stdout.splitlines()[:len(expected)] == expected

        write("first.thv", "<int> func same() { return 10 }\n<int> func local() { return same() + 1 }\n")
        write("second-source.thv", "<int> func same() { return 20 }\n")
        imports = '@attach "first.thv"\n@attach "second-source.thv" as "second"\n'
        execute(imports + 'cons.out(first.local())\ncons.out(second.same())\ncons.out(local())\n',
                ["11", "20", "11"])
        execute(imports + "cons.out(same())\n", error="Ambiguous attached function 'same'")
        execute(imports + "cons.out(first.missing())\n", error="No callable attachment member 'first.missing'")
        execute('@attach "first.thv"\n@attach "second-source.thv" as "first"\n',
                error="Duplicate attachment namespace 'first'")

        for library, value in (("alpha", 30), ("beta", 40)):
            lib_source = write(f"{library}.thv", f"<int> func shared() {{ return {value} }}\n")
            run([compiler, lib_source, *target_options, "--lib", "--secure",
                 "-o", work / (library + lib_extension)], work)
        imports = f'@dlattach "alpha{lib_extension}"\n@dlattach "beta{lib_extension}" as "other"\n'
        execute(imports + 'cons.out("@{alpha.shared()} @{other.shared()}")\n', ["30 40"])
        execute(imports + "cons.out(shared())\n", error="Ambiguous attached function 'shared'")
        execute(f'@dlattach "alpha{lib_extension}"\ncons.out(shared())\n', ["30"])

        if metadata:
            shutil.copyfile(dll, work / dll.name)
            shutil.copyfile(metadata, work / "vector.thdmeta")
            sidecar = metadata.read_text(encoding="utf-8")
            write("other-vector.thdmeta", sidecar)
            imports = '@cattach "vector.thdmeta"\n@cattach "other-vector.thdmeta" as "rv"\n'
            execute(imports + "cons.out(vector.vector_fixture(1, 2).x)\n"
                    "cons.out(rv.vector_fixture(3, 4).y)\n", ["1", "4"])
            execute(imports + "cons.out(c.vector_fixture(1, 2).x)\n",
                    error="Ambiguous C metadata member 'c.vector_fixture'")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("compiler", type=Path)
    cli.add_argument("target")
    cli.add_argument("--metadata", type=Path)
    cli.add_argument("--dll", type=Path)
    cli.add_argument("--compile-only", action="store_true")
    args = cli.parse_args()
    verify(args.compiler.resolve(), args.target, args.metadata, args.dll, args.compile_only)
    print(f"{args.target} attachment namespace checks passed")
