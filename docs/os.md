# The operating system

`use os` gives your program the computer around it: time, other programs, settings and folders. It is the same on Linux, macOS and Windows.

```
use os
print(iswindows() or isposix(), processors() > 0, memorysize() > 0)

start = ticks()
sleep(0.1)
print(ticks() - start >= 0.1)

set("GREETING", "hello")
print(setting("GREETING"), setting("NOT_THERE"))

match run(["no_such_program", "--help"]):
    Finished(code, output): print(output)
    NoProgram(name, _): print("there is no {name} here")
```

It shows:

``` text
true true true
true
hello none
there is no no_such_program here
```

| You want | Write |
|---|---|
| to know the system | `here()`, which is `Linux`, `MacOS` or `Windows`; `iswindows()`, `ismacos()`, `islinux()`, `isposix()` |
| the time | `now()`, in seconds since 1970; `ticks()` for measuring; `sleep(seconds)` |
| to know the computer | `processors()`, `memorysize()`, `pagesize()`, `hostname()` |
| what was typed after the file | `arguments()`: for `lily run FILE a b` it is `["a", "b"]` |
| to start a program | `run(["git", "status"])` gives `Finished(code, output)` or `NoProgram(name, why)` |
| a variable of the environment | `setting("PATH")`, `set("NAME", "value")` |
| folders | `home()`, `temporary()`, `workingfolder()`, `enter("folder")` |
| to stop | `exit(1)`, `processid()` |

Reading and writing files is in `files`, and the screen and the keyboard are in `terminal`. Both are built on the same definitions.

**`run` uses no shell.** Each text arrives as exactly one value, whatever is in it. So a name such as `a; rm -rf *` is an odd name and nothing else. On Windows, `.bat` and `.cmd` files are refused, because they always go through a shell.

A package may use `os` only with `--allow=foreign`: who can start programs can do anything.

## Three layers

``` text
your program      files      terminal
        \          |          /
   os.lil     the contract, and how each system fulfils it
        \          |          /
   libc.lil   posix.lil   linux.lil   macos.lil   windows.lil      what is there
```

**1. The definitions** say what a system offers: numbers, structs and functions, in the words of its makers. They hold no logic at all. `posix.lil` has what Linux and macOS share, and the other two only what differs.

**2. The contract** is the concept `System` in `os.lil`. It lists what every computer with an operating system can do.

**3. The systems** fulfil the contract, each in terms of its definitions. The types choose: `sleep(on: Windows, seconds)` stands beside `sleep(on: Posix, seconds)`.

### Adding a system

1. Write its definitions, say `freebsd.lil`, with what differs from `posix.lil`, and load it in `compiler/contexts/system.lil`.
2. In `os.lil`, add `public type FreeBSD`, put it into `Posix` and `Known`, and write `claim System[FreeBSD]`.
3. Compile. Lily names every function that is still missing.
4. Add `compiler/contexts/freebsd.lil` with `context freebsd on system:` and `system = "freebsd"` under it, and let `here()` return your type for it. Only the branch for the system at hand is compiled. What a running Lily finds comes from `sys_name` in `compiler/core/system.c`.

### The larger picture

An operating system is one kind of surrounding that a program can have. A microchip has none, and a GPU has another. Each is a [context](contexts.md), and they get contracts of their own beside `System`, built in the same three layers. `system` is the context that loads `files` and the others, so `use files` on a chip is refused with the reason. Code that only computes needs none of them and runs in every one.

## Taking the definitions to other languages

Because the definitions are only facts, Lily can write them down for others:

    make bindings

That puts `posix.py`, `windows.rs`, `linux.jl` and so on into `compiler/build/bindings`, for **C, Python, Julia, C# and Rust**. The module `bindings` does the work, also for definitions of your own:

```
use bindings
source = "public LIMIT = 8\npublic type Point:\n    x: f64\n    y: f64\npublic library shapes:\n    length(p: var Point) -> f64\n"
d = try definitions("shapes", source)
print(translate(d, Python))
```

It shows:

``` text
# shapes: made by Lily from shapes.lil. Change that file, and not this one.
import ctypes
from ctypes import *

shapes = CDLL("shapes", use_last_error=True)

LIMIT = 8

class Point(Structure):
    _fields_ = [("x", c_double), ("y", c_double)]

length = shapes["length"]
length.argtypes = [POINTER(Point)]
length.restype = c_double


```

To keep it that simple, a definition file may hold only three things:

| | |
|---|---|
| a number | `public POLLIN = 1` |
| a plain struct | `public type PollFile:` and below it its fields |
| a list of functions | `public library c:` and below it one signature per line |

One more language is one more type with an answer to each question of the concept `Language`, in a file of yours or in `bindings.lil`.

## How far this was tested

- The numbers and the sizes of the structs in `posix.lil`, `linux.lil` and `windows.lil` are compared with the real C headers by `tests/definitions.py`, for Linux on Intel and ARM and for Windows. Those of `macos.lil` are **not**: that needs a Mac.
- The translations to C, Rust and C# compile, and the one to Python is used in a test. The one to Julia has never been run.
- `os` runs in the tests on Linux, and was tried on Windows under Wine.
