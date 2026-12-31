# Thava Programming Language: Official Reference Manual

Welcome to the official language specification and technical documentation for **Thava** (`thavac`).

---

## Table of Contents

1. [Language Overview & Design Principles](#1-language-overview--design-principles)
2. [Source Code Representation & Lexical Structure](#2-source-code-representation--lexical-structure)
3. [Type System](#3-type-system)
   - [Primitive Types](#primitive-types)
   - [Collection Types](#collection-types)
   - [First-Class Function Type (`<func>`)](#first-class-function-type-func)
   - [Special Types](#special-types)
   - [Type Casting](#type-casting)
4. [Expressions & Operators](#4-expressions--operators)
   - [Arithmetic Operators](#arithmetic-operators)
   - [Bitwise Operators](#bitwise-operators)
   - [Logical & Comparison Operators](#logical--comparison-operators)
   - [Ternary Conditional Expression](#ternary-conditional-expression)
   - [String Manipulation & Interpolation](#string-manipulation--interpolation)
5. [Statements & Control Flow](#5-statements--control-flow)
   - [Variable Declarations & Assignments](#variable-declarations--assignments)
   - [Constants](#constants)
   - [Global Variables](#global-variables)
   - [Branching (`if`, `elif`, `else`)](#branching-if-elif-else)
   - [Loops (`for`, `range`, `while`)](#loops-for-range-while)
   - [Jump Statements (`break`, `continue`)](#jump-statements-break-continue)
   - [Scoped Context Blocks (`file.open`)](#scoped-context-blocks-fileopen)
   - [Error Raising & Exception Handling (`raise_error`, `throw`, `try`, `except`)](#error-raising--exception-handling-raise_error-throw-try-except)
   - [Deferred Cleanup (`defer`)](#deferred-cleanup-defer)
6. [Functions & Code Generation](#6-functions--code-generation)
   - [Function Declarations & Return Syntax](#function-declarations--return-syntax)
   - [Default Arguments](#default-arguments)
   - [Mutual Recursion & Forward Declarations (`fdfunc`)](#mutual-recursion--forward-declarations-fdfunc)
   - [Inline Functions (`inline func`)](#inline-functions-inline-func)
   - [Function Pointers & Callbacks](#function-pointers--callbacks)
7. [Object-Oriented Programming (OOP) & Structs](#7-object-oriented-programming-oop--structs)
   - [Classes & Single Inheritance](#classes--single-inheritance)
   - [Access Modifiers](#access-modifiers)
   - [Constructors, `locvar`, and `parvar`](#constructors-locvar-and-parvar)
   - [Native Structs](#native-structs)
   - [Enumerations (`enum`)](#enumerations-enum)
8. [Compiler Directives & Foreign Function Interface (FFI)](#8-compiler-directives--foreign-function-interface-ffi)
   - [Modular Inclusions (`@attach`)](#modular-inclusions-attach)
   - [Dynamic Library Linkage (`@dlattach`)](#dynamic-library-linkage-dlattach)
   - [C/C++ Interoperability (`@cattach`, `cfunc`, `c.`)](#cc-interoperability-cattach-cfunc-c)
9. [Standard Libraries Reference](#9-standard-libraries-reference)
   - [`cons` (Console I/O)](#cons-console-io)
   - [`key` (Keyboard Input)](#key-keyboard-input)
   - [`os` (Operating System Services)](#os-operating-system-services)
   - [`time` (Clocks & Dates)](#time-clocks--dates)
   - [`clib` (Dynamic Library Interop & Raw Memory FFI)](#clib-dynamic-library-interop--raw-memory-ffi)
10. [Built-in Collection & String API](#10-built-in-collection--string-api)
    - [String Manipulation (`<str>`)](#string-manipulation-str)
    - [List Operations (`<lst>`)](#list-operations-lst)
    - [Dictionary Operations (`<dict>`)](#dictionary-operations-dict)
11. [File I/O & Scoped Streams (`file.open`)](#11-file-io--scoped-streams-fileopen)
12. [Compiler Architecture & Optimization Pipeline](#12-compiler-architecture--optimization-pipeline)
    - [Compiler Invocation & Flags](#compiler-invocation--flags)
    - [Optimization Levels (`-O0` to `-O3`)](#optimization-levels--o0-to--o3)
    - [Embedded Binary Metadata Format](#embedded-binary-metadata-format)
13. [Target Platforms & ARM64 Architecture](#13-target-platforms--arm64-architecture)
    - [Supported Target Platforms](#supported-target-platforms)
    - [32-bit x86 (i686)](#32-bit-x86-i686)
    - [AArch64 / ARM64 Backend Architecture](#aarch64--arm64-backend-architecture)

---

## 1. Language Overview & Design Principles

**Thava** is a statically typed, compiled systems and application programming language designed to unite the performance and raw memory capabilities of C with the syntactic clarity and rapid development velocity of modern high-level languages.

### Core Architectural Pillars
1. **Self-Contained Direct Code Generation:**
   `thavac` emits machine code for x86-64, ARM64, and i686 directly to Windows PE32/PE32+ or Linux ELF32/ELF64. Native builds require no external linker or assembler. Windows targets use system DLLs, while standalone Linux targets call the kernel directly.
2. **Dual-Backend Resilience:**
   While the direct native backend produces zero-dependency machine code with microsecond build times, Thava also features a transpiler targeting standard C++17. This fallback automatically activates when interfacing with native C++ headers via `@cattach`.
3. **Determinism and Zero-Cost Abstractions:**
   Memory safety is achieved through deterministic scoping rules, RAII context guards (`file.open`), and stack-allocated `defer` tracking rather than garbage collection pause times.

---

## 2. Source Code Representation & Lexical Structure

### Encodings & Files
* Thava source files must be encoded in **UTF-8**.
* Source files use the `.thv` extension.
* Compiled Thava dynamic libraries on Windows use `.thdl` (Thava Dynamic Library) and on Linux use `.so`.

### Comments
```thava
# This is a single-line comment (Python-style)
// This is also a single-line comment (C-style)
/* This is a multi-line comment block */
```

### Identifiers
Identifiers start with an ASCII letter or underscore (`[a-zA-Z_]`) followed by alphanumeric characters or underscores (`[a-zA-Z0-9_]`). Identifiers are case-sensitive (`data` and `Data` are distinct symbols).

---

## 3. Type System

Thava uses angle brackets for type annotations. Write `<type> name = value` for a variable or `<type> const name = value` for a [read-only variable](#constants).

### Primitive Types
| Type | Keyword | Alias | Description |
| :--- | :--- | :--- | :--- |
| Signed 16-bit integer | `<int16>` | | Range −32,768 to 32,767. |
| Signed 32-bit integer | `<int>` | | Range −2,147,483,648 to 2,147,483,647. |
| Signed 64-bit integer | `<int64>` | | Range −9,223,372,036,854,775,808 to 9,223,372,036,854,775,807. |
| Unsigned 8-bit integer | `<uint8>` | | Range 0 to 255. |
| Unsigned 16-bit integer | `<uint16>` | | Range 0 to 65,535. |
| Unsigned 32-bit integer | `<uint32>` | | Range 0 to 4,294,967,295. |
| Unsigned 64-bit integer | `<uint64>` | | Range 0 to 18,446,744,073,709,551,615. |
| Float | `<fl>` | `<float>` | Single-precision type. See the precision note below. |
| Double | `<dbl>` | `<double>` | Double-precision floating-point. |
| Decimal | `<flr>` | | Base-10 decimal with up to 128 digits. |
| Boolean | `<bl>` | `<bool>` | `true` or `false`. |
| String | `<str>` | `<string>` | UTF-8 text. See [String Manipulation](#string-manipulation-str) for indexing and lengths. |
| Byte buffer | `<bytes>` | | Raw binary data. See [Byte buffers](#byte-buffers-bytes). |

### Byte buffers (`<bytes>`)

`<bytes>` stores raw byte values from 0 through 255. Use `b"..."` for literals. Supported escapes are `\xNN`, `\0`, `\n`, `\r`, `\t`, `\"`, and `\\`. Unescaped UTF-8 source characters contribute their UTF-8 bytes. Byte literals do not interpolate values.

```thava
<bytes> packet = b"A\x00\xFF"
<uint8> first = packet[0]
<bytes> payload = packet.slice(1, 3) + b"\n"
cons.out(payload.len())
bytes.write("payload.bin", payload)
<bytes> copy = bytes.read("payload.bin")
cons.out(bytes.from_utf8("Chào").to_utf8())
```

Byte buffers are immutable. Indexing starts at zero. `slice(first, last)` includes `first` and excludes `last`. Invalid indices and ranges raise `RuntimeError`. Concatenation uses `+` or `+=`.

`bytes.read(path)` reads the entire file as bytes. `bytes.write(path, value)` replaces the file and returns the number of bytes written. I/O failures raise `RuntimeError`.

`bytes.from_utf8(text)` encodes a `<str>`. `.to_utf8()` decodes a buffer and raises `RuntimeError` for malformed UTF-8 or a NUL byte, because `<str>` cannot represent embedded NUL.


Integer widths apply to declared values. Use `<int64>` to keep a value such as `5000000000` or a 64-bit native handle.

Unsigned declarations and casts keep the low bits of the destination width. An operation on integer operands with an unsigned operand uses 64-bit unsigned arithmetic, including comparisons, division, and right shift. A signed operand is converted modulo 2⁶⁴ in these expressions. A decimal or hexadecimal literal between `INT64_MAX + 1` and `UINT64_MAX` is unsigned.
The unsigned width is preserved for scalar declarations, casts, and statically typed function arguments and returns. Dynamic collection and union payloads still use the existing integer representation. Unsigned casts currently take an integer operand.

```thava
<uint8> byte = 255
byte += 1
<uint64> maximum = 0xFFFFFFFFFFFFFFFF
cons.out("@{byte} @{maximum / 3}")
```

Integer literals can use hexadecimal notation with `0x` or `0X`. They follow the same signed width rules as decimal literals. Use a leading minus for negative values.

```thava
<int16> offset = -0x78
<int> count = 0x1F4
<int64> const limit = 0X12A05F200
<float> ratio = 2.4
<double> exact = 12
```

Values stored in `<fl>` variables and passed through `<fl>` parameters and returns round to single precision. Intermediate expression evaluation can still differ across backends.

Decimal literals such as `1000000.25` start as `<dbl>`. When formatting finite real values with absolute magnitudes from `1000000` to below `1000000000000`, `cons.out` and string interpolation display ordinary decimal notation and trim trailing fractional zeros. For example, `1000000.0` displays as `1000000` and `-12345678.125` keeps its fraction.

### High-precision decimal (`<flr>`)

A decimal literal used in an `<flr>` expression retains its base-10 digits. Integers can participate directly. Use `<flr>(text)` to parse a string in decimal notation, with an optional sign, or read it directly with `<flr> amount = key.input("Amount: ")`. A previously computed `<fl>` or `<dbl>` value cannot be promoted implicitly.

```thava
<flr> exact = 0.1 + 0.2
<flr> balance = <flr>("12345678901234567890.00000000000000000001")
<flr> third = 1 / 3
cons.out("@{exact} @{exact == 0.3}") # 0.3 true
cons.out(balance * 2)             # 24691357802469135780.00000000000000000002
cons.out(third)                   # 0.33333333333333333333333333333333
```

Addition, subtraction, multiplication, and comparison are exact within the 128-digit capacity. Division truncates toward zero after 32 fractional digits. A result exceeding the capacity, division by zero, or invalid decimal text raises `RuntimeError`. Printing, interpolation, and `<str>(value)` use ordinary decimal notation and trim trailing fractional zeros.

### Collection Types
| Type | Keyword | Alias | Literal example |
| :--- | :--- | :--- | :--- |
| List | `<lst>` | `<list>` | `[1, "two", 3.0]` |
| Tuple | `<tple>` | `<tuple>` | `{10, 20, "label"}` |
| Dictionary | `<dict>` | `<map>` | `{"id": 101, "role": "admin"}` |
| Dynamic value | `<multype>` | | A tagged scalar or collection, such as `1` or `[1, "two"]`. |

Lists and tuples are ordered and indexed from zero. Use a list for portable element updates because tuple mutation depends on the backend. `{}` creates an empty dictionary. Declare a mixed collection as `<multype>` when creating it so native targets keep a type tag on every element.

### First-Class Function Type (`<func>`)
Thava treats functions as first-class citizens without the cryptic syntax of C function pointers. The `<func>` type (aliases: `<fn>`, `<callback>`) stores references to functions with arbitrary signatures:
```thava
<int> func multiply(<int> a, <int> b) {
    return a * b
}

# Variable declaration
<func> operation = multiply

# Invocation
<int> result = operation(7, 8) # 56
```

### Special Types
* `<void>` indicates that a function returns no value.
* `none` is a literal for an absent value. Examples include a missing dictionary value and an empty callback. Whether it can initialize a typed variable depends on that type and backend.
* A class or struct name can appear as a type annotation, such as `<Point>`. See [Classes & Single Inheritance](#classes--single-inheritance) and [Native Structs](#native-structs).

### Type Casting
Use `<target_type>(expr)` to cast a whole expression or `<target_type> value` to cast one operand. Numeric types can also convert when initializing a variable or passing an argument. Converting a finite, in-range floating-point value to an integer drops the fractional part toward zero.

```thava
<dbl> precise = 9.99
<int> truncated = <int>(precise) # 9
<int> negative = <int>(-9.75) # -9

<int> number = 42
<str> as_string = <str>(number) # "42"
```

Casting a `<dbl>` to `<str>` formats the numeric value as text. The examples below show rounding and the removal of trailing zeros.

```thava
cons.out(<str>(1.0 / 3.0))   # 0.333333
cons.out(<str>(2.0 * 3.5))   # 7
```

---

### Union types

Declare a variable or function return with a fixed set of types, separated by semicolons. The supported members are `<int>`, `<fl>`, `<dbl>`, `<flr>`, `<bl>`, `<str>`, and `<tple>`.

```thava
{<dbl>; <str>} func division(<dbl> a, <dbl> b) {
    if b == 0 {
        return "Division by zero!"
    }
    return a / b
}

{<dbl>; <str>} result = division(21, 3)
if type(result) is <dbl> {
    cons.out(result * 2.0)
} else {
    cons.out(result)
}
```

The type test examines the stored member. Within the matching branch, expressions may use the variable as that scalar type. In the other branch of a two-member union, expressions may use it as the remaining type. After the conditional, use another type test to access the value. An assignment is checked against the declared members. Exact matches win. A fractional value can convert to `<fl>` when the union omits `<dbl>` but includes `<fl>`. An assignment from another union requires all of its possible members to fit. This syntax is available for variables and ordinary function returns.

String interpolation such as `"Kết quả: @{result}"` formats the stored member using its actual type.

A comma-separated `return a, b` produces a tuple in a `<tple>` function or in a union-returning function whose union includes `<tple>`. For a plain `<tple>` return, all entries must share one of `<int>`, `<fl>`, `<dbl>`, or `<str>`. Use `<multype>` or a union with `<tple>` to return mixed entries. Functions declared with a scalar return type return a single value.

`type(value)` returns the type name as a string, such as `"<int>"`. As a standalone statement it prints the name. For a union it reports the current member. The expression `type(value) is <type>` compares the exact type. For example, `type(0.2) is <dbl>` is true, and `type(<fl> 0.2) is <fl>` is true after the explicit cast.

## 4. Expressions & Operators

### Arithmetic Operators
* `+` : Addition or string concatenation.
* `-` : Subtraction or unary negation.
* `*` : Multiplication, or string repetition (`"abc" * 3` -> `"abcabcabc"`).
* `/` : Floating-point division.
* `//` : Floor (integer) division.
* `%` : Modulo / remainder.
* `**` : Exponentiation (`2 ** 10` -> `1024`).

### Bitwise Operators
* `band` : Bitwise AND (`a band b`).
* `bor`  : Bitwise OR (`a bor b`).
* `bxor` : Bitwise XOR (`a bxor b`).
* `bnot` : Bitwise NOT (`bnot a`).
* `<<`   : Bitwise shift left (`x << 2`).
* `>>`   : Bitwise shift right (`x >> 2`).
* `bshl` : Keyword alias of `<<` (`a bshl b`).
* `bshr` : Keyword alias of `>>` (`a bshr b`).

### Logical & Comparison Operators
* `and`, `or`, `not` : Boolean logical conjunction, disjunction, and negation.
* `==`, `!=` : Equality and inequality (supports deep equality for collections).
* `<`, `<=`, `>`, `>=` : Relational comparisons.
* `in` tests collection membership or case-sensitive substring membership. `not in` negates the result. For example, `"ava" not in "thavac"` is `false`.

### Ternary Conditional Expression
Thava supports Pythonic inline conditional expressions:
```thava
<str> status = "adult" if age >= 18 else "minor"
```

### String Manipulation & Interpolation
Use three double quotes to write a multiline `<str>`. The value keeps
indentation and leading and trailing newlines. A line ending written as CRLF
in the source becomes a single newline in the string. Escapes and
`@{expression}` work as in ordinary strings. One or two consecutive double
quotes can appear directly in the body. Write `\"\"\"` for three literal double quotes.

```thava
<str> title = "Thava"
<str> message = """Hello from "@{title}".
  This line starts with two spaces."""
cons.out(message)
```

Use `@{expression}` in a string literal to insert a value when the string is evaluated. Interpolated strings can initialize variables, be passed as arguments, be returned by functions, and appear in collections or input prompts. The expressions are evaluated once each, from left to right.

```thava
<str> player = "Trần Minh"
<int> score = 95
<str> message = "@{player}: @{score} points"
cons.out(message)

<str> func summary(<str> name, <int> points) {
    return "@{name}: @{points} points"
}

<str> answer = key.input("@{player}, continue? ")
```

Use `\@{` to write a literal `@{`, and escape quotes inside the enclosing string as `\"`. String, numeric, boolean, and `none` values can be interpolated in string expressions. Formatting collections in string expressions depends on the backend.

---

## 5. Statements & Control Flow

### Empty statement

Use `skip` as a placeholder in a branch, loop, or function body. Execution
continues with the next statement, including within the current loop iteration.

```thava
if a == 10 {
    skip
} else {
    cons.out("non skip")
}
```

### Exiting the program

Use `exit()` to end the process with status `0`. Use `exit(code)` with
an integer to return a different status to the caller or shell, including from
inside a function. Exit immediately terminates the process and skips pending
Thava `defer` actions. Status codes from 0 to 255 are portable between
Windows and Linux. A zero status prints the success banner before exiting.


### Variable Declarations & Assignments
```thava
<int> x = 100
x += 25
x *= 2
```
Compound assignment also works on strings, where `+=` concatenates:
```thava
<str> greeting = "Hello"
greeting += ", "
greeting += name      # "Hello, <name>"
```
`+=` on an `<int>`/`<dbl>` accepts a list element (`total += xs[i]`) on every backend, including `--cpp`. Operators that have no meaning on strings (`-=`, `/=`, `%=`) are rejected at compile time.

#### Constants

Place `const` between the type and the name. A const variable requires an initializer, which can be a runtime expression. The compiler rejects reassignment, compound assignment, and direct writes such as changing a list element through its const name. A const global can be read from functions without a `global` declaration. Objects and collections may still be changed through a shared mutable reference.

```thava
<int> const a = 10
<fl> const b = 2.4
<dbl> const so_thuc = 12
```

#### Function-Level Scoping
Blocks do **not** open a new scope: a variable declared inside `if`, `while` or `for` lives until the end of the enclosing function (or until the end of the program at top level).
```thava
func scan() {
    for <int> i in range(0, 3) {
        <int> last = i
    }
    cons.out(last) # Legal: 2
}
```

### Global Variables
A variable declared at the top level of the program is a **global**. Globals are visible from every function, method and constructor:
```thava
<int> counter = 0
<lst> names = ["ada", "alan"]

<int> func size() -> <int> {
    return names.len()   # reading a global: supported
}

class Report {
    <int> rows;
    func Report() {
        locvar.rows = size()
    }
    <int> func total() {
        return counter + locvar.rows   # reading a global from a method
    }
}
```

Functions can read globals, index global collections, and pass them as arguments on native x86-64, ARM64, and i686, as well as through the C++ transpiler.

To write a global inside a function, method or constructor, declare it in that body before the first write. The type must match the top-level declaration, including integer width. Reading a global needs no declaration. A parameter or local variable with the same name cannot also be declared global in that body.

```thava
<int> counter = 2
<lst> names = ["ada"]
func update() {
    global <int> counter
    global <lst> names
    counter **= 2
    names[0] = "alan"
    names.addval("grace")
}
update()
cons.out("@{counter} @{names[0]}")  # 4 alan
```

The declaration also permits mutation of a global dictionary on backends with dictionary support. For example, after `global <dict> scores`, both `scores["k"] = 1` and `scores.del("k")` update the top-level dictionary. Each called function that writes a global needs its own declaration. Integer globals support `+=`, `-=`, `*=`, `/=`, `%=` and `**=`. Floating-point globals support arithmetic compound assignments except `%=`. Strings support assignment and `+=`. For native global lists, use indexed assignment to replace an element and single-argument `addval(value)` to append.

Top-level code may of course assign globals freely, and a local variable or parameter that shadows a global is assignable as usual:
```thava
<int> total = 0
total = 5              # legal: top-level assignment

func work(<int> total) {
    total += 1         # legal: the parameter shadows the global
}
```

### Branching (`if`, `elif`, `else`)
Braces `{}` are mandatory; parentheses around conditions are optional.
```thava
if x > 200 {
    cons.out("Greater than 200")
} elif x == 200 {
    cons.out("Equal to 200")
} else {
    cons.out("Less than 200")
}
```

### Loops (`for`, `range`, `while`)
Thava provides three primary loop constructs:

#### 1. Python-style Range Loop
The step direction (positive or negative) is evaluated dynamically at runtime:
```thava
for <int> i in range(0, 10, 2) {
    cons.out(i) # Prints 0, 2, 4, 6, 8
}
```

#### 2. Foreach Iteration
Iterates over elements in lists, tuples, dictionaries (keys), or strings:
```thava
for <str> item in ["apple", "banana", "cherry"] {
    cons.out(item)
}
```

#### 3. Classic C-style 3-part Loop
```thava
for <int> i = 0, i < 5, i += 1 {
    cons.out(i)
}
```

#### 4. While Loop
```thava
while active {
    # do work
}
```

### Jump Statements (`break`, `continue`)
Supported inside all loop constructs:
```thava
for <int> i in range(1, 100) {
    if i % 2 == 0 { continue }
    if i > 15 { break }
    cons.out(i)
}
```

### Scoped Context Blocks (`file.open`)
Guarantees that files are closed deterministically upon exiting the scope:
```thava
file.open("config.json", "r") as f {
    <str> content = f.read()
    cons.out(content)
} # Closed automatically
```

### Error Raising & Exception Handling (`raise_error`, `throw`, `try`, `except`)

Thava features a dual-layer error management system supporting both **compile-time semantic assertion failures** and **runtime exception handling**.

#### 1. Raising Explicit Errors (`raise_error`)

The `raise_error` construct allows developers to trigger fatal errors either statically during compilation or dynamically during program execution:

```
raise_error(kind, type, message)
```

* **`kind` (Evaluation Mode):**
  * `c` or `compile`: **Compile-Time Error**. Evaluated during the compiler's semantic analysis and static type-checking pass. If reached or evaluated in static code, `thavac` immediately halts compilation with exit code `1` and outputs:
    ```text
    [Compilation Error (type)]: message at line <line_number>
    ```
    This is ideal for static assertion guards, architecture verification, and configuration invariants.
  * `r` or `runtime`: **Runtime Error**. Evaluated at runtime when execution reaches the statement. Both the Native Machine Code backend and the C++ transpiler emit an error message and terminate the process with exit code `1`:
    ```text
    [Runtime Error (type)]: message
    ```

* **`type` (Error Category):** String expression indicating the error type (e.g. `"ValueError"`, `"TypeError"`, `"IndexError"`, `"SecurityError"`).
* **`message` (Error Description):** String expression detailing the failure cause.

##### Code Examples:

```thava
# Example A: Compile-Time Assertion (kind: c)
# Halts thavac immediately during build time
func verify_environment() {
    # If a static rule or check fails:
    raise_error(c, "PlatformError", "Direct hardware access is not permitted on this architecture")
}

# Example B: Runtime Validation (kind: r)
# Halts application execution when triggered
<dbl> func calculate_square_root(<dbl> value) {
    if value < 0.0 {
        raise_error(r, "ValueError", "Cannot compute square root of a negative number")
    }
    # Calculation continues if value >= 0.0
    return c.sqrt(value)
}

func main() {
    <dbl> res = calculate_square_root(-4.0)
    # Output: [Runtime Error (ValueError)]: Cannot compute square root of a negative number
}
```

#### 2. Throwing Exceptions (`throw` / `raise`)

To throw an exception that can be caught by surrounding handler blocks, use `throw` or `raise`:

```thava
func process_file(<str> filepath) {
    if not os.exists(filepath) {
        throw "Target file was not found: " + filepath
    }
}
```

#### 3. Structured Exception Handling (`try`, `except`)

The `try`-`except` block intercepts thrown exceptions and runtime errors:

```thava
try {
    process_file("config.cfg")
} except RuntimeError as e {
    cons.out("Caught runtime error: @{e}")
} except {
    cons.out("Caught generic unhandled exception")
}
```

### Deferred Cleanup (`defer`)
Statements or blocks declared with `defer` execute right before the surrounding function returns or before the application exits in `main`.
* **LIFO (Last-In, First-Out):** Defers execute in reverse declaration order.
* **Return Value Safety:** Expressions returned by `return` are preserved in registers (`RAX`/`XMM0`) and cannot be corrupted by deferred statements.
```thava
<int> func execute_transaction() {
    cons.out("Start transaction")
    defer cons.out("Cleanup 1: End transaction")
    defer {
        cons.out("Cleanup 2: Flush WAL logs")
    }
    return 100
}
# Output:
# Start transaction
# Cleanup 2: Flush WAL logs
# Cleanup 1: End transaction
```

---

## 6. Functions & Code Generation

### Function Declarations & Return Syntax
Functions can specify return types preceding the name or after an arrow `->`:
```thava
# Standard declaration
<int> func compute(<int> a, <int> b) {
    return a + b
}

# Arrow return syntax
func compute_arrow(<int> a, <int> b) -> <int> {
    return a + b
}

# Void function (no return value)
<void> func log_event(<str> msg) {
    cons.out("[LOG]: " + msg)
}
```

#### Returning mixed values with `<multype>`

A `<multype>` value keeps its runtime type. A variable can be rebound to a different type without a cast.

```thava
<multype> value = 1
value = "ready"
value = true
value = <flr>("1.234567890123456789")
value = [1, "two"]
cons.out(value[1])
```

A `<multype>` function can return a scalar on one branch and a collection or another scalar type on a different branch. `return a, b, c` still returns a list with three elements.

```thava
<multype> func divide(<dbl> a, <dbl> b) {
    if b != 0 { return a / b }
    return "Cannot divide by zero"
}
<dbl> quotient = divide(21, 3)
<str> message = divide(21, 0)
```

When a scalar type is expected, Thava checks the stored runtime type. A list containing one element can still be extracted for compatibility. An empty list, a list with multiple elements, or an incompatible type raises `RuntimeError`. Use `<multype>` to keep the result in its original form.

Rebuild applications that consume scalar `<multype>` values from a `.thdl` module. Updated consumers can still read lists returned by existing modules.

```thava
<multype> func report() {
    return 42, "ok", true
}

<multype> result = report()
cons.out(result[1]) # ok
```

Native x86-64, ARM64, and i686 preserve element types when building, returning, and indexing `<multype>` values. A collection literal in a `<multype>` declaration, argument, or return receives tags for its individual elements. Use a type annotation or explicit cast when doing arithmetic with an indexed element. Lists stored in `<multype>` support indexed assignment, compound updates, `addval(value)`, `addval([index], value)`, `assign([index], value)`, `removeval(value)`, `removeval([index])`, and `delval()` on the native and C++ backends. Negative indexes count from the end. Rebuild native x86-64 and ARM64 modules and their consumers when sharing growable `<multype>` lists across module boundaries.

### Default Arguments
Trailing parameters can specify default values:
```thava
<int> func power(<int> base, <int> exp = 2) {
    return base ** exp
}
cons.out(power(5))    # 25
cons.out(power(5, 3)) # 125
```

### Mutual Recursion & Forward Declarations (`fdfunc`)
When two or more functions call each other recursively, declare their signatures using `fdfunc`:
```thava
<bl> fdfunc is_even(<int> n)
<bl> fdfunc is_odd(<int> n)

<bl> func is_even(<int> n) {
    if n == 0 { return true }
    return is_odd(n - 1)
}

<bl> func is_odd(<int> n) {
    if n == 0 { return false }
    return is_even(n - 1)
}
```

### Inline Functions (`inline func`)
Prefixing a function with `inline` instructs the Thava AST Optimizer to eliminate function call overhead by copying and folding the function body directly into the call site:
```thava
inline <int> func fast_add(<int> a, <int> b) {
    return a + b
}

<int> sum = fast_add(10, 20) # Replaced with 10 + 20 -> 30 at compile-time!
```

### Function Pointers & Callbacks
Pass functions as arguments to implement event loops, filters, and strategy patterns:
```thava
<int> func filter_and_sum(<lst> items, <func> predicate) {
    <int> total = 0
    for <int> val in items {
        if predicate(val) {
            total += val
        }
    }
    return total
}

<bl> func is_positive(<int> x) {
    return x > 0
}

<int> result = filter_and_sum([-5, 10, -2, 20], is_positive) # 30
```

---

## 7. Object-Oriented Programming (OOP) & Structs

### Classes & Single Inheritance
Classes support single inheritance with encapsulation and polymorphism:

#### Constructors, `locvar`, and `parvar`

```thava
class Vehicle {
    <str> brand;
    <int> speed;

    func Vehicle(<str> brand, <int> speed) {
        locvar.brand = brand
        locvar.speed = speed
    }

    <void> func describe() {
        cons.out("Vehicle: " + locvar.brand + " @ " + <str>(locvar.speed) + " km/h")
    }
}

class Car : Vehicle {
    <int> doors;

    func Car(<str> brand, <int> speed, <int> doors) {
        parvar.init(brand, speed)
        locvar.doors = doors
    }

    <void> func describe() {
        cons.out("Car: " + locvar.brand + " (" + <str>(locvar.doors) + " doors)")
    }
}
```

### Access Modifiers
* `public`: Accessible from anywhere (default).
* `protected`: Accessible within the declaring class and derived subclasses.
* `private`: Accessible strictly within the declaring class.

### Native Structs
Structs represent lightweight, contiguous memory layouts:
```thava
struct Vector3 {
    <dbl> x;
    <dbl> y;
    <dbl> z;
}

Vector3 v = Vector3(1.0, 2.5, 0.0)
v.z = 10.0
```

### Enumerations (`enum`)
```thava
enum HttpStatus {
    OK = 200,
    NOT_FOUND = 404,
    SERVER_ERROR = 500
}

<int> code = HttpStatus.NOT_FOUND
```

---

## 8. Compiler Directives & Foreign Function Interface (FFI)

### Modular Inclusions (`@attach`)
Thava provides safe module attachment. Circular inclusions are guarded automatically:
```thava
@attach <math_utils.thv>
@attach "engine/renderer.thv"
```

### Dynamic Library Linkage (`@dlattach`)
When loading a Thava dynamic library (`.thdl` or `.so`), the compiler reads embedded export metadata directly from the binary:
```thava
@dlattach <math_lib.thdl>
# Functions declared in math_lib are now available with full static typing!
```

Import resolution depends on the target:

- **Windows PE x86-64** loads the `.thdl`/`.dll` at run time through the Windows loader (IAT thunks), exactly like before.
- **Windows PE ARM64** builds an ARM64 `.thdl` as a DLL with a PE export table. The consumer imports the functions by name and calls each module's initializer once before running its own top-level code. The module's global values persist across calls. Place the DLLs, including transitive dependencies, beside the executable. Rebuild any ARM64 `.thdl` from before this support with `thavac library.thv --target win-arm64 --lib -o library.thdl`. Native ARM64 calls pass arguments beyond the first eight on the stack, including collection references.
- **Native i686** uses PE32 DLLs on Windows and position-independent ELF32 modules on Linux. Build both sides with the same i686 target. Include matching class and struct declarations with `@attach` when a signature shares those types across the module boundary.
- **`--backend cpp`** keeps its dynamic linking through the host compiler.
- **Native Linux ELF64 (x86-64 and AArch64)** are zero-libc, so the generated program carries its own loader: at start-up it maps the `.so` with `mmap`, applies the module's relocations, runs its top-level initializer once, and calls the exports through the mapped image. The library is **not** inlined, so — exactly like on Windows — the `.so` has to exist at run time; the executable itself stays a single self-contained file. The `.so` is located by its absolute path at compile time, so the directory you run the executable from does not matter.

The Linux ELF64 loaders first open the absolute path recorded at compile time. If that fails, they retry the library by file name in the current working directory.

The native Linux ELF64 loaders reserve a separate address window for each attached library. Attaching the same library twice is de-duplicated. If a library cannot be mapped the program prints
```
[Thava Runtime] cannot load library '/path/to/thava_math.so'
```
and exits with status 1. The library must have been produced by a compiler that writes export offsets (`--lib`), because the loader enters an export at `load base + .text offset + function offset`:
```
error: dynamic library 'lib/thava_math.so' exports no offsets; rebuild it with --lib using this compiler.
```
A library built for another architecture is rejected at compile time, so a stray `thava_math.so` for the wrong target cannot be loaded by accident:
```
error: dynamic library 'thava_math.so' was built for 'x86-64-elf', but this target is 'arm64-elf'.
```
The same mechanism handles `@attach <lib.thdl>` / `@attach <lib.so>` on those targets.

#### External library metadata

Use `--lib --secure` to write Thava's library metadata to a separate file. For example,
`thavac greet.thv --lib --secure --target win-arm64 -o greet.thdl` produces
`greet.thdl` and `greet.thdmeta`. A Linux build named `greet.so` also produces
`greet.thdmeta`. Use separate directories if you keep different builds with the same base name.

Keep the matching `.thdmeta` beside the library when compiling a consumer with
`@dlattach` or inspecting it with `thavac --info`. Standard builds continue to embed
metadata. The flag controls Thava metadata placement. Platform export tables and
any symbols required by the loader are still present.

### C/C++ Interoperability (`@cattach`, `cfunc`, `c.`)

#### Attachment namespaces

Call an attached Thava source function, a Thava dynamic library export, or a C metadata function through the attachment's namespace:

```thava
@attach "helpers.thv"
@dlattach "math.thdl" as "calc"
@cattach "ray-vector.thdmeta" as "rv"

cons.out(helpers.twice(21))
cons.out(calc.add(20, 22))
<Vector2> position = rv.GetMousePosition()
```

The default namespace is the filename stem. Use `as "name"` for a different name or when the stem contains a hyphen. Two different attachments cannot claim the same namespace. The source form qualifies top-level function calls. Source types and variables retain their existing names. Dynamic namespaces qualify exported functions, and C metadata namespaces qualify functions and constants. Raw C header attachments continue to use `c.`.

Existing unqualified Thava calls and `c.` metadata calls still work when the name resolves uniquely. Use qualified calls to select among matching imports. Importing matching exports from two dynamic libraries into the same program requires a Native build.

#### Native imports from C ABI metadata

On native Windows x64 and ARM64, use `@cattach "vendor.thdmeta"` to call exported C ABI functions from a DLL. Build the optional generator once with the libclang development package. For example, on a host with LLVM in `/usr/lib/llvm-21`:

```sh
c++ -std=c++17 tools/cattach_meta.cpp -I/usr/lib/llvm-21/include -L/usr/lib/llvm-21/lib -lclang -o cattach-meta
./cattach-meta win-x64 vendor.h vendor.dll vendor.thdmeta vendor_add -- -Ivendor/include
```

The generator reads declarations for the explicit target and writes a versioned sidecar for the selected functions. It reads headers as C++ by default. For plain C headers, pass `-- -x c -std=c17` with any required include paths or preprocessor defines. Use the same relevant defines as the DLL build. Generate a separate sidecar per architecture.

Pass a DLL path such as `./vendor.dll` to check its PE architecture and selected named exports before writing metadata. An existing DLL basename in the working directory is also checked. A basename without a local file keeps the header-only workflow. The sidecar always stores the runtime DLL basename. Export verification reads the file without loading it and does not validate the DLL's function signatures or resolve forwarded exports.

With a local DLL, `--all-exports` selects functions whose external C declarations match DLL exports by name. A matching declaration with an unsupported signature stops conversion and names the function. Use an explicit list to select a subset. If a DLL exports a function under a different name than the header uses, pass `DECLARATION=EXPORT`. Thava uses the declaration name for the call and Windows looks up the export name. Both names must be identifiers, and the declaration must describe the actual exported function's ABI.

```sh
./cattach-meta win-x64 vendor.h ./vendor.dll vendor.thdmeta --all-exports
./cattach-meta win-x64 vendor.h ./vendor.dll aliased.thdmeta vendor_add=Vendor_Add_v2
```

To generate a usable subset from a large header, add `--skip-unsupported` to
`--all-exports`. The generator lists each skipped matching export and its reason
on standard error, then summarizes the result. Explicit function selections,
constants, header errors and DLL verification errors still fail the command.

```sh
./cattach-meta win-x64 raylib.h ./raylib.dll raylib.thdmeta --all-exports --skip-unsupported --color RAYWHITE --color BLACK -- -x c -std=c17
```

```thava
@cattach "vendor.thdmeta"
cons.out(c.vendor_add(20, 22))
```

Build with `thavac example.thv --target win-x64 --native -o example.exe` and place the matching DLL alongside the executable. Windows resolves the DLL and its named exports when starting the executable. Consumers need only Thava and the DLL with its runtime dependencies. The metadata sidecar and libclang are build inputs for their respective steps.

The first format covers fixed signatures for unmangled C exports, including C++ declarations under `extern "C"`. It supports signed 8/16/32/64-bit and unsigned 8/16/32-bit integers, `bool`, `float`, `double`, pointer handles, `const char*` input as `<str>`, and `void` results. Use `<int64>` for pointers and unsigned 32-bit results that may exceed the signed `<int>` range. A pointer return uses a handle even when the C type points to characters. Standalone 64-bit unsigned parameters and results such as `uint64_t` and `size_t` use `u64`, with results exposed as `<uint64>`. Existing `u8`, `u16` and `u32` signatures keep their current Thava types. Version 17 adds selected decorated MSVC C++ exports on Native Windows x64. Static `.a` archives require a linker. Linux and Windows i686 native metadata imports are outside this version.

The original header form of `@cattach` retains its C++ backend behavior. Use one import form per build. C ABI sidecars and Thava module sidecars both use `.thdmeta` and have distinct contents and directives.

Enums in function signatures use their underlying C integer type. Enums used as parameters and return values can have unsigned 64-bit storage. To import a member's integer value from the header, pass `--constant MEMBER` before the optional Clang flags. Repeat this option for each member. Member names must be unambiguous and values must fit in a signed 64-bit integer. Use `<int64>` to store a value outside the signed 32-bit range.

```sh
./cattach-meta win-x64 vendor.h vendor.dll vendor.thdmeta vendor_set_mode --constant VENDOR_FAST
```

```thava
@cattach "vendor.thdmeta"
c.vendor_set_mode(c.VENDOR_FAST)
```

Constants are compiled into the caller and do not need DLL exports. Sidecars containing constants use version 2. This compiler also accepts version 1 sidecars.

`--constant` also accepts an object-like macro that expands to an integer constant expression, such as `#define VENDOR_FLAGS (0x10U | 0x04U)`. The generator evaluates it using the selected target, include paths and defines. The result must fit in a signed 64-bit integer. String and floating-point macros, function-like macros, and expressions requiring runtime values are outside this option.

On Windows x64, `--color NAME` imports a constant Raylib `Color` macro. The generator checks that `Color` is a C struct with four unsigned byte fields `r`, `g`, `b`, and `a` at consecutive offsets. Windows x64 passes that value through an integer argument slot. Sidecars with these arguments or constants use version 3.

```sh
./cattach-meta win-x64 raylib.h ./raylib.dll raylib.thdmeta InitWindow BeginDrawing ClearBackground DrawText EndDrawing CloseWindow --color RAYWHITE --color BLACK -- -x c -std=c17
```

Raylib `Color` parameters use the same by-value record support as other C
structs. With `@cattach "raylib.thdmeta" as "ray"`, use `ray.RAYWHITE`
directly, assign it to a `<Color>` variable, or use `Color(24, 28, 38, 255)`.
Previous sidecars with `rgba8` parameters also support these forms.

Windows x64 supports passing and returning named C structs by value through
version 4 or newer metadata. The converter records the size, alignment, field types
and field offsets. Version 5 adds named unions, embedded records, fixed arrays
of scalar, pointer, or named record elements, and integer bit fields up to
32 bits. Unsigned 64-bit members, including `uint64_t` and 64-bit `size_t`, retain
`<uint64>` semantics when read directly or through a fixed array index.
Records can occupy up to 512 bytes with alignment up to 16 bytes. The converter
records offsets and alignment for packed structs, including unaligned fields
from `#pragma pack(1)` on Windows x64.
Previous sidecar versions remain readable.

Read a fixed array with a zero-based index such as `result.v[0]` or
`config.projection[0].m0`. Indexes
outside the array raise a runtime error. C fills arrays returned by the DLL,
and default-constructed records start with zeroed array storage. Bit fields
support direct assignment with `=`. For a C union, a positional constructor
initializes its first member. Set the intended member explicitly before sending
the union to a C API that expects a particular member.

An array parameter declared as `T values[N]` uses the ABI of a pointer.
The converter emits `str` for a const character buffer and `ptr` for other
element types. The caller must provide enough storage for what the C function
reads or writes.

Windows x64 metadata version 6 supports pointers to complete named C records as
parameters. Pass a matching Thava record to provide its address. DLL writes through
a mutable pointer update that record, and a `const` binding is only accepted for
a pointer to const. Pass `none` for a null record pointer. Opaque pointers, record
pointer returns and scalar buffers use numeric handles. Pass a C pointer result
or an explicit `<int64>` handle to a record-pointer parameter when the C API
expects an address it previously returned, such as `UnloadImageColors`.
The caller is responsible for the validity and lifetime of numeric handles.
For a writable byte buffer,
use `clib.alloc`, pass its handle and capacity, read it with `clib.peek_u8`, and
call `clib.free_mem` after the DLL stops using it. The caller supplies the capacity
specified by the C API.

Version 6 also supports Windows x64 C callback parameters with fixed scalar
signatures. Pass a locally defined Thava function by name, for example
`lib.run(handler, userdata)`. Use `<int64>` for pointer arguments inside the
callback and signed 64-bit values, or the matching unsigned width for an unsigned
value. The callback address is stable for a given function and C signature, so it
can be passed again to an unregister function. Use `none` when the C API accepts
a null callback. A DLL can invoke a callback immediately, store it for later,
or call it on one of its worker threads after Thava initializes. Keep the
callback and its userdata alive until registration is cleared and all pending
calls finish. Coordinate shared mutable state with the DLL. Handle Thava
exceptions inside the callback. An unhandled exception terminates the process
with the normal runtime diagnostic.

Windows x64 metadata version 7 supports C variadic exports with at least one fixed
parameter. Call them with regular Thava syntax. Extra `<fl>` values are promoted to
C `double`, and booleans and narrow integers use the C integer promotions.
Use `<int64>` or `<uint64>` when the C API expects 64-bit integers, `<str>` for
C string pointers, and `none` for a null pointer. For printf-style functions,
the arguments must match the format string. A metadata signature can use up to
64 parameter slots, including any hidden parameters represented in the signature.

Windows x64 metadata version 8 can import exported C variables for reading.
Select each variable with `--variable NAME` or `--variable DECLARATION=EXPORT`.
This option requires the matching local DLL. The converter checks that the
symbol points to a readable data section. It accepts scalar integer, boolean
and floating-point variables and pointer-valued variables. Array, struct,
thread-local and forwarded data exports remain outside this support.

```sh
./cattach-meta win-x64 vendor.h ./vendor.dll vendor.thdmeta --variable vendor_counter
```

```thava
@cattach "vendor.thdmeta" as "vendor"
cons.out(vendor.vendor_counter)
```

Each access reads the current value from the DLL. C variables remain read-only
in Thava. Use a DLL-provided function to change a C variable.

To select a C++ variable or static data member, pass
`--variable ALIAS=DECORATED_EXPORT`. With metadata version 26, a mutable C++
declaration in a writable PE section supports plain assignment such as
`vendor.counter = 10`. A const declaration or a read-only section permits reads
only.

For a constant-initialized C++ thread-local scalar on Windows x64, pass
`--tls-variable ALIAS=DECORATED_EXPORT` instead. The converter verifies the
local DLL and emits metadata version 29. MSVC and MinGW-w64 with native
TLS can publish the TLS symbol as a DATA export in a module definition
file. For MinGW-w64 emulated TLS,
publish the `__emutls_v.` descriptor with DATA and link against the shared
`libgcc_s_seh-1.dll`. Pass the decorated name of the C++ declaration to the
converter. Each access resolves the calling thread's storage. A mutable
declaration allows assignment, and a const declaration allows reads.

Windows x64 metadata version 9 supports C `__vectorcall` exports with
fixed scalar and pointer signatures. Version 10 adds 128-bit SIMD values and
homogeneous vector aggregates (HVAs). Version 11 adds 256-bit AVX vectors and
HVAs. The converter reads the decorated DLL
export, and Thava calls it through the declaration name as usual.
Use `DECLARATION=EXPORT` when the DLL exposes an alias.

Thava exposes these vector types as imported records:

| C type | Thava constructor | Fields |
| --- | --- | --- |
| `__m128` | `__m128(x, y, z, w)` | Four 32-bit floats |
| `__m128d` | `__m128d(x, y)` | Two 64-bit floats |
| `__m128i` | `__m128i(lo, hi)` | Two unsigned 64-bit lanes |
| `__m256` | `__m256(x0, x1, x2, x3, x4, x5, x6, x7)` | Eight 32-bit floats |
| `__m256d` | `__m256d(x, y, z, w)` | Four 64-bit floats |
| `__m256i` | `__m256i(x, y, z, w)` | Four unsigned 64-bit lanes |

An HVA uses the original C struct name. The converter accepts one to four
contiguous vectors of the same type, as individual fields or fixed-size array
fields. Thava can pass and return those structs by value and access their
fields. Executing a call with 256-bit vectors requires AVX support from the
CPU and operating system. Thava reports a runtime error if AVX is unavailable
when the call is reached. The ABI uses AVX instructions for register transfers.
The DLL determines any additional instruction set requirements for its code.
SIMD arithmetic is handled by the imported functions.

Windows x64 metadata version 12 adds fixed multidimensional array fields
and C callbacks that take or return named structs and unions by value.

Index a multidimensional array with one zero-based index for each dimension,
for example `grid.cells[row][column].value`. Thava checks each dimension
against its own bounds. Fixed array fields are read-only in Thava, and the
DLL can fill or update the fields through a mutable record pointer.

Declare a callback's record parameters and return value with the matching
imported type name. Thava copies by-value inputs into its own records.
Changes inside a callback therefore apply to its copy. Returning a record
passes its bytes back according to the Windows x64 C ABI.

Windows x64 metadata version 13 supports a final flexible array in a C struct.
The first constructor argument sets the array capacity. The remaining
arguments initialize fixed fields in declaration order. A declaration without
an initializer or a constructor with no arguments gives zero capacity.

```thava
@cattach "flex.thdmeta" as "abi"
<int> capacity = 128
<FlexPacket> packet = FlexPacket(capacity, 0xFEDCBA9876543210, 7)
abi.flex_fill_packet(packet, capacity)
cons.out(packet.payload[127])
```

The converter preserves the fixed header size and the array's byte offset
separately. Thava allocates zeroed storage and checks indexes against the
constructor capacity, even if the DLL changes a count field in the header.
For `T rows[][N]`, the capacity counts rows, and each inner index is checked
against its fixed extent.

Pass a flexible record to the DLL through a pointer parameter. Supply a count
within the allocated capacity and keep ownership with Thava. DLL-owned pointers
returned by C functions use numeric handles.

With `--skip-unsupported`, the converter reports the function name, reason,
and declaration location when available.

Windows x64 C ABI metadata version 14 preserves the fixed signature of a
function pointer returned by a C export. Use `.call(...)` directly on the
export's result. Thava checks arguments against the C declaration, uses the
declared return type, and raises `RuntimeError` on a null function pointer.

```thava
@cattach "vendor.thdmeta" as "vendor"
<dbl> result = vendor.get_transform().call(3, 2.5)
```

With version 14 metadata, a returned address can also be stored as `<int64>`. A call needs the signature
on the original import expression. Generic, unprototyped, and unsupported
function-pointer returns are address handles. This includes the generic
`void (*)(void)` shape used by SDL3.

On Windows x64, pass `--function-type Name` to `cattach-meta` for each C
function-pointer typedef you want to use as a Thava type. Version 15 metadata
preserves the signature for assignments, function parameters and return values,
and fields of imported C structs. Invoke the pointer with `.call(...)`.

For example, a header that includes `windows.h` can also declare
`typedef DWORD (WINAPI *ProcessIdFn)(void);`. Convert it with
`--function-type ProcessIdFn` and include `GetProcAddress` and
`GetModuleHandleA` among the exports.

```thava
@cattach "kernel32.thdmeta" as "win"
<ProcessIdFn> get_id = ProcessIdFn(win.GetProcAddress(
    win.GetModuleHandleA("kernel32.dll"), "GetCurrentProcessId"))
cons.out(get_id.call())
```

The same explicit binding works with addresses from `SDL_LoadFunction`. Choose
the typedef that matches the actual C function and keep its library loaded while
the pointer is in use. A call through a null pointer raises `RuntimeError`.

Version 16 extends selected typedefs to signatures that take or return other
selected function pointers, plus `__vectorcall` typedefs for 128-bit and
256-bit vectors and homogeneous vector aggregates. Pass `--function-type`
for each typedef used by such a signature. Use the existing binding
`Type(function)` with a locally defined Thava function to create a callback
with that signature, then store it, pass it to the DLL or call it with
`.call(...)`. Passing the function by name to a C parameter with that
signature uses the same callback entry point.

```thava
<int64> func double_value(<int64> value) {
    return value * 2
}

<TransformFn> transform = TransformFn(double_value)
cons.out(transform.call(21))
```

A selected variadic C typedef can be called through `.call(...)`, with the
usual C promotions for arguments after the fixed parameters. A Thava callback
declares its fixed parameters and a final `<int64>`. For the standard Win64
convention this is a borrowed pointer to the first unnamed argument slot.
For GNU `sysv_abi` this is a borrowed SysV `va_list` address.

#### Direct MSVC C++ imports on Windows x64

Use `cattach-meta --list-cpp HEADER DLL` to list the C++ declarations whose
decorated symbols match a local MSVC DLL. Select an overload by giving its
symbol a Thava alias. The converter checks the header and DLL, then writes the
exact symbol and ABI signature to a version 17 sidecar.

```powershell
cattach-meta --list-cpp cpp_fixture.hpp cpp_fixture.dll
cattach-meta win-x64 cpp_fixture.hpp cpp_fixture.dll model.thdmeta 'mix_int=?mix@demo@@YAHHH@Z' 'mix_real=?mix@demo@@YANNM@Z' 'open_meter=??0BoostMeter@demo@@QEAA@H@Z' 'close_meter=??1BoostMeter@demo@@UEAA@XZ' --cpp-virtual 'score=?score@Meter@demo@@UEBAHH@Z'
```

```thava
@cattach "model.thdmeta" as "model"
cons.out(model.mix_int(20, 22), model.mix_real(4.5, 2.5))

<int64> object = clib.alloc(model.open_meter_size)
model.open_meter(object, 40)
cons.out(model.score(object, 7))
model.close_meter(object)
clib.free_mem(object)
```

An instance method takes the object address as its first argument. A selected
constructor exposes `<alias>_size` and `<alias>_align`. Allocate suitably
aligned storage before construction and call the matching destructor before
releasing caller-owned storage. Use the DLL's own release API for objects the
DLL owns. C++ references are passed as address handles. Trivial C-compatible
records can pass by value, and an instance method returning one uses the MSVC
return buffer after the object pointer.

For a class template specialization such as `std::string`, add
`--cpp-lifetime std::string` to both `--list-cpp` and the conversion command.
The tool locates the copy constructor and destructor for the instantiated
type. Select the exported symbols using `ALIAS=EXPORT`. MSVC DLL authors
can export an explicit instantiation. For MinGW-w64, use the matching
`libstdc++-6.dll` where it exports the relevant members. The collector needs
the matching standard-library headers. Allocate the storage from the
generated size and alignment constants, copy into it and destroy each
constructed object before freeing its storage.

For a Windows x64 C++ function of the form `int consume(T)`, select the
factory returning `T`, its copy and move constructors and its destructor.
Add `--cpp-temporary consume=make,copy,move,destroy` to write v31 metadata.
Calling `abi.consume(existingAddress)` copies the object into temporary
storage. To move from an existing object, select the same export under
a separate alias and use `--cpp-temporary-move` for that alias. The original
object remains the caller's responsibility. Calling `abi.consume(abi.make())`
constructs directly in the argument storage. The Native backend follows
the toolchain's destruction convention when the call returns or throws.

With metadata v32, `--cpp-capture CALL=RTTI_EXPORT` binds an export of
the form `int call(const std::function<int(int)>&)`. The data export
must point to the RTTI for the callable representation with fields
`int (*invoke)(int, int)` and `long long value`. Thava passes a named
`<int> func callback(<int> argument, <int> capture)` and a signed 32-bit
capture as two arguments to `CALL`. The function object carries the
capture by value, including when the C++ DLL copies or moves it.

With metadata v33, `--cpp-observe THROW=RTTI_EXPORT,WHAT` adds a scoped
typed handler to an exported `void THROW()`. The RTTI data export points to
the exact thrown class and `WHAT` names its imported `const char* what()`
member. Call `THROW` from Thava with a named handler accepting an
`<int64>` object address and two `<str>` values for the ABI type name and
`what()` text. Return 0 to handle the exception or a nonzero integer to
rethrow it during the active C++ catch. A normal call returns 0 and a
handled exception returns 1. The object address and `what()` text are
borrowed for the duration of the handler. Exceptions of a different
C++ type propagate. The tested profiles use the shared MSVC or MinGW-w64
C++ runtime.

Add `--cpp-array` when converting a Windows x64 C++ function that takes or
returns `std::array<int, N>` by value. Native Thava accepts a list of signed
32-bit integers in that argument and returns an ordinary `<lst>` for the C++
array result. The current binding accepts extents from 1 through 64. It checks
the list length and integer ranges before calling the DLL. The converter
verifies the C++ layout and writes metadata version 30.

An ordinary import calls the named implementation directly. Use
`--cpp-virtual ALIAS=SYMBOL` for dynamic dispatch when the tool can verify
the slot against the declaring class's exported MSVC vtable. Otherwise use
`--cpp-virtual ALIAS=SLOT:SYMBOL` with the zero-based slot from the matching
DLL's layout. Pass the address of the correct class subobject. The converter
rejects an explicit slot when it contradicts a slot it can verify.

Version 18 also supports MSVC C++ `__vectorcall` exports and methods with
scalar, SIMD and homogeneous vector aggregate signatures. C++ variadic functions
and methods use the default x64 convention with at least one declared parameter
besides `this`. Extra arguments follow the C default promotions, including
promotion of `<fl>` values to double.

To import a function by ordinal, pass `DECLARATION=#ORDINAL` for a C
declaration or `ALIAS=DECORATED#ORDINAL` for a C++ declaration. Supply the
matching local DLL. The converter checks that the ordinal refers to a function
or a forwarded export, and the generated PE imports the ordinal directly.
The declaration determines the signature. Use the ordinal from that DLL's
export table.

```powershell
cattach-meta win-x64 cpp_fixture.hpp cpp_fixture.dll numbered.thdmeta 'ord_c=#37' 'ord_cpp=?ord_cpp@demo@@YAHH@Z#42'
```

Version 19 adds these MSVC Windows x64 object ABI modes:

- **Base subobjects.** Use `--cpp-this ALIAS=OFFSET` to adjust the incoming
  object pointer before a direct or virtual call. For a virtual base, use
  `--cpp-this ALIAS=VBPTR:ENTRY:OFFSET`. The first offset locates the vbptr
  inside the object, and `ENTRY` is a byte offset into that vbtable. The signed
  table entry is relative to the vbptr's address. The final offset applies
  after finding the base. Take these offsets from the matching DLL's MSVC
  class layout.
- **Pointers to member functions.** Bind a prototype with
  `ALIAS=DECORATED` and choose its MSVC representation with
  `--cpp-member ALIAS=single`, `multiple`, `virtual:VBPTR`, or `general`.
  Call `alias(object, member_pointer_address, args...)`. The address points
  to the member pointer representation in DLL memory. The declared prototype
  supplies the parameter and result types. Use the representation selected
  by the DLL's compiler flags and inheritance model.
- **Virtual-base lifetime.** A selected constructor with a virtual base
  initializes the complete object. To destroy it through a virtual base,
  select the destructor slot with `--cpp-virtual ALIAS=SLOT:SYMBOL` and
  supply the matching receiver adjustment. This call runs the virtual
  destructor in place. Release caller-owned storage separately.
- **Nontrivial values.** Use `--cpp-value ALIAS` for supported MSVC indirect
  object signatures. For a by-value parameter, allocate aligned storage and
  construct or copy or move a fresh temporary into it before the call.
  The normal MSVC call consumes and destroys that temporary. After return
  the storage can be reused or freed. For an object returned by value, pass
  an uninitialized output buffer first for free or static functions, or
  immediately after the receiver for instance methods. The sidecar exposes
  `<alias>_result_size` and `<alias>_result_align`. The caller owns the
  returned object's lifetime and invokes its matching destructor.

Use the exact headers, toolchain ABI and runtime configuration of the DLL for
nontrivial types such as `std::string`. C++ exceptions must be handled inside
the DLL.


#### Additional Windows x64 C++ signatures

- For an explicitly instantiated function template, pass a selector such as
  `--cpp-template "math::twice<int>"` to both `--list-cpp` and the conversion
  command. Select the decorated symbol listed for the instance with the usual
  `ALIAS=EXPORT` argument. The converter checks that the DLL already exports it.
- A small class with nontrivial copy or move through a member or base can use
  `--cpp-value` and the same caller-supplied storage as other indirect objects.
  For supported small classes with a user-provided ordinary constructor and
  trivial copy and destruction, arguments use the native record representation.
  An MSVC return that uses a hidden result buffer still requires `--cpp-value`.
- Version 26 supports deleting destructors through a known vtable slot.
  Use `--cpp-virtual ALIAS=SLOT:EXPORT --cpp-delete ALIAS` and select the
  deleting slot for that DLL and compiler. The export identifies the virtual
  destructor declaration. Call the alias on a DLL-owned object that can be
  deleted through that receiver, and treat its address as invalid after the call.

- The converter maps `wchar_t` and `char16_t` to `<uint16>`, `char8_t` to
  `<uint8>`, and `char32_t` to `<uint32>`. Select `-- -std=c++20` for a header
  that uses `char8_t`.
- MSVC `long double` maps to `<dbl>`. MinGW-w64 x64 `long double` uses
  `<Win64LongDouble>` to carry its 80-bit representation between DLL calls.
  Use the DLL to compute with it or explicitly convert the result to `double`.
  Thava preserves the payload and leaves the thread's x87 control word as it is.
- If POD types in different C++ namespaces share a name, pass
  `--record-alias first::Cell=FirstCell --record-alias second::Cell=SecondCell`
  with the selected C++ exports. Use `<FirstCell>` and `<SecondCell>` in Thava.
- Version 26 supports 128-bit SIMD in fixed, default-convention C++ free and
  static member function signatures. For example, the argument `__m128` is
  passed by address to a copy and a return value of that type arrives in XMM0.

- Version 27 supports fixed-layout POD records up to 1,024 bytes with alignment
  up to 64 bytes in native Windows x64 C++ by-value arguments and returns.
  Win64 copies indirect arguments into aligned temporary storage and reserves
  an aligned return buffer when required. A single expression is still subject
  to the native frame limit for simultaneous stack temporaries.

#### Base subobjects, C++ fields and callbacks on Windows x64

- Use `--cpp-base ALIAS` with a decorated constructor or destructor export to
  operate on an existing base subobject. On MSVC the converter clears the
  hidden complete-object flag for a constructor with virtual bases. On MinGW
  use `--list-cpp --mingw HEADER DLL --cpp-base` to find the C2 and D2 exports.
  For a GNU base with virtual bases, pass the appropriate sub-VTT pointer
  immediately after `this`. The most-derived object owns its virtual bases.
- C++ functions can pass and return supported pointers to members by value.
  Narrow representations use unsigned integers and wider ones use records
  with opaque words. Import an incomplete MSVC layout with
  `--cpp-member-value NAMESPACE::TYPEDEF` so Clang evaluates its size.
- `--cpp-field ALIAS=CLASS::FIELD` emits `ALIAS_get(object)` and, for a mutable
  field, `ALIAS_set(object, value)` for a public scalar or POD field of a
  non-POD class. Supply a pointer to the declaring class subobject.
- `--cpp-data-object ALIAS=TYPEDEF` computes a borrowed address to a mutable
  nontrivial field through a data-member pointer. The address is valid while
  the owner and field are alive. Use the exported C++ copy constructor and
  assignment operator for object copies and assignments.
- A locally defined callback for a named variadic function-pointer type takes
  its fixed parameters followed by an `<int64>` handle to the first variadic
  slot. Win64 uses 8-byte slots and applies the usual C promotions. Read a
  promoted integer with `clib.peek32`. Read the IEEE binary64 bits of a
  promoted float with `clib.peek64`. The handle is valid during the callback.
- A fixed-signature named callback that returns a supported nontrivial C++
  object maps to a Thava function with no return value. Its first parameter is
  the caller's result address as `<int64>`. Construct the object there using
  its exported constructor. The C++ caller owns destruction.
- The [Win64 v28 ABI tests](../tests/cattach_cpp28_verify.py) also exercise
  RTTI, downcasts, crosscasts and a typed C++ throw from Native Thava. These
  examples use the matching C++ runtime entry points and type descriptors.
  The MSVC cast needs the vfptr location for the source subobject. The GNU
  throw uses allocation and type information from the same runtime.

#### MinGW-w64 C++ DLLs and guarded exceptions

Version 20 supports Win64 DLLs compiled with MinGW-w64 GCC. Select the GNU
C++ ABI when listing or importing exports:

```powershell
cattach-meta --list-cpp --mingw model.hpp model.dll
cattach-meta win-x64 model.hpp model.dll model.thdmeta --mingw 'mix=_ZN4demo3mixEii'
```

The converter reads the header using Clang's Windows GNU target. Supply the
library's include paths and preprocessor definitions after `--` when needed.
Use aliases to distinguish overloads. Constructor and destructor imports
select the complete-object `C1` and `D1` entry points. Constructors expose
the size and alignment of the object, including its virtual bases. Use
`--cpp-this ALIAS=OFFSET` for a constant secondary-base adjustment and
`--cpp-virtual ALIAS=SLOT:SYMBOL` for a method slot counted from that
subobject's vtable address point. Use a complete destructor for destruction
in place. Version 21 adds these GNU C++ ABI modes:

- `--cpp-this ALIAS=vtable:ENTRY:OFFSET` reads a signed virtual-base offset
  from `ENTRY` bytes before the current vtable address point, then applies
  the final `OFFSET`. Supply the negative, eight-byte-aligned entry from
  the class layout that matches the DLL. When dispatching through a virtual
  base, the method slot is relative to that base's address point.
- `--cpp-member ALIAS=itanium` calls a MinGW-w64 x64 member function pointer.
  Pass the object address followed by the address of the member pointer
  representation. The representation supplies the receiver adjustment and
  the code address or virtual slot.
- `--cpp-value ALIAS` supports indirect GNU by-value parameters and results.
  Construct each argument temporary in aligned storage before calling.
  The **caller** destroys the temporary and releases its storage after the
  call. Result storage comes first for free or static functions and immediately
  after the receiver in the Thava call to an instance method. The caller
  destroys the returned object. Match the DLL's standard-library configuration.
  For legacy libstdc++ `std::string`, pass `-- -D_GLIBCXX_USE_CXX11_ABI=0`
  to the converter, along with any header search flags.
- GNU `sysv_abi` supports `noexcept` free and static C++ functions on
  Windows x64. Version 38 metadata covers POD structs with nested records
  and fixed arrays, unions by value, and aggregate or variadic callbacks.
  Select callback typedefs with `--function-type TYPEDEF` and pass
  `--mingw`. A Thava variadic callback declares its fixed parameters and
  a trailing `<int64>` containing a borrowed SysV `va_list` address. It can
  pass the address to a compatible native function that reads the list.
  The address is valid for the duration of that callback. Calling a variadic
  function or pointer from Thava supports the existing scalar arguments
  and C promotions for the unnamed arguments.

To catch C++ exceptions, export a fixed-signature `extern "C" int ... noexcept`
wrapper from the DLL and select it with `--cpp-guard NAME`. The header
`tools/cattach_exception_guard.hpp` supplies `thava::cppGuard`:

```cpp
extern "C" __declspec(dllexport) int read_value(int input, int* output) noexcept {
    return thava::cppGuard([&] { *output = compute_value(input); });
}
```

Import it with `cattach-meta win-x64 model.hpp model.dll model.thdmeta read_value --cpp-guard read_value`.
With a MinGW DLL, add `--mingw` immediately after the output filename if
the sidecar also imports GNU C++ declarations. With a local DLL, `--all-exports`
can discover the wrapper named by `--cpp-guard`. The converter checks that
the wrapper is exported and has a supported signature even with
`--skip-unsupported`. The guarded import returns
`void` in Thava. Read results through output parameters after success.
The DLL returns `0` on success, `1` for `std::exception`, and `2` for a
nonstandard C++ exception. Thava turns a failure status into a catchable
`RuntimeError` with a category message. The C++ runtime unwinds DLL frames
and runs destructors before reporting failure. Keep the entire C++ throw path
on the DLL side of the guard. OS exceptions and unwinding through generated
Thava frames are outside this mechanism. Catch the translated error in the
calling Thava function when its callers depend on `defer` cleanup.

#### C++ pointers to data members

For Win64 metadata version 22, select a C++ `using` alias or `typedef` with
`--cpp-data ALIAS=NAMESPACE::TYPEDEF`. For example, given
`using ScoreField = int Widget::*` in namespace `demo`, pass
`--cpp-data score=demo::ScoreField`. Use `--mingw` when the header and DLL
use the GNU C++ ABI.

The converter exposes `alias_get(object, member_pointer_address)` and, for a
mutable field type, `alias_set(object, member_pointer_address, value)`. The
member pointer address must refer to stored C++ member-pointer bytes, such as
the address published by a DLL getter. Pass an object compatible with the
declared pointer owner. C++ can convert a base member pointer to a derived
owner before publishing it, including when the member belongs to a secondary
base. Thava applies the offset and reads or writes the field in Native code.

Version 22 supports scalar fields in the GNU x64 offset representation and
the four-byte MSVC representation for single or multiple inheritance.
Version 24 adds the MSVC virtual and general representations. For the
eight-byte virtual representation, the converter infers the virtual base
pointer offset for simple owners without a vftable whose nonvirtual bases
are nonempty POD classes with pointer-sized multiples and alignment at most
eight bytes. For complex layouts, pass `--msvc-layout FILE` with a report
generated by MSVC `cl /d1reportAllClassLayout` using the same flags and headers
as the DLL. The converter matches the owner name and size and accepts a
unique vbptr offset. Use `--cpp-data ALIAS=TYPEDEF@VBPTR` when the report is
unavailable or ambiguous. The twelve-byte
general representation carries this offset in the member-pointer bytes.
Thava checks the object pointer, the storage address and the encoded null
value before accessing the field.

Version 24 also supports MSVC pointers to fixed-layout C-compatible record
fields and fixed-size scalar array fields within the metadata size limits.
Record getters return a copy. Array getters return a borrowed address that
is valid while the field storage is alive. An array setter copies the full
field size from a readable source address. A const field has only a getter.
Version 25 adds these record and array accessors for the MinGW-w64 GNU
data-member pointer representation, including a pointer adjusted to a
secondary base.

#### Combined C++ signatures on Windows x64

Metadata version 23 adds support for these combinations:

- Select an instance method with `--cpp-member ALIAS=MODEL` and
  `--cpp-value ALIAS` to call through a member function pointer and receive
  an indirect object result on MSVC or MinGW-w64. In Thava the call is
  `alias(object, member_pointer_address, result_storage, args...)`.
  The backend places the result buffer after the adjusted receiver for
  MSVC and before it for MinGW.
- On MSVC, `--cpp-value ALIAS` also supports the indirect object parameters
  and results of a selected `__vectorcall` export. A free or static
  function takes result storage first. A method takes it after the object
  pointer. SIMD and homogeneous vector aggregate parameters keep their
  `__vectorcall` register mapping.

Version 24 accepts MSVC member function pointers with `__vectorcall` or
the default variadic convention. The Thava-only pointer storage argument
does not occupy a machine argument slot. For a variadic method the declared
method must have a fixed parameter before `...`. The backend applies C
default argument promotions to the extra arguments.

Version 24 also accepts indirect 1-, 2-, 4- and 8-byte MSVC C++ values with
a user-provided copy or move constructor and a trivial destructor.
Construct argument temporaries in aligned storage. For nontrivial
destructors, the MSVC callee destroys the parameter temporary and MinGW
requires the caller to destroy it after return. The caller destroys any
returned object that requires destruction.

Version 25 supports variadic GNU member function pointers with at least
one declared parameter before `...`. Use `--cpp-member ALIAS=itanium`.
The call keeps the GNU receiver adjustment and applies default promotions
to the extra arguments. Version 25 also accepts indirect small GNU values
with a user-provided copy or move constructor and a trivial destructor
when selected with `--cpp-value ALIAS`. The caller supplies the object
storage, as it does for other GNU indirect values.

#### C++ exceptions crossing Native Win64 frames

The Windows x64 backend emits PE unwind records for generated Thava functions,
class methods, and C callback thunks. A foreign C++ exception can propagate
through those frames to a C++ handler. The test DLLs throw a typed C++ object
and an integer through a Thava callback, class method, and user function, then
verify the handler, both C++ destructors, and a subsequent callback. The MSVC
and MinGW-w64 fixtures each use their own exception runtime.

With `@cattach` in a Native Windows x64 program, an MSVC C++ exception
can be caught as `RuntimeError` by Thava's `try`/`except`. The error message
identifies an MSVC exception. Both standard and nonstandard C++ exception
objects use that message. C++ handlers closer to the throw still take
precedence. During unwind, C++ frames run their destructors and each
Thava frame being left runs its active `defer` statements in LIFO order.
A defer registered in the frame that catches the exception stays pending
until that frame exits. MSVC then destroys the caught exception object
before Thava enters the handler body. This path uses no `--cpp-guard`.

MinGW-w64 x64 DLLs using GCC's SEH exception runtime also translate
directly to `RuntimeError`, with the same destructor and defer behavior.
Thava uses `__cxa_begin_catch` and `__cxa_end_catch` from the module that
owns the exception. These entries are provided by shared libstdc++.
A DLL with a statically linked C++ runtime can export those entries using a
module-definition file. If they are private, generate version 35 metadata with
`--mingw --cpp-private-eh` and the matching unstripped DLL. Thava verifies the
loaded DLL's timestamp, image size, and an export's relative address before
calling its private catch routines. Regenerate the sidecar after relinking the
DLL. For a stripped DLL, pass `--mingw --cpp-private-eh-symbols ORIGINAL.dll`
with the unstripped image from the same build. The converter compares mapped
sections before accepting offsets from that image. When the matching symbol
information is unavailable, export the catch routines or use `--cpp-guard`.

Windows hardware exceptions are outside this translation. The Win64
unwind records are independent of the `.thdmeta` version.

#### Typed Win64 records for native DLLs

Pass `--record STRUCT` to `cattach-meta` to emit a named C struct or union
even when it appears only through a pointer. This uses C ABI metadata v37.
A `const char*` field can be initialized from a Thava string. A pointer to
another selected mutable record holds that record's address and field
access follows it. Select named callback typedefs with
`--function-type TYPEDEF` to initialize function-pointer fields with native
Thava callbacks. Unselected callback fields are opaque addresses.

For a CPython 3.14 extension, select `PyModuleDef`, `PyMethodDef`,
`PyCFunction`, `METH_VARARGS` and `PYTHON_API_VERSION` from the headers.
A named table record can embed contiguous `PyMethodDef` entries with a
zero-initialized last entry. Set `definition.m_methods` to the first entry
and pass `definition` to `PyModule_Create2`. Export `PyInit_<name>` from a
Native `--lib -o <name>.pyd` build. Keep the definition, method table and
strings alive while CPython retains them. The CI fixture imports and calls
two methods from the resulting DLL on CPython 3.14 x64.

#### Windows x64 ABI verification

Run the fixture matrix in an x64 Visual Studio developer shell with Python and
MinGW-w64 on the path. CI runs the same command with `--require-avx`.

```powershell
python tests/cattach_win64_matrix.py .\thavac.exe
```

For a real-library audit, supply a built converter and the SDL3 VC development
package for x64. The audit resolves `windows.h` from the installed SDK, scans the
current `kernel32.dll` and SDL3 exports, and compiles the probes using the generated
sidecars. MSVC calls the same DLLs for the reference output. Supplying the
converter also regenerates the MSVC fixture sidecars and compares them with the
committed versions.

```powershell
python tests/cattach_win64_matrix.py .\thavac.exe --converter .\cattach-meta.exe --sdl3 C:\SDL3 --report-dir abi-report
```

The report counts functions matched between the headers and DLL exports, records
the reason for each skipped signature, and lists the APIs actually executed at
`-O0` and `-O3`. The probes cover SDL3 rectangles, floats, properties and a callback.
The Windows SDK probe covers text, process handles, system info and time
conversion. The conversion counts and the runtime probe counts measure different
stages of verification. Use `--real-only` to rerun just the installed DLL probes.

For Raylib, call `ray.GetMousePosition()` to receive a `<Vector2>`, use
`Vector2(3, 4)` to construct one, and pass the value to `math.Vector2Length()`.
The converter uses the C struct tag as the Thava type name, so `Texture2D`
from Raylib's header becomes `<Texture>`. Pass that value directly to
`ray.DrawTexture()` and `ray.UnloadTexture()`. Pointer fields expose numeric
handles.

To call external C libraries or C++ headers, attach the header and declare signatures with `cfunc`:
```thava
@cattach <math.h>

<dbl> cfunc sin(<dbl> rad)
<dbl> cfunc cos(<dbl> rad)

<dbl> val = c.sin(1.57) # Explicit C namespace invocation
```
The `c.` namespace is only assumed when the program does **not** declare its own variable named `c`. If it does, `c.field` and `c.method(...)` are ordinary member access, so a variable called `c` behaves like any other:
```thava
<Car> c = Car()
cons.out("speed = @{c.speed}")
c.drive(10)
```

---

## 9. Standard Libraries Reference

Thava comes equipped with built-in standard modules that provide essential runtime and operating system capabilities.

### `cons` (Console I/O)
* `cons.out(value, ...)` prints values separated by a space and ends with a newline. Use `sep=` to choose a separator and `end=` to choose an ending. Both options take a `<str>` expression and follow the values in either order. `cons.out()` writes a newline and `cons.out(end="...")` writes just the supplied text.
* `cons.clear()`: Clears the terminal screen and moves the cursor to the top-left corner (ANSI `ESC[2J ESC[H`). Takes no arguments and is only valid as a statement.

```thava
<str> name = "World"
<int> count = 42
cons.out("Hello @{name}, count: @{count}")
cons.out("Interpolated: @{name} has @{count * 2} items")
cons.out("Chu vi :", 42)
cons.out("A", "B", sep=" / ", end="!\n")
cons.out("Progress", end=": ")
cons.out(count)
```

### `key` (Keyboard Input)
* `key.press()` waits for the next recognized key in the console and returns a `<str>` key name immediately. The key does not need to be followed by Enter, and it is not echoed. Pass `"KEY_ENTER"` to wait for one key or `["KEY_LEFT", "KEY_RIGHT"]` to wait for one of several keys. Keys outside the filter are consumed while the call continues to wait. ASCII letters use uppercase names such as `KEY_A`. Other printable characters use `KEY_` followed by the character. Named keys include `KEY_ESCAPE`, `KEY_ENTER`, `KEY_SPACE`, `KEY_TAB`, `KEY_BACKSPACE`, the arrow keys, Home, End, Insert, Delete, Page Up/Down, and F1–F12 when the terminal sends them. The console reports only keys it delivers to the program. A standalone modifier or a system shortcut may not produce a key. Invalid or empty filters and redirected standard input raise `RuntimeError`. `key.input()` can read a line after the call returns.

  The optional second argument is a `<str>` prompt. It is displayed as written before waiting, without an added newline. Use `ANY` as the first argument to show a prompt and accept any recognized key.

  ```thava
  key.press(ANY, "Press any key to continue")
  key.press("KEY_A", "Press A to continue")
  key.press(["KEY_LEFT", "KEY_RIGHT"], "Choose a direction: ")
  ```

  Assign the returned key name to a `<str>` and compare it to choose an action. Each call waits for one press.

  ```thava
  <str> pressed = key.press(["KEY_LEFT", "KEY_RIGHT"])
  if pressed == "KEY_LEFT" {
      cons.out("Left")
  } elif pressed == "KEY_RIGHT" {
      cons.out("Right")
  }
  ```

* `key.input(prompt)` writes the prompt and reads a line. A typed variable, function parameter or return value can determine how to parse it as an integer, `<fl>`, `<dbl>`, `<flr>` or `<bl>`. With no such context, it returns `<str>`. Both legacy forms, `key.input(<type>"prompt")` and `key.input(<type>, "prompt")`, still use their explicit input type.
* `key.input.upper(<str>, prompt)`: Reads a line of input and converts all characters to uppercase.
* `key.input.lower(<str>, prompt)`: Reads a line of input and converts all characters to lowercase.
* `key.input.title(<str>, prompt)` applies Unicode titlecase on native i686 and the C++ backend. Native x86-64 and ARM64 return the line unchanged for this form. To apply titlecase on every backend, use `key.input(<str>, prompt).title()`.

```thava
<int> age = key.input("Enter your age: ")
<str> command = key.input.lower(<str>, "Action [run/stop]: ")
```

### `os` (Operating System Services)
Provides high-performance platform utilities:
* `os.system(<str> cmd) -> <int>`: Executes a command string in the host system shell and returns the exit status code.
* `os.getcwd() -> <str>`: Returns the current working directory path.
* `os.chdir(<str> path) -> <bl>`: Changes the current working directory.
* `os.exists(<str> path) -> <bl>`: Returns `true` if a file or directory exists at `path`.
* `os.is_file(<str> path) -> <bl>`: Returns `true` if `path` is a regular file.
* `os.is_dir(<str> path) -> <bl>`: Returns `true` if `path` is a directory.
* `os.getsize(<str> path) -> <int>`: Returns file size in bytes (-1 on failure).
* `os.listdir(<str> path) -> <lst>`: Returns a list of filenames contained in directory `path`.
* `os.mkdir(<str> path) -> <bl>`: Creates a directory.
* `os.rmdir(<str> path) -> <bl>`: Removes an empty directory.
* `os.remove(<str> path) -> <bl>`: Deletes a file from the filesystem.
* `os.rename(<str> old_path, <str> new_path) -> <bl>`: Renames or moves a file.
* `os.getenv(<str> var_name) -> <str>`: Retrieves the value of an environment variable.
* `os.setenv(<str> var_name, <str> val) -> <bl>`: Sets or updates an environment variable.
* `os.getpid() -> <int>`: Returns the unique process ID of the current running process.
* `os.cpu_count() -> <int>`: Returns the number of logical CPU cores available.
* `os.sleep(<int> milliseconds)`: Suspends execution for the specified time interval.
* `os.showmessagebox(icon, title, content, buttons[, mode[, titleIcon]])`: Displays a standard Windows message box. Omit the mode or pass `A` for the Windows ANSI code page. Pass `W` for Unicode, including Vietnamese text. The mode can also be written as `"A"` or `"W"`. The Windows title bar icon defaults to `D` (hidden). Pass `E` to show the Windows application icon, independently of the icon in the message body. Both options are also accepted as strings. Linux uses UTF-8 and accepts both Windows options for portable source code. Native Linux targets prompt in the terminal. The C++ backend uses Zenity when available on a graphical desktop and falls back to the same terminal prompts. Terminal input accepts the full button name or its first letter, and `OK` alone waits for Enter. The return value is `IDOK` (1), `IDCANCEL` (2), `IDRETRY` (4), `IDYES` (6), or `IDNO` (7). End of input before a choice returns 0. Call `os.showmessageboxtop()` with the same arguments to keep the dialog above other windows on Windows. On Linux it behaves like `os.showmessagebox()`.

  ```thava
  os.showmessagebox(None, "Thava", "Xin chào Việt Nam!", OK, W, E)
  ```

### `time` (Clocks & Dates)
* `time.timestamp() -> <int>`: Returns the current Unix epoch time in seconds.
* `time.millis() -> <int>`: Returns high-resolution epoch time in milliseconds.
* `time.now(<str> format) -> <str>`: Returns the current time formatted according to the specifier string (e.g., `"YYYY-MM-DD HH:mm:ss"`).
* `time.date() -> <str>`: Returns date in standard `"YYYY-MM-DD"` format.
* `time.year() -> <int>`: Current 4-digit calendar year (e.g. `2026`).
* `time.month() -> <int>`: Current month (`1` - `12`).
* `time.day() -> <int>`: Current day of month (`1` - `31`).
* `time.hour() -> <int>`: Current hour in 24-hour format (`0` - `23`).
* `time.minute() -> <int>`: Current minute (`0` - `59`).
* `time.second() -> <int>`: Current second (`0` - `59`).

### `clib` (Dynamic Library Interop & Raw Memory FFI)
Where supported, `clib` loads shared libraries (`.dll` on Windows, `.so` on Linux) and reads or writes memory in the current process. For i686, use the C++ backend for C interop. Store library handles and pointers in `<int64>` on 64-bit targets.

* `clib.load(<str> path) -> <int>`: Loads a dynamic shared library into the address space and returns an opaque library handle.
* `clib.free(<int> handle) -> <bl>`: Unloads the library from memory.
* `clib.has(<int> handle, <str> symbol) -> <bl>`: Checks if an exported function symbol exists in the library.
* `clib.call(<int> handle, <str> symbol, args...) -> <int>`: Calls an exported C-ABI function returning a 64-bit integer.
* `clib.call_dbl(<int> handle, <str> symbol, args...) -> <dbl>`: Calls an exported function returning a 64-bit double precision float.
* `clib.call_str(<int> handle, <str> symbol, args...) -> <str>`: Calls an exported function returning a null-terminated `const char*`.
* `clib.alloc(<int> bytes) -> <int>`: Allocates a contiguous heap block and returns its 64-bit memory pointer.
* `clib.free_mem(<int> ptr) -> <void>`: Deallocates a heap block allocated via `clib.alloc`.
* `clib.peek_u8(<int> ptr, <int> offset) -> <int>`: Reads an 8-bit unsigned byte.
* `clib.peek32(<int> ptr, <int> offset) -> <int>`: Reads a 32-bit signed integer.
* `clib.peek64(<int> ptr, <int> offset) -> <int>`: Reads a 64-bit signed integer.
* `clib.peek_f(<int> ptr, <int> offset) -> <dbl>`: Reads a 32-bit C float and returns it as a Thava double.
* `clib.poke32(<int> ptr, <int> offset, <int> val) -> <void>`: Writes a 32-bit integer into memory.
* `clib.poke64(<int> ptr, <int> offset, <int> val) -> <void>`: Writes a 64-bit integer into memory.
* `clib.poke_f(<int> ptr, <int> offset, <dbl> val) -> <void>`: Writes a 64-bit float into memory.

---

### Secure random integers

`randsecint(min, max)` draws an integer uniformly from the inclusive range. Both bounds must be integers. Reversed bounds are exchanged. With no arguments, `randsecint()` draws from the full signed 64-bit range.

```thava
<int64> value = randsecint()
<int> index = randsecint(0, alphabet.len() - 1)
```

Thava reads directly from the operating system, using `BCryptGenRandom` on Windows and `/dev/urandom` on Linux and iSH. If the source is unavailable, the call raises `RuntimeError`. Use this function to choose characters for passwords or generate random authentication codes. `rand()` and `randint()` remain available for ordinary random sampling.

## 10. Built-in Collection & String API

Thava variables of string and collection types feature built-in methods with seamless dot-notation syntax:

### String Manipulation (`<str>`)
* `s.len() -> <int>` returns the UTF-8 byte count.
* `s.upper() -> <str>`: Returns an uppercase copy.
* `s.lower() -> <str>`: Returns a lowercase copy.
* `s.strip() -> <str>`: Trims leading and trailing whitespace.
* `s.title() -> <str>`: Applies titlecase to the first character of each whitespace-delimited word and lowercase to the rest.

The three string case methods and `key.input.upper` / `key.input.lower` use Unicode 17.0 UTF-8 case mappings. Mappings can expand a character, such as `ß` to `SS` in uppercase. Thava applies unconditional case mappings without Unicode normalization or locale-specific rules.

* `s.find(<str> substr) -> <int>`: Returns the 0-based index of the first occurrence of `substr` (-1 if not found).
* `s.count(<str> substr) -> <int>`: Counts non-overlapping occurrences of `substr`.
* `s.replace(<str> old_str, <str> new_str) -> <str>`: Replaces all occurrences of `old_str` with `new_str`.
* `s.split(<str> delimiter) -> <lst>`: Splits string into a list of substrings.
* `s.startswith(<str> prefix) -> <bl>`: Returns `true` if string starts with `prefix`.
* `s.endswith(<str> suffix) -> <bl>`: Returns `true` if string ends with `suffix`.
* `s[index] -> <str>` returns one Unicode code point at a zero-based index. Negative or out-of-range indexes return `""`.
* `s.getsubstring(<int> start, <int> end) -> <str>` takes a one-based, inclusive range of Unicode code points on all backends. Bounds are clipped to the string, and an empty or reversed range returns `""`. A combining mark or a code point within a joined emoji counts as a separate position. `s.len()` returns the byte count.

### List Operations (`<lst>`)
* `lst.len() -> <int>`: Returns element count.
* `lst.append(<multype> val)` / `lst.addval(<multype> val)`: Appends an item to the end of the list.
* `lst.insert(<int> index, <multype> val)`: Inserts an item at the specified position.
* `lst.remove(<multype> val)` / `lst.removeval(<multype> val)`: Removes the first occurrence of `val`.
* `lst.pop(<int> index = -1) -> <multype>`: Removes and returns the item at `index` (defaults to last element).
* `lst.index(<multype> val) -> <int>`: Returns index of first match (-1 if absent).
* `lst.count(<multype> val) -> <int>`: Counts occurrences of `val`.
* `lst.clear()`: Empties the list.

**Element typing and indexed access.** For homogeneous lists, the compiler can infer the element type from the declaration (`<lst> xs = [1, 2]` → `<int>`, `[1.5, 2.5]` → `<dbl>`, `["a"]` → `<str>`). The inferred type also helps the compiler handle indexed access when lists are passed to functions or methods:
```thava
<lst> rates = [1.5, 2.5, 3.5]
<dbl> func rate(<int> i) -> <dbl> {
    return rates[i]   # 2.5 for i = 1
}
```
A `<lst>`/`<tple>` **parameter** has no declared element type, so it takes the element type of the lists the function, method or constructor is called with. That is what makes `param[i]`, comparisons such as `param[i] > param[j]` and stores such as `param[i] = value` behave like they do at the call site:
```thava
func heapify(<lst> arr, <int> n, <int> i) {
    if arr[i] > arr[0] {
        <dbl> swap = arr[i]
        arr[i] = arr[0]
        arr[0] = swap
    }
}

<lst> data = [12.0, -1.5, 9.8]
heapify(data, 3, 2)   # inside heapify, arr[i] is <dbl>
```
Several call sites may pass different lists; the types are merged like list literals merge them — a `<dbl>` list anywhere makes the parameter `<dbl>`, `<str>` wins over `<int>`, otherwise it is `<int>`. A parameter that is never called keeps the old default (`<int>`) so existing programs compile unchanged.
Indexing a bare literal (`[1.5, 2.5][1]`) works too: the element type is taken from the literal itself, so it behaves the same on every backend.

### Dictionary Operations (`<dict>`)
* `d.len() -> <int>`: Returns number of key-value pairs.
* `d.keys() -> <lst>`: Returns a list containing all keys.
* `d.values() -> <lst>`: Returns a list containing all values.
* `d.items() -> <lst>`: Returns a list of key-value tuples.
* `d.get(<str> key, <multype> default_val = none) -> <multype>`: Retrieves value or returns default.
* `d.contains(<str> key) -> <bl>`: Checks if `key` exists in dictionary.
* `d.del(<str> key)`: Deletes key and its associated value.
* `d.clear()`: Empties all entries from the dictionary.

---

## 11. File I/O & Scoped Streams (`file.open`)

Thava handles file input/output through RAII-guarded context blocks (`file.open ... as <handle>`). The stream automatically flushes buffers and closes upon exiting the block, even if an unhandled exception or early `return` occurs inside:

### Supported Open Modes
| Mode | Description |
| :--- | :--- |
| `"r"` | Read text (default). File must exist. |
| `"w"` | Write text. Overwrites existing file or creates new file. |
| `"a"` | Append text. Writes to the end of the file. |
| `"rb"` | Read binary stream. |
| `"wb"` | Write binary stream. |

### Stream Methods
* `f.read() -> <str>`: Reads the entire file content into a string.
* `f.readline() -> <str>` / `f.read_line()` returns a single line with the line ending removed.
* `f.readlines() -> <lst>` / `f.read_lines()`: Reads all lines and returns a list of strings.
* `f.write(<str> text)`: Writes string to the stream.
* `f.writeline(<str> text)` / `f.write_line(<str> text)` writes a string followed by a newline.

```thava
# Writing to a file
file.open("output.txt", "w") as f {
    f.writeline("Thava File I/O Engine")
    f.writeline("Deterministic Scoping Demonstration")
}

# Reading lines from a file
file.open("output.txt", "r") as f {
    for <str> line in f.readlines() {
        cons.out("Read line: " + line.strip())
    }
} # Stream is closed deterministically here
```

---

## 12. Compiler Architecture & Optimization Pipeline

### Compiler Invocation & Flags
```text
Usage: thavac <source.thv> [--target <target>] [--native|--cpp] [-o <output>] [--lib] [-O0|-O1|-O2|-O3|-Os]
       thavac --info <file.thdl|.so>
```

| Flag | Description |
| :--- | :--- |
| `-o <filename>` | Specify output executable or dynamic library name. |
| `--arch x86_64`, `--arch arm64`, `--arch i686` | Select an architecture. Use `--target` to specify both the operating system and architecture. |
| `--native` / `--backend native` | Select direct machine code generation. Without a target, the default is native x86-64 for the compiler host OS. |
| `--target win-x64` / `--target linux-x64` | Target Windows or Linux x86-64. |
| `--target win-arm64` / `--target linux-arm64` | Target Windows or Linux ARM64. |
| `--backend arm64` / `--backend elf-arm64` | Direct Native Linux AArch64 (ARM64) ELF64 code generation. |
| `--backend pe-arm64` | Select the native Windows ARM64 emitter (PE32+). |
| `--target win-i686` / `--target linux-i686` | Target native Windows or Linux i686. Add `--cpp` to use the C++ toolchain. |
| `--backend pe-i686` / `--backend elf-i686` | Select native Windows PE32 or Linux ELF32 directly. |
| `--backend elf` | Direct Native Linux x86-64 ELF64 binary. |
| `--backend pe` | Direct Native Windows x86-64 PE32+ binary. |
| `--cpp` / `--backend cpp` | Transpile to C++17 and build with a C++ toolchain for the target. |
| `--cxx <compiler>` | Select the C++ compiler. `CXX` can also set this value. |
| `--lib` | Build as a Dynamic Library (`.thdl` on Windows, `.so` on Linux). |
| `--secure` | Write library metadata to a separate `.thdmeta` file. |
| `-O0` to `-O3` | AST Optimization levels (Dead Code Elimination, Inlining, Constant Folding). |
| `-Os` | Optimize for smaller machine code. |
| `--info <file>` | Inspect Thava metadata of a Thava Dynamic Library (`.thdl` / `.so`). |

### Optimization Levels (`-O0` to `-O3`)
* **`-O0`** skips AST optimization.
* **`-O1`** folds literal expressions, eliminates branches with constant conditions, and expands eligible `inline func` declarations. Native backends can also apply instruction-level optimizations.
* **`-O2`** adds constant propagation for ordinary `<int>` and `<bl>` locals in straight-line function code. For example, after `<int> base = 40`, it folds `return base + 2` into `return 42`. A call or control-flow boundary ends the region where those values are tracked.
* **`-O3`** also tries to inline eligible leaf functions automatically.
* **`-Os`** uses the `-O2` AST passes without `-O3` leaf inlining. The native emitters use compact instruction encodings where they preserve the same result. When using the C++ backend, Thava requests `-Os` from GCC or Clang and `/O1` from MSVC.

### Embedded Binary Metadata Format
When generating dynamic libraries (`--lib`), `thavac` embeds an internal metadata section bounded by `__THAVA_METADATA_START__` and `__THAVA_METADATA_END__`. `@dlattach` reads export signatures from this section. Native i686 code that shares typed class or struct values also includes their declarations with `@attach`.

Besides one `func:<name>|ret:<type>|params:<...>` line per export, the section carries what the zero-libc loaders need to enter the module:

* `machine:<id>` identifies the target and, where applicable, the module ABI. Examples include `x86-64-elf`, `arm64-elf`, `x86-64-pe`, `arm64-pe`, `i686-pe-v2`, and `i686-elf-v2`. The compiler rejects libraries built for a different target.
* `image:0x...` — the base address the library was linked for (`0x400000`).
* `text:0x...` — image offset of the library's `.text`.
* `data:0x...` — image offset of its data section.
* `init:0x...` — offset of the module initializer (its top-level statements), if the library has any.
* `|off:0x...` on a `func:` line — offset of that export inside `.text`.
* `reloc:0x...,0x...` records relocation offsets for native ELF64 modules. Each entry identifies an 8-byte absolute word the loader must adjust.

---

## 13. Target Platforms & ARM64 Architecture

### Supported Target Platforms

| Native target | Binary format | Library built with `--lib` |
| :--- | :--- | :--- |
| `win-x64` | PE32+ x86-64 | `.thdl` |
| `win-arm64` | PE32+ ARM64 (`0xAA64`) | `.thdl` |
| `win-i686` | PE32 i686 | `.thdl` |
| `linux-x64` | ELF64 x86-64 | `.so` |
| `linux-arm64` | ELF64 AArch64 (`EM_AARCH64`) | `.so` |
| `linux-i686` | ELF32 i686 | `.so` |

CI builds compiler packages for all six targets. It runs native Windows ARM64 fixtures for globals, Unicode input, file I/O, OS and time operations, dynamic libraries, and scalar C interop. The source fixtures are in [`tests/`](../tests/).

On Windows ARM64, native `clib` can load ARM64 DLLs and call scalar C functions with fixed signatures, including mixed integer and floating-point arguments. Use `<int64>` for handles and pointers. Native `cfunc` and `c.` resolve C runtime symbols from `msvcrt.dll` or existing Windows imports. Use the C++ backend for `@cattach`, C global variables, or C++ types.

### 32-bit x86 (i686)

The native backend writes i686 machine code and executable headers directly. Building a native i686 program requires no external C++ compiler, assembler, or linker.

- `thavac program.thv --target win-i686 -o program.exe`: Windows PE32. The executable calls Kernel32 for console output and process exit. `--backend pe-i686` selects the same backend.
- `thavac program.thv --target linux-i686 -o program`: standalone Linux ELF32 using Linux system calls. `--backend elf-i686` selects the same backend.
- `--backend native-i686` selects native i686 for the current OS. Use `--os windows` or `--os linux` to override that OS.

The native backend supports integer widths including `<int64>`, integer `+`, `-`, `*`, `/`, `//` and `%`, comparisons, bitwise operations, booleans, UTF-8 string literals and comparisons, scalar functions and recursion, globals, `if`, `while`, C-style `for` and interpolated `cons.out`. The native backend also supports `<fl>` and `<dbl>` arithmetic (+, -, *, /), comparisons and numeric casts, integer exponentiation, string concatenation and repetition, byte length, UTF-8 indexing and `getsubstring()`, substring search and replacement, `strip()`, Unicode case conversion, and `key.input` for strings, integers, real numbers and booleans. Windows console input uses `ReadConsoleW`; redirected input and Linux input use UTF-8 bytes. Native i686 supports lists, tuples, and dictionaries with mixed, nested, object and function values, negative collection indexes, compound indexed assignment, collection returns, list mutation and parameter rebinding, dictionary lookup/mutation and projections, `split()`/`join()`, `foreach` and numeric `range` loops. Scoped `file.open` supports read/write/append, line reads and writes, and `read_lines()`. The scope closes its file on normal exit, `return`, `break` or `continue`. Random operations include `rand()`, `randint()` and `randres()` with optional numeric weights. OS operations cover process information, filesystem paths and directory listings, environment variables, `os.system()` and `os.sleep()`. `os.showmessagebox()` displays a dialog on Windows and prompts for a button choice in the terminal on Linux and iSH. The time module includes Unix timestamps, millisecond sleep, calendar fields and formatted date/time strings. Calendar values use local time on Windows and UTC on standalone Linux. Native i686 supports typed `try`/`except`, `throw`, runtime `raise_error` and integer division-by-zero errors. Deferred actions run last-in, first-out when the function or program exits, including when unwound by an exception. A defer inside `file.open` runs before that file closes. Reaching the same defer site again before its scope exits leaves a single pending action. Native i686 supports class instances with scalar, collection and object fields, field defaults, typed constructor overloads, single inheritance, virtual method dispatch and explicit parent access via `parvar`. Class values may be passed to and returned from functions, and a member access through `none` raises `RuntimeError`. Native structs support positional and default field initialization, member reads and writes, and passing or returning struct references. Fields can hold scalars, collections, classes and nested struct references. Named enum members can be used as integer constants. A `<func>` variable can hold a Thava function, be reassigned, returned, or passed as a callback. Use `--lib` with a native i686 target to build a module and `@dlattach` to load one built for the same platform. Windows modules use PE32 DLLs. Linux modules use position-independent ELF32 images loaded by Thava. Native module exports support scalars, collections, function values, class instances and struct references. Include the same class and struct declarations with `@attach` in the library and its callers when sharing typed objects. The compiler checks the object layout when an imported signature is used. Rebuild attached modules with this compiler to propagate typed exceptions and deferred cleanup across module boundaries. Existing scalar and collection modules remain loadable. C interop still uses the C++ path. Unsupported native constructs report a compilation error.

ELF32 programs detect iSH using its Linux release string. On iSH, they use `gettimeofday`, `nanosleep` and `stat64` for time, sleep and file metadata. On the iSH App Store kernel, time values follow its 32-bit clock ABI. Use `--target linux-i686` when building a program for iSH.

The Linux i686 release includes `build-ish.sh`. Keep the script beside `thavac-linux-i686`. The script selects the native i686 target and disables glibc rseq for the compiler process.

```sh
sh ./build-ish.sh --i686_ish.thv -o test-ish
./test-ish
```

Both i686 targets and `--arch i686` select native code generation by default. Choose `--cpp` or `--backend cpp-i686` to use C++. A source using `@cattach` selects C++ automatically. Combine it with `--native` to have the compiler reject header-based C interop. Windows builds use `i686-w64-mingw32-g++` or an x86 MSVC developer environment. Linux builds use `i686-linux-gnu-g++` or GCC with 32-bit C++ libraries (`g++-multilib` on Ubuntu).

For Windows ARM64 code that uses C/C++ headers, use `--cpp --target win-arm64` with the ARM64 MSVC developer environment or an ARM64 MinGW-w64 toolchain. The transpiler verifies the C++ compiler's target architecture and OS before linking.

### AArch64 / ARM64 Backend Architecture
The ARM64 backend operates completely without external toolchains:

```mermaid
flowchart TD
    AST[Thava AST] --> Opt[AST Optimizer -O0..-O3]
    Opt --> BackendDispatcher{Target Architecture}
    BackendDispatcher -->|x86_64 Windows| PE[x86-64 PE Emitter]
    BackendDispatcher -->|x86_64 Linux| ELF[x86-64 ELF Emitter]
    BackendDispatcher -->|Linux ARM64| ARM_LINUX[arm64_codegen: Linux ARM64]
    BackendDispatcher -->|Windows ARM64| ARM_WIN[arm64_codegen: Windows ARM64]
    ARM_LINUX --> A64Enc[arm64_encoder.hpp - A64 Encoder]
    ARM_LINUX --> A64Rt[arm64_runtime.hpp - Linux Syscalls]
    ARM_LINUX --> AArchELF[elf_arm64_emitter.hpp - 64KB ELF64]
    ARM_WIN --> A64Enc
    ARM_WIN --> A64WinRt[arm64_win_runtime.hpp - Windows IAT]
    ARM_WIN --> AArchPE[pe_emitter.hpp - PE32+ 0xAA64]
    AArchELF --> OutELF[Standalone Linux ARM64 Binary]
    AArchPE --> OutPE[Standalone Windows ARM64 .exe]
```

#### Key Architectural Implementations for ARM64:
1. **Instruction Encoding (`arm64_encoder.hpp`):**
   - Full 32-bit fixed-width A64 instruction encoder.
   - Arithmetic & Logic: `ADD`, `SUB`, `MUL`, `SDIV`, `UDIV`, `AND`, `ORR`, `EOR`, `MOVZ`, `MOVK`, `MOVN`, `CMP`, `CSET`.
   - Memory Access: Unscaled signed 9-bit load/store (`LDUR`, `STUR`), unsigned scaled 12-bit load/store (`LDR`, `STR`), load/store pair (`LDP`, `STP`), byte access (`LDRB`, `STRB`).
   - Branching & Control: Unconditional branch (`B`), branch with link (`BL`), conditional branch (`B.cond`), compare and branch on zero / non-zero (`CBZ`, `CBNZ`), register indirect branch / call (`BR`, `BLR`), function return (`RET`), supervisor call (`SVC #0`).
   - Relative Addressing: `ADR` with forward/backward label fixup resolution.
2. **AAPCS64 Calling Convention & Stack Discipline:**
   - Parameter passing: registers `X0` through `X7` for integer/pointer parameters and return values.
   - The prologue saves the frame pointer and link register before reserving space for locals. Frame size depends on the generated code and is rounded to a 16-byte boundary.
   - Calls place arguments beyond register capacity on the stack. The epilogue restores the stack pointer, frame pointer, and link register.
3. **Direct Linux Syscall Runtime (`arm64_runtime.hpp`):**
   - Pure, zero-libc runtime using direct kernel syscalls (`SVC #0`):
     - `sys_write` (syscall 64) for stdout console output.
     - `sys_exit` (syscall 93) for clean process termination.
   - Built-in formatting routines: `strlen`, `print_str`, `print_int` (handles arbitrary 64-bit signed integers and negative values), `print_bool`, `print_nl`.
4. **Testing ARM64 on x86-64 without Physical ARM Hardware:**
   - Developers can build on Windows or Linux x86-64 and execute bit-accurately via `qemu-aarch64`:
     ```powershell
     # Compile directly on Windows
     .\thavac.exe my_program.thv --target linux-arm64 -o my_program
     # Execute inside WSL via user-space emulation
     wsl qemu-aarch64 ./my_program
     ```
