"""Build and import a Win64 CPython 3.14 extension using typed Thava records."""
import argparse
from pathlib import Path
import struct
import sys
import sysconfig
from tempfile import TemporaryDirectory

from cattach_cpp26_verify import compile_thava, run


HEADER = """#include <Python.h>
struct MethodTable;
struct MethodTable {
    PyMethodDef add;
    PyMethodDef twice;
    PyMethodDef sentinel;
};
"""

SOURCE = """@cattach "python.thdmeta" as "py"

<int64> func add(<int64> module, <int64> args) {
    if py.PyTuple_Size(args) != 2 {
        py.PyErr_BadArgument()
        return 0
    }
    return py.PyNumber_Add(py.PyTuple_GetItem(args, 0), py.PyTuple_GetItem(args, 1))
}

<int64> func twice(<int64> module, <int64> args) {
    if py.PyTuple_Size(args) != 1 {
        py.PyErr_BadArgument()
        return 0
    }
    <int64> value = py.PyTuple_GetItem(args, 0)
    return py.PyNumber_Add(value, value)
}

<int64> func PyInit_thava_record() {
    <PyMethodDef> add_method = PyMethodDef("add", PyCFunction(add), py.METH_VARARGS, "Add two numbers.")
    <PyMethodDef> twice_method = PyMethodDef()
    twice_method.ml_name = "twice"
    twice_method.ml_meth = PyCFunction(twice)
    twice_method.ml_flags = py.METH_VARARGS
    <MethodTable> table = MethodTable(add_method, twice_method)
    <PyModuleDef> definition = PyModuleDef()
    definition.m_name = "thava_record"
    definition.m_doc = "Module created by Thava."
    definition.m_size = -1
    definition.m_methods = table.add
    # Writing through the pointer must update the inline table, not a copy.
    definition.m_methods.ml_doc = "Add values via CPython."
    return py.PyModule_Create2(definition, py.PYTHON_API_VERSION)
}
"""

CHECK = """import importlib.machinery
import sys
sys.path.insert(0, sys.argv[1])
import thava_record as ext
assert isinstance(ext.__loader__, importlib.machinery.ExtensionFileLoader)
assert ext.__doc__ == "Module created by Thava."
assert ext.add.__doc__ == "Add values via CPython."
assert ext.add(10**100, 29) == 10**100 + 29
assert ext.add(3.25, 7) == 10.25
assert ext.twice(-9) == -18
assert sorted(k for k in vars(ext) if not k.startswith('_')) == ['add', 'twice']
try:
    ext.add(1)
except TypeError:
    pass
else:
    raise AssertionError('wrong arity accepted')
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("converter", type=Path)
    parser.add_argument("--clang-resource-dir", type=Path)
    options = parser.parse_args()
    compiler, converter = options.compiler.resolve(strict=True), options.converter.resolve(strict=True)
    if sys.platform != "win32" or struct.calcsize("P") != 8 or sys.version_info[:2] != (3, 14):
        parser.error("use CPython 3.14 Windows x64")
    include = Path(sysconfig.get_path("include"))
    dll = Path(sys.base_prefix) / "python314.dll"
    resource = [f"-resource-dir={options.clang_resource_dir}"] if options.clang_resource_dir else []

    with TemporaryDirectory(prefix="thava-cpython-record-") as folder:
        work = Path(folder)
        (work / "bindings.h").write_text(HEADER, encoding="ascii")
        (work / "module.thv").write_text(SOURCE, encoding="ascii")
        (work / "check.py").write_text(CHECK, encoding="ascii")
        run(work, converter, "win-x64", "bindings.h", dll, "python.thdmeta",
            "--record", "PyModuleDef", "--record", "PyMethodDef", "--record", "MethodTable",
            "--function-type", "PyCFunction", "--constant", "METH_VARARGS",
            "--constant", "PYTHON_API_VERSION", "PyModule_Create2", "PyNumber_Add",
            "PyTuple_GetItem", "PyTuple_Size", "PyErr_BadArgument",
            "--", "-x", "c", "-std=c17", f"-I{include}", *resource)
        metadata = (work / "python.thdmeta").read_text(encoding="ascii")
        for fragment in ("thava-c-abi 37", "m_name cstr", "m_methods rptr:PyMethodDef",
                         "ml_meth fnref:PyCFunction", "fn PyModule_Create2 PyModule_Create2 ptr ref:PyModuleDef"):
            assert fragment in metadata, metadata
        (work / "bad.thv").write_text(SOURCE.replace("definition.m_methods = table.add",
            "definition.m_methods = table"), encoding="ascii")
        rejected = compile_thava(work, compiler, "bad.thv", "--target", "win-x64", "--native",
                                  "--lib", "-o", "bad.pyd", ok=False)
        assert rejected.returncode and "Expected C record <PyMethodDef>" in rejected.stderr, rejected
        (work / "bad.thv").write_text(SOURCE.replace('definition.m_name = "thava_record"',
            'definition.m_name += "thava_record"'), encoding="ascii")
        rejected = compile_thava(work, compiler, "bad.thv", "--target", "win-x64", "--native",
                                  "--lib", "-o", "bad.pyd", ok=False)
        assert rejected.returncode and "Use '=' to assign a C pointer field" in rejected.stderr, rejected
        for opt in ("-O0", "-O3"):
            output = work / opt[1:]
            output.mkdir()
            compile_thava(work, compiler, "module.thv", "--target", "win-x64", "--native", "--lib",
                          opt, "-o", output / "thava_record.pyd")
            run(work, sys.executable, "-X", "faulthandler", "check.py", output)
            print(f"CPython 3.14 typed PyModuleDef and PyMethodDef import PASS {opt}", flush=True)


if __name__ == "__main__":
    main()
