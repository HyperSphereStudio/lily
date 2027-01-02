# The compiler

Everything that makes a Lily program run. Every file is meant to be read, and this page says where to start. For the reasons behind it, see [the design](../docs/design.md).

Written in C11 for any compiler in the style of GCC or Clang, and in Lily. It needs nothing beyond the C standard library and what Windows or POSIX offer.

    make                                 # ./lily
    ./lily run ../examples/slopes.lil
    ./lily core ../examples/slopes.lil   # Core, the language inside the compiler
    make test                            # the quick tests; for the others see CONTRIBUTING.md

## How it fits together

```
your text  -->  syntax tree  -->  Core  -->  checked Core  -->  a module
           lex, parse       lower      check
```

Five folders, each with one job. `core` knows nothing of the modules or the command, and works without them.

| Folder | Job |
|---|---|
| `core/` | from source to checked Core |
| `modules/` | what is done with Core. Each folder is a module, and you choose which ones go in: see `modules/README.md` |
| `command/` | the command `lily`. Everything it says and decides is in `main.lil` and `repl.lil` |
| `library/` | the standard library, in Lily |
| `contexts/` | the places a program can run in, such as `gpu.lil`. Each is a block, `context gpu on chip:`, that fills in what `interface.lil` asks for |

**In `core/`, begin with the headers.** Each is short, and says what its part is for:

| Header | What it describes | Made by |
|---|---|---|
| `ir.h` | **Core, the IR**: types, values, operations, instructions, functions | `ir.c` prints it, `check.c` checks it |
| `compile.h` | a whole program as Core, and the plug for whatever runs it | `program.c`; `lower.c` with the parts in `lower/` |
| `syntax.h` | tokens and the syntax tree. The rules are in [`Lily.g4`](../grammar/Lily.g4) | `lex.c`, `parse.c`, `tree.c`; `spell.c` writes [the short form](../docs/short-form.md) and back |
| `packages.h` | files, the library, and approving packages | `packages.c` |
| `system.h` | Windows, the others, and a bare chip | `system.c` |
| `target.h` | a context: the place a program is compiled for, which may be another machine | `target.c` reads the blocks in `contexts/` |
| `base.h` | memory, text and messages | `base.c` |
| `module.h` | how a module joins the command | |

To see Core for yourself: `lily core FILE`. It is valid Lily, so it can be read, saved, edited and compiled again. Only if a program goes to other contexts, what it does there is shown below it as comments, because each context has types and functions of its own.

## No objects

Types hold data and nothing else. Functions stand on their own, and all of the arguments decide which definition is used. A dot reaches into data or a package; it never calls a function on a value. To read left to right, write `x |> f(y)`, which means `f(x, y)`.

## Which definition runs

Functions are chosen by the types of **all** values, while compiling, and each combination of types gets its own copy (`core/lower/functions.c`). What such a copy gives back is worked out from its body, also if it calls itself (`core/lower/recursion.c`). The rule, in `core/lower/choosing.c`:

1. A definition in your own file that fits comes first.
2. Otherwise all definitions that can be seen are compared, in the files you use and in the library. The one whose types say most wins.
3. If two say equally much, Lily asks, and shows how to write the one you mean. A package cannot take over a name for types that are not its own.

Where a value can be one of several things, as in `Array[Shape]`, which one it is gets read while running: one small function per name, with one jump for each such value (`core/lower/interfaces.c`). Names are compared by address, not letter by letter: `core/symbols.c` keeps each one once.

## Contexts

`Source` in `compile.h` is what was read: syntax trees and names, which never change and say nothing about a machine. `Program` is one compiler at work: a source, a context, its own types and its own table of definitions (`G` in `core/lower/shared.h`). Any number of them can share a source. The library is read once for all.

- `core/program.c`, `gather`, puts together which files one of them sees: the program's, the library's, and those of the contexts it stands on.
- `core/lower/machine.c` answers what only the context knows, such as `context.system == "bare"`, so that the other branch and the other definitions are never compiled.
- `core/lower/parallel.c` turns each pass of `parallel for` into a function, and refuses what a pass may not do. `modules/interpreter/parallel.c` runs them. `core/lower/room.c` adds up what fits into the memory of a context.
- `core/lower/elsewhere.c` turns `in context gpu:` into a function in the other compiler and a call from this one. `modules/interpreter/elsewhere.c` copies the values.
- `core/contexts.c` keeps the ones that a program opens itself with `library/contexts.lil`.
- `core/mirror.c` gives programs the structs in `syntax.h` and `ir.h`, for `library/compiler.lil`. A new field there goes into its tables, or `tests/compiler.py` says so.

See [contexts](../docs/contexts.md) for what they can say, and `tests/contexts.py` for what must hold.

## Calling C

`library m:` and its list become a place with functions in it (`core/lower/outside.c`). In Core each is one line, `cos(x: f64) -> f64 = foreign("m", "cos")`, and nothing later knows another form. [Calling C](../docs/calling-c.md) has the whole story.

`public library m:` offers the list to every file that uses this one. The definitions of the operating systems, `library/posix.lil` and its siblings, are made of such lists: see [the operating system](../docs/os.md).

## Failing

`-> Int or NotFound` says what can go wrong: the result first, then every way to fail. A failure is an ordinary value, given back with `return`. `if try f(x, var y)` asks whether there is a result, `try` passes a failure on, `catch` deals with it, and `finally` always runs last. Stating failures is optional in ordinary code, where the compiler works them out. `proven` functions must state their result in full. For `public` functions it is good practice, and `lily check` advises it without refusing anything. Nothing is unwound or allocated: a failure is a number and a branch. Mistakes such as a bad index stop the program; `catch` and `finally` do not see them. See `examples/errors.lil` and `examples/asking.lil`.

`tests/failures.py` writes random programs and compares them with the same programs written with Python exceptions.

## Lists

A list, and a value of a `mutable type`, is a *thing*: a pointer to its memory with a small head in front, which says how many vars and other things have it. `modules/interpreter/things.c` is all of it. Names that are no var are not counted. What a function has loaded or made is noted in a *pool* instead, and let go when the function, or that pass of a loop, ends. Where only the next instruction looks at it, not even that. Types that can lead back to themselves are looked through for circles now and then.

The passes of a parallel loop have things of their own and never count or change those of others. `tests/mutable.py` has the rules one by one. `tests/lists.py` and `tests/nested.py` write random programs that make, grow, change, share and drop lists of lists and trees, and compare them with Python, where lists are shared in the same way. They run in `lily-checked`, a build that stops at the first wrong step in memory.

## Text

A `Text` is a row of bytes that nobody can change, in UTF-8. On its way it lies on a stack of its own; in a var or a thing it has memory of its own. `"{a} and {b}"` becomes `gather()`, a write for each part, and `Text.written()`.

## The conversation

Typing `lily` runs `command/repl.lil`. Each thing you type becomes a small program: your definitions, your names with their values, and the new piece. Afterwards the values are kept as source, so nothing slow is worked out twice. Lily asks C for one thing, `host(0, ...)`, to try a program; the few things that can be asked are listed in `compile.h`. Keys, colours and the window are `library/terminal.lil`, which speaks to each system directly. Lily's own parts are only ever taken from inside the program, never from files that lie around.

## While compiling

The `value` of a `Runner` runs a finished function and gives its result as `Data`, which `ir.c` writes as `@...`. One budget covers the whole compilation. `quote` is turned into the calls that build a `Code`, and `@` turns a `Code` back into source, which is then checked like everything else.

## The base library

`library/base.lil` is ordinary Lily, built into the compiler as text. The compiler relies on a few of its names: `Grid`, `catall`, `part` and others for `[1 2; 3 4]` and `g[0, ..]` (see `core/lower/grids.c`), `show` for printing, `Pair` and `Triple` for `(a, b)`, the questions `same`, `before`, `hash`, `items`, `contains` and `example`, and the open versions of built-in functions such as `sqrt`. `at` and `put` make `x[i]` and `x[i] = v` work for any type ([interfaces](../docs/interfaces.md)). `place` is a quicker way for a type that keeps its values in a list called `data`: it says where in that list to look. `Dict` and `Set` are ordinary types built from these; nothing in C knows them. Names in your own file come first, so adding to it never changes what your own functions do.

## Packages and laws

`run`, `check` and the conversation try the laws of every claim after compiling, in the interpreter, for at most 20 million steps. Code there can only compute, and what it prints is thrown away. A counterexample refuses the program. Packages reach this point only after their hash is approved.

`tests/packages.py` and `tests/security.py` hold the attacks tried so far; [SECURITY.md](../SECURITY.md) has the rules behind them. A function with concept conditions is compiled once with a made-up type of which only the conditions are known; nothing of that pass is kept.

## Not supported yet

The parser reads the whole language. The compiler covers part of it, and says so with a line number when it meets something it cannot do:

- units, and sizes as part of types
- fetching packages, version rules, a public log of hashes, and reviews
- failures in proven functions
- settings for a block (`with`), so no collected memory yet
- contexts with machine code of their own: `in context gpu:` is run by the interpreter
- quoting several lines, and showing the code when an error is inside code that `@` put in

`proven` functions compile here, but this compiler does not prove them. [The prover](../prover/README.md) does that with the output of `lily core`.
