# Calling C, from top to bottom

This page follows one call all the way: what you write, what happens, and where each step is in the code. You do not need it to use a C library; the guide is enough for that. It is for when you want to know, or when something is strange.

## One call

```
library m:
    cos(x: Real) -> Real
print(m.cos(0))
```

`library m:` lists the functions you need, each written as the documentation of the library has it. You need not list them all, and you can go on with `library m:` further down in the file. A function has one signature: the same line twice does no harm, and two different ones are refused.

| You write | It means |
|---|---|
| `library z("libz.so.1, z, zlib1"):` | the file of the library has other names, for example one for each system. The first that is there counts |
| `library blas(findblas()):` | a function of yours says where it is. More below |
| `public library m:` | every file that uses this one may call these functions too |
| `free(a: Address)` | without `->`, it gives nothing back |
| `power: var i32` | C gets the place of it, and may change it |
| `printf(format: Text, ...) -> i32` | after the `...`, the caller hands over as many values as the format needs |
| `open(name: Text, flags: i32, ..., mode: i32) -> i32` | what C has as `...`, but here always the same |
| `library cout("c"):` | a second view of the same library, for a function that is used with other types as well, such as `memcpy` |

Values are converted to what the signature says. `0` becomes `0.0`, and an `Int` becomes an `i32` if it fits; otherwise the program stops. A `Real` is never cut to a whole number silently. A type of yours can take part with `extend convert(as: Type[i32], x: Mine) = ...`.

### Where a library is

The name in your program and the file on the disk are two things. In the brackets stands any expression that gives a `Text`, so your program can decide, as with a resolver in C#:

```
use os
findz() -> Text:
    print("looking for it")
    if iswindows(): return "zlib1"
    setting("MY_ZLIB") catch "libz.so.1, z"            # a setting of the system, if there is one

library z(findz()):
    crc32(start: u64, data: Array[u8], n: u32) -> u64

print("start")
print(z.crc32(0, bytes("hello"), 5))
print(z.crc32(0, bytes("world"), 5))
```

It shows:

``` text
start
looking for it
907060870
980881731
```

Lily asks once, when the library is first needed. If no function of it is called, nobody looks for it, so a program can name a library that only some computers have. Each `library` has its own answer, and no file or package can change where another one's library comes from.

If the text has no folder in it, Lily tries the usual names: `z` finds `libz.so`, `z.dll` or `libz.dylib`, whichever this system has. It looks only where the system keeps libraries, never in the folder you happen to be in. To load one of those, say so: `./libmine.so`. When `lily export` has written the C for your program, the C compiler puts the library in, and nobody is asked.

| Step | What happens | Where |
|---|---|---|
| 1. Check | While compiling, Lily converts each value to the type in the signature, and makes sure that it is something C can take | `compiler/core/lower/outside.c`, and `elsewhere` in `functions.c` |
| 2. Find | On the first call, Lily looks for `cos`, and remembers where it is | `c_libraries.c` |
| 3. Pack | Every value is copied into the form C has for it. C never gets to see Lily's own memory | `c_memory.c` |
| 4. Call | The values go into the registers and onto the stack, where this machine wants them | `c_calls.c` |
| 5. Bring back | The result, and everything marked `var`, is copied back | `to_c.c` |

The files without a folder are in `compiler/modules/interpreter`. `to_c.c` is the one that calls the others, so start reading there.

## Two ways to find a function

| | Direct | Bridge |
|---|---|---|
| Where | 64-bit Intel, AMD, ARM and RISC-V | everything that has a C compiler, from 8 bits up |
| How | Lily loads the library while your program runs | `lily export` writes a small C function for each one you use, and your C compiler builds it |
| Who knows the machine's rules | `c_calls.c` | the C compiler |

Your program is the same in both.

## Registers and the stack

The first values of a call travel in registers. Those that are left over go onto the stack, a row of places with 8 bytes each. Lily fills 0, 4, 12 or 32 places, the first of these that is enough. Most calls need none. More than 256 bytes of values is refused; hand over an address instead.

Each machine has its own rule for which value goes where. They are written as a table at the top of `c_calls.c`, and each machine has its own short part below it.

## Structs

A type made of numbers is a struct in C. Without another word, its fields are where the C compiler for this machine would put them.

```
use foreign
type Header where packed:               # no gaps between the fields
    kind: u8
    length: u32 where bigendian        # the high byte first, as in network messages
    crc: u32 where at(8)                # exactly 8 bytes from the start
    name: NTuple[u8, 4]                 # char name[4]
print(layout(Header))
```

``` text
Header: 16 bytes, at multiples of 1
     0     1  kind: u8
     1     4  length: u32, bigendian
     5     3  (nothing)
     8     4  crc: u32
    12     4  name: NTuple[u8, 4]
```

The first number is where the field begins, the second how many bytes it takes. When something does not fit together, print this first and compare it with the documentation of the library.

| Word | On | In C |
|---|---|---|
| nothing | | an ordinary struct |
| `packed`, `packed(2)` | the type | `#pragma pack(1)`, `#pragma pack(2)` |
| `at(8)` | a field | `offsetof` is 8; gaps are made where needed |
| `bytes(64)` | the type | `sizeof` is 64, with room left at the end |
| `aligned(16)` | the type | `__attribute__((aligned(16)))` |
| `bigendian`, `littleendian` | both | the order of the bytes, the same on every machine |
| `NTuple[u8, 16]` | a field | `uint8_t x[16]`. `withzero(NTuple[u8, 16], "zoe")` makes one from a text, and `untilzero(p.name)` reads it |
| `Address`, `Clong`, `Csize` | a field or a value | `void *`, `long`, `size_t`, as wide as this machine has them |

These are ordinary `where` conditions: each says what must hold. One that cannot hold, such as a field at 4 when the one before it ends at 5, is refused when the program is read.

To ask: `sizeof(Header)`, `alignof(Header)`, `offsetof(Header.crc)`. To look at the bytes: `bytes(h)`, and back with `read(Header, raw)`, which gives `BadBytes` if they are too few or break a condition of the type. `read(Header, File("image.bin"))` does the same for a file. None of that needs any C.

How a struct goes over:

| You write | C gets |
|---|---|
| `f(p: Point)` | `struct Point p`, a copy |
| `f(p: var Point)` | `struct Point *p`, and what C changes comes back |
| `f(ps: Array[Point], n: i32)` | `const struct Point *ps, int32_t n` |
| `f() -> Point` | `struct Point f(void)` |
| `f() -> Address`, then `p = try read(Point, a)` | `struct Point *f(void)` |

**A union** in C is the same bytes read in several ways. Write it as bytes, `data: NTuple[u8, 24]`, and read the one you want: `key = try read(KeyEvent, items(e.data)[0..<sizeof(KeyEvent)])`.

## What is not there yet

- Handing a Lily function to C, as a callback.
- Bit fields: `unsigned ready : 1`. Take the whole number, and use `u32.bitand` and `u32.shiftright`.
- Direct calls that hand over a struct with `aligned(16)` or more as a whole. Its address works, and so does a bridge.
- Structs with `long double` or vectors in them.

## What Lily cannot protect you from

C does as it likes. If you write the wrong type, or the wrong number of values, or C writes past the end of what it was given, memory can be damaged and nobody can say what happens next. So:

- Copy the types exactly from the documentation of the library, and compare `layout` with it.
- Wrap each foreign function in one of your own that checks what it is given, and keep the foreign one private.
- A package can call C only if whoever uses it approved that: `--allow=foreign`.

## How we know that it works

`tests/ffi.py` is the testbed: `make ffi`. It trusts no table of ours and asks real C compilers instead. Thousands of random functions with up to 32 numbers and structs are called on every target. Then one Lily program with random struct layouts runs against a C library that checks every byte it gets.

| Target | Direct | Bridges | How it is tried |
|---|---|---|---|
| Linux on Intel/AMD | yes | yes | here |
| Linux on ARM 64, RISC-V 64 | yes | yes | emulator |
| Windows on Intel/AMD, 64 bits | yes | yes | Wine |
| Windows, 32 bits | | yes | Wine |
| Mac on ARM and on Intel; Windows on ARM | the rules only | | clang writes the C side by the rules of that system, and it runs in an emulator |
| Linux on 32-bit Intel and ARM, 64-bit PowerPC | | yes | emulator |
| PowerPC 32, MIPS 32 and IBM Z, which keep the high byte first | | yes | emulator |
| ARM Cortex-M7 without an operating system | | yes | emulator |
| AVR, MSP430, RISC-V 32 | | they compile, and were not run | |

Not tried: a real Mac, a real Windows computer and a physical chip. On any of them, `python3 tests/ffi.py` checks that machine; it needs a C compiler, and says what it had to leave out.
