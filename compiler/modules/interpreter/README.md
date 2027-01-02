# The interpreter

It goes through Core one instruction at a time. What it does is, by definition, what Core means.

| File | What is in it |
|---|---|
| `interpreter.h` | what others use: `interpreter`, a `Runner` |
| `lily.h`, `embed.c` | running Lily from a program in C |
| `inside.h` | what the files below share: cells, frames, and a running program |
| `frames.c` | where each value of a function lives |
| `lists.c` | the list stack, where texts lie on their way |
| `things.c` | what is shared: lists, and values of a `mutable type`. Who counts, when one goes, copies, and circles |
| `elements.c` | how one thing lies in a list: numbers have their true size there |
| `values.c` | reading a value, or a place in a var |
| `operations.c` | one case for each operation |
| `maths.h`, `maths.c`, `maths.inc` | `sin`, `exp` and the others, with the same digits on every machine; `tools/maths.py` makes their tables |
| `run.c` | one case for each instruction; calls; starting and stopping |
| `elsewhere.c` | `in context gpu:`, where values go to another context and back |
| `parallel.c` | `parallel for`, on several threads |
| `output.c`, `digits.inc` | printing, and writing numbers |
| `to_c.c` | **Lily calls C**, step by step. Start here |
| `c_memory.c` | how a value looks in C's memory |
| `c_libraries.c` | where a function is found |
| `c_calls.c` | how each machine wants its values: registers and the stack |
| `from_c.c` | **C calls Lily** |
| `module.c` | tells the command `lily` that this module exists |

Start with `run.c`. For calling C, read [Calling C](../../../docs/calling-c.md) first: it has the whole path on one page.

| Build with | For |
|---|---|
| nothing | a computer: libraries are found and called while a program runs |
| `-DLILY_BRIDGES_ONLY` | a place where nothing can be loaded: only bridges that the module `export-c` wrote |
| `-DLILY_BARE` | a chip without an operating system; `-DLILY_LISTS=65536` sets the bytes for lists |

For a program in C, `make liblily.a` (or `liblily.so`) gives core and interpreter together, and `lily.h` is all you need to see of them. `lily_open_in("gpu", ...)` opens a program in another context, and several can be open at once.

With everything in it, Lily takes about 475 KB of code and 1.4 MB of memory on a 32-bit ARM Cortex-M7 without an operating system, because it reads and checks the program on the chip itself. Smaller chips have to wait for the module that makes programs beforehand.
