# Changelog

## v1.0.6

### Language and compiler

- Added `<bytes>` for binary data, with byte literals, slicing, file I/O, and explicit UTF-8 conversion.
- Added triple-quoted `<str>` literals for multiline text and `not in` for negated membership tests.
- `cons.out()` accepts multiple values, with optional `sep=` and `end=`.
- `key.input("Prompt")` infers its type in a typed context. Existing source such as `<int> n = key.input(<int>"Number: ")` remains valid. Fixed floating-point input on Windows ARM64.
- Compacted native machine-code encodings and corrected i686 relocations affected by shorter encodings.

### Windows x64 native interop

- Expanded `cattach-meta` and `@cattach` support for C data exports, C records and arrays, variadic calls, typed function pointers, callbacks, and `__vectorcall` through 256-bit AVX on supported CPUs.
- Expanded MSVC and MinGW-w64 C++ coverage for DLL exports, member pointers and virtual dispatch, object lifetimes, and selected exception and unwind paths. Support depends on the signature, compiler ABI, and metadata. Some cases still require a wrapper. See the [language documentation](DOCUMENTATION.md).
- Added support for building native CPython 3.14 extensions that initialize `PyMethodDef` and `PyModuleDef` using typed records.

### Developer tooling

- Added a Thava Blank Project to the Visual Studio workload, updated syntax highlighting, and switched project template labels to Thava.
- Expanded Windows x64 ABI regression coverage and kept documentation-only changes from triggering compiler builds.

[Compare v1.0.5 and v1.0.6](https://github.com/v2pro1990-proto/Thava-Complier/compare/v1.0.5...v1.0.6)
