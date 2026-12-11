# Thava Programming Language

[![CI status for codex/optimizer](https://github.com/v2pro1990-proto/Thava-Complier/actions/workflows/ci.yml/badge.svg?branch=codex%2Foptimizer&event=push)](https://github.com/v2pro1990-proto/Thava-Complier/actions/workflows/ci.yml?query=branch%3Acodex%2Foptimizer%20event%3Apush)
[![Operating systems: Windows and Linux](https://img.shields.io/badge/OS-Windows%20%7C%20Linux-2563eb)](#quick-start)
[![Targets: x86-64, ARM64, and i686](https://img.shields.io/badge/Targets-x86--64%20%7C%20ARM64%20%7C%20i686-2563eb)](#cli-reference)
[![Compiler requires C++17](https://img.shields.io/badge/Compiler-C%2B%2B17-64748b)](#building-the-compiler)
[![MIT License](https://img.shields.io/badge/License-MIT-15803d)](LICENSE)

A systems programming language with direct PE and ELF machine code generation for x86-64, ARM64, and i686, a C++17 transpiler, and embedded-metadata dynamic libraries (`.thdl`). Native builds require no external assembler or linker.

---

## Table of Contents

- [Overview](#overview)
- [Key Features](#key-features)
- [Architecture & Dual-Backend](#architecture--dual-backend)
- [Compilation Benchmarks](#compilation-benchmarks)
- [Building the Compiler](#building-the-compiler)
- [Quick Start](#quick-start)
- [CLI Reference](#cli-reference)
- [Project Structure](#project-structure)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [License](#license)

---

## Overview

Thava is designed to bridge the gap between high-level expressive syntax and low-level bare-metal execution speed. It offers a dual-backend architecture:

1. **Direct Native Machine Code Backend** emits Windows PE32/PE32+ and Linux ELF32/ELF64 executables and libraries without an external assembler or linker. A plain compiler invocation targets x86-64 on the current OS. Select `--target win-i686` or `--target linux-i686` for native i686.
2. **C++17 Transpiler Backend (`--cpp`):** Targets optimized standard C++17, using a host C++ toolchain to compile and link the generated program. This is the path for direct C/C++ header attachments.

---

## Key Features

- **Direct native compilation.** `thavac --native` writes Windows PE or Linux ELF binaries without invoking an external compiler, assembler, or linker. Building `thavac` itself requires a C++17 compiler. An emitted program can still depend on system or third-party libraries it imports. See the [compilation benchmark](#compilation-benchmarks).
- **Native targets.** Windows and Linux targets are available for x86-64, ARM64, and i686. The [CI workflow](.github/workflows/ci.yml) lists the builds and runtime checks for each target. Native i686 does not support C interop.
- **Thava dynamic libraries.** `--lib` builds Windows `.thdl` or Linux `.so` modules. `@dlattach` reads exported signatures from embedded metadata by default. `--lib --secure` writes the metadata to a separate `.thdmeta` file. Native i686 consumers and libraries that share classes or structs need the same declarations on both sides via `@attach`. See the [dynamic library example](examples/07_dynamic_library) and [linkage documentation](docs/DOCUMENTATION.md#dynamic-library-linkage-dlattach).
- **Constants and classes.** `<type> const name = value` declares a read-only binding. Classes support constructors (`func init`), fields, `locvar` for the current object, and `parvar` for the base class. See the [constant checks](tests/const_variables.thv) and [class example](examples/06_oop_classes.thv).
- **Native C ABI imports.** On Windows x64 and ARM64, `@cattach "vendor.thdmeta"` imports supported C ABI exports from a DLL. Calls can use the attachment namespace, for example `vendor.add()`. Windows x64 also supports certain records passed or returned by value. See the [supported signatures](docs/DOCUMENTATION.md#native-imports-from-c-abi-metadata) and [Windows x64 record layout check](tests/cattach_layout_verify.py).
- **C/C++ header interop.** Use `@cattach <header.h>` with `--cpp` and the appropriate host C++ toolchain. Raw header calls use `c.function()`. This path lets the C++ compiler process the header and link any required libraries.
- **Graphics with Raylib.** On Windows x64, a native Thava program can open a window and issue drawing calls through `raylib.dll` using `@cattach "raylib.thdmeta" as "ray"`. The [Raylib metadata example](docs/DOCUMENTATION.md#native-imports-from-c-abi-metadata) covers `InitWindow`, `ClearBackground`, `DrawText`, and color constants. The program uses Raylib as a separate runtime DLL.

---

## Architecture & Dual-Backend

```
                    +--------------------+
                    |  Thava Source Code |
                    |      (*.thv)       |
                    +---------+----------+
                              |
                     [ Lexer & Parser ]
                              |
                    [ AST & Type Checker ]
                              |
                    [ AST Optimization ]
                              |
             +----------------+----------------+
             |                                 |
   [ Native Backend ]                  [ C++ Transpiler ]
   (Direct code generation)                    (With --cpp)
             |                                 |
   x86-64 / ARM64 / i686                g++ / clang++ / cl
       PE and ELF                             |
             |                                 |
             +----------------+----------------+
                              |
                    +---------v----------+
                    |   Native Output    |
                    | (.exe / ELF / .so) |
                    +--------------------+
```

---

## Compilation Benchmarks

This smoke benchmark measures end-to-end compile time for the checked-in [Hello World example](examples/01_hello_world.thv), including compiler startup and writing the executable. It excludes running the generated program.

On a Windows 10 x64 machine (build 19045, Intel Celeron N4020) using Thava commit [`978740f`](https://github.com/v2pro1990-proto/Thava-Complier/commit/978740f) with `--target win-x64 --native -O3`, the median of seven runs after one warm-up was **155 ms**. The resulting executable was **107,008 bytes**. Both figures describe this sample and build configuration.

Run from the repository root with a Windows x64 build of `thavac.exe`.

```powershell
$out = Join-Path $env:TEMP "thava-hello-benchmark-$PID.exe"
$times = foreach ($sample in 0..7) {
    $watch = [Diagnostics.Stopwatch]::StartNew()
    .\thavac.exe examples/01_hello_world.thv --target win-x64 --native -O3 -o $out | Out-Null
    $watch.Stop()
    if ($LASTEXITCODE -ne 0) { throw "Thava compilation failed" }
    if ($sample -gt 0) { $watch.Elapsed.TotalMilliseconds }
}
$medianMs = ($times | Sort-Object)[3]
[pscustomobject]@{ MedianMs = [math]::Round($medianMs, 1); Bytes = (Get-Item $out).Length }
& $out
```

---

## Building the Compiler

### Prerequisites

A modern C++17 compiler (GCC 9+, Clang 10+, or MSVC 2019+).

### Windows (MinGW-w64)

```cmd
clbuild.bat
```

Or manually:

```cmd
g++ -O3 -std=c++17 src\thavac.cpp -Isrc -o thavac.exe
```

### Linux

```bash
make
sudo make install
```

Or using the build script:

```bash
chmod +x build.sh
./build.sh
```

---

## Quick Start

Download the compiler for your operating system and CPU from [GitHub Releases](https://github.com/v2pro1990-proto/Thava-Complier/releases).

### 1. Hello World (`hello.thv`)

```thava
func main() {
    <str> target = "World"
    cons.out("Hello, @{target} from Thava!")
}

main()
```

Compile and run on Windows x86-64.

```powershell
.\thavac.exe hello.thv --target win-x64 -o hello.exe
.\hello.exe
```

Compile and run on Linux x86-64.

```sh
./thavac hello.thv --target linux-x64 -o hello
./hello
```

### 2. Math & Control Flow

```thava
<int> func factorial(<int> n) {
    if n <= 1 {
        return 1
    }
    return n * factorial(n - 1)
}

func main() {
    for <int> i in range(6) {
        cons.out("factorial(@{i}) = @{factorial(i)}")
    }
}

main()
```

### 3. Dynamic Libraries (`.thdl` and `.so`)

Create `math_lib.thv`:

```thava
<dbl> func square(<dbl> x) {
    return x * x
}
```

Save this consumer as `main.thv`. The extensionless name lets the compiler select the library for the target OS.

```thava
@dlattach "math_lib"

func main() {
    <dbl> result = math_lib.square(9.0)
    cons.out("Square of 9.0 is: @{result}")
}

main()
```

Build the library and consumer for the same target. On Windows x86-64, keep the library beside the executable.

```powershell
.\thavac.exe math_lib.thv --target win-x64 --lib -o math_lib.thdl
.\thavac.exe main.thv --target win-x64 -o main.exe
.\main.exe
```

On Linux x86-64, run the following commands from the directory containing both sources.

```sh
./thavac math_lib.thv --target linux-x64 --lib -o math_lib.so
./thavac main.thv --target linux-x64 -o main
./main
```

### 4. Linux i686 on iSH

Extract the Linux i686 archive and keep `build-ish.sh` next to `thavac-linux-i686`. Run the included smoke test from that directory.

```sh
sh ./build-ish.sh --i686_ish.thv -o test-ish
./test-ish
```

---

## CLI Reference

```
Usage: thavac <input.thv> [options]
```

| Flag | Description |
| :--- | :--- |
| `-o <filename>` | Specify the output executable or library filename. |
| `--native` | Enforce direct machine code generation. |
| `--cpp` | Use the C++17 transpiler backend (auto-detects g++, clang++, or cl). |
| `--cxx <compiler>` | Specify custom host C++ compiler command or path (also honors CXX env var). |
| `--lib` | Build as a shared dynamic library (`.thdl` on Windows, `.so` on Linux). |
| `--secure` | With `--lib`, write the export metadata to a separate `.thdmeta` file. |
| `--info <file>` | Inspect metadata and exported signatures in a `.thdl` or `.so` file. |
| `-O0`, `-O1`, `-O2`, `-O3` | Select an [optimization level](docs/DOCUMENTATION.md#optimization-levels--o0-to--o3). |
| `--target win-x64`, `--target linux-x64` | Select Windows or Linux x86-64. |
| `--target win-arm64`, `--target linux-arm64` | Select Windows or Linux ARM64. |
| `--target win-i686`, `--target linux-i686` | Select native Windows or Linux i686. Add `--cpp` to use the C++ toolchain. |

---

## Project Structure

```
Thava_Complier/
|-- src/
|   |-- thavac.cpp             # Main compiler entry point, lexer, parser, type checker
|   |-- native_codegen.hpp     # Direct x86-64 machine code generator
|   |-- x86_encoder.hpp        # x86-64 instruction encoder and fixup resolver
|   |-- pe_emitter.hpp         # Windows PE layout, imports and exports
|   |-- arm64_codegen.hpp      # ARM64 direct code generator
|   |-- arm64_encoder.hpp      # AArch64 instruction encoder
|   |-- elf_emitter.hpp        # Linux ELF64 binary layout builder
|   |-- elf_arm64_emitter.hpp  # Linux ELF ARM64 binary builder
|   |-- i686_codegen.hpp       # Native Windows and Linux i686 code generation
|   |-- elf_i686_emitter.hpp   # Linux ELF32 binary builder
|   |-- ast_optimizer.hpp      # Intermediate AST optimization passes
|   |-- linux_runtime.hpp      # Bare-metal Linux runtime routines
|-- docs/
|   +-- DOCUMENTATION.md       # Comprehensive language reference manual
|-- examples/
|   |-- 01_hello_world.thv     # Basic I/O and string interpolation
|   |-- 02_types_and_operators.thv # Arithmetic, logic, compound assignments
|   |-- 03_control_flow.thv    # If-elif-else, while, range-for loops
|   |-- 04_collections.thv     # Lists, tuples, indexing, and slicing
|   |-- 05_functions.thv       # Recursion and typed function signatures
|   |-- 06_oop_classes.thv     # Classes, fields, constructors, locvar
|   +-- 07_dynamic_library/    # Self-contained dynamic library demo (.thdl)
|-- Makefile                   # Unix build configuration
|-- build.sh                   # Linux compiler build script
|-- build-ish.sh               # Linux i686 compiler launcher for iSH
|-- clbuild.bat                # Windows batch builder
|-- README.md                  # Project documentation
+-- LICENSE                    # MIT License
```

---

## Documentation

Full language documentation, syntax specifications, module attachments, and C interop guidelines are located in [docs/DOCUMENTATION.md](docs/DOCUMENTATION.md).

---

## Contributing

Contributions are welcome. Please check [open issues](https://github.com/v2pro1990-proto/Thava-Complier/issues) before submitting pull requests.

1. Fork the repository.
2. Create your feature branch (`git checkout -b feature/amazing-feature`).
3. Commit your changes (`git commit -m 'Add amazing feature'`).
4. Push to the branch (`git push origin feature/amazing-feature`).
5. Open a Pull Request.

---

## License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.
