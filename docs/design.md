# The design of Lily, and the reasons

This page explains how Lily thinks. Read it if you want to change something, or if you wonder why it is not like the language you know. Each section says what was decided, why, and what it costs.

## What it is for

One language for people who usually need several: the beginner, the scientist, the mathematician, the person who trusts no stranger's code, and the person who writes for a chip. Languages that try this tend to grow until nobody knows all of them. So three questions decide every change:

1. **Can a stranger read it?** A program is read far more often than written. Plain words win over symbols, except in mathematics, where the symbols are the plain words.
2. **Is it one rule fewer, or one more?** A feature should replace something. Exceptions to rules are the most expensive thing a language can have.
3. **Is anything hidden?** Costs, failures, changes and powers are visible where they happen.

## Types hold data, functions do the work

**Decided:** there are no objects. `area(c: Circle)` stands beside `area(b: Box)`, and the types of all values together choose the definition. This is called multiple dispatch, and Julia showed how far it carries.

**Why:** in `a * b`, neither side owns the multiplication. With objects, one of them must, and adding a new type on the other side means changing code you do not own. With functions, anybody can add a case from outside.

**One idea has one name.** `read(Int, text)`, `read(Header, bytes)` and `read(Text, File("a.txt"))` are one function. No name contains the name of a type, as in `read_int_from_text`, because then general code could not call it.

**When two definitions fit,** your own file comes first, and then the one whose types say most. If two say equally much, Lily asks. It never picks by the order of files.

**Cost:** you have to know which functions a type has, as there is no dot to list them.

## Names

**Decided:** one whole word where the types can say the rest, and otherwise two short ones written together: `iswindows`, `startswith`. No underscores, no abbreviations.

**Why:** in a language that chooses by types, most second words are types, and do not belong in the name. What is left reads calmly. [Names](naming.md) has the rules, the reasons, and what speaks against it.

## Interfaces are concepts

**Decided:** `concept Shape` lists what a type must be able to do, may bring functions along, and may state laws. Its name then works as a type: `f(s: Shape)`, `Array[Shape]`.

**Why:** one feature covers what others split into interfaces, traits, abstract classes and type classes. A type joins with one line, `claim Shape[Circle]`, from anywhere.

**How it runs:** for each set of types, a function gets its own copy, so nothing is looked up. Only where a list really holds different things does each value carry a number that says which type it is, with one jump at the call.

## A claim must hold

**Decided:** laws are checked against made-up values before the program runs. Types with few values are checked completely. A counterexample stops the program and is shown.

**Why:** general algorithms are only right if the laws are. A "ring" that is none gives wrong results, not errors.

**What it is not:** a proof. Lily says "seems" when it tried samples and "always" only when it tried everything. For functions marked `proven`, [a separate prover](../prover/README.md) checks the compiler's output. It covers whole numbers, yes-or-no values and lists; real numbers count as exact there, and only if the function says so.

## A failure is an ordinary value

**Decided:** `-> Int or NotFound`. A function gives back its result or a failure, and the caller cannot use one for the other by accident.

| To | Write |
|---|---|
| ask whether it worked | `if try find(xs, 3, var at): ...` |
| use something else instead | `find(xs, 3) catch 0` |
| give up here | `find(xs, 3) catch return ...` |
| let the caller decide | `try find(xs, 3)` |

**Why no exceptions:** they need tables and a runtime to unwind the stack, which a small chip or a GPU does not have. And the code does not show what may jump where. In Lily a failure becomes a number and a branch, with no memory taken and nothing unwound.

**Why `if try` and not a second function:** C# has the same comfort with `int.TryParse(text, out var n)`, but somebody has to write `TryParse` beside every `Parse`. In Lily it is a way to *call*. Whoever writes a function writes it once, and everybody can ask.

**Mistakes are different.** Overflow or an index outside a list is an error in the program. It stops, with the line. No `catch` sees it, so nobody can sweep it under the rug.

## Memory without a collector and without bookkeeping

**Decided:** numbers and structs live in the frame of their function. Lists lie on a second stack and are gone when the function, or that pass of a loop, ends. A list in a `var` can grow, has memory of its own, and has exactly one owner.

**Why:** a garbage collector stops the program at moments nobody chose and does not fit on a small chip. Freeing by hand is the largest source of security holes there is. Rust solves it with lifetimes, which are exact and hard to learn. Lily takes a simpler rule and copies a little more.

**Changes are visible twice:** `bump(c: var Int)` in the definition and `bump(var n)` at the call.

**Cost:** some copies that a cleverer system would avoid. Data that many parts share and change, such as a graph, is written as a list and positions in it.

## Counting from zero, and indentation

Positions start at 0, and `0..<n` leaves out the end, so lengths and offsets need no `+ 1`. Where you do not need positions, you do not see them: `for x in xs`, `xs[last]`, `sum(xs)`. Blocks are indented, because people read the indentation anyway. Braces are allowed for one-liners.

## Arithmetic tells the truth

Whole numbers stop the program when they overflow. Wrapping around is there by name: `wrapadd`. A whole number becomes a real one where a real one is needed, but never the other way without a word. `/` between whole numbers always rounds down. Two sizes, such as `i32` and `i64`, are not mixed silently.

**Real numbers come out the same everywhere,** to the last digit. The mathematics library of each system rounds in its own way, so Lily brings its own `sin`, `exp` and the others, made only of the steps that the standard for real numbers fixes exactly. There are three kinds: for `Real`; for `f32`, which never uses a longer number on the way; and `Fixed`, with its small relatives `Fixed8`, `Fixed4` and `Fixed2`, for chips without real numbers.

**Cost:** such a function takes about a tenth of a microsecond longer than that of the system.

## A program can be made for another machine

**Decided:** everything that differs between machines, such as the size of `Int` or of an address, is in one small description, and the whole compiler asks it. `lily run FILE --for=gpu` acts as if it were there, and `lily check FILE --for=gpu,msp430,windows-x64` tries several. On computers `Int` and `Real` always have 64 bits. On a GPU and on small chips they have 32. Who needs a size everywhere writes it: `i64`, `f32`.

**Why:** a number that does not fit on the chip should be found at the desk. And a program that is worked out partly while compiling has to be worked out with the numbers of the machine it is for.

**Memory:** a program is read once. The machines then take turns, each makes only the functions it really uses, and lets go of them before the next begins. So ten machines need about as much memory as two.

**Not yet:** one program whose parts run on different machines at the same time, and machine code for them. Acting as another machine covers its numbers and layouts, not its speed, its memory or its libraries.

## Code that writes code

**Decided:** `quote(a + 1)` gives code as an ordinary value of the type `Code`. `@` in front of an expression works it out while compiling, and `@f(...)` puts the code it gives into the program.

**Why:** the same language while compiling and while running, and a visible mark where code was made. What `@` puts in is checked like everything else. A package's code can never reach a name of yours that you did not hand over.

## Calling C

**Decided:** `library m:` and below it each function with its one signature. Values are converted to it or refused. Nothing has to be generated or compiled first.

**Why:** a C function has exactly one signature, so it belongs in one place, not at every call. The name in the program and the file on the disk are separate: any expression can say where the library is. On a chip that cannot load anything, `lily export` writes small bridges for its C compiler, and the program stays the same. See [calling C](calling-c.md).

## The operating system is a contract

**Decided:** what each system offers is written down as bare facts, in one file for each. Above them, one concept lists what every computer with an operating system can do, and each system fulfils it in its own way.

**Why:** facts without logic can be checked against the real headers, and translated to other languages. And with the contract in one place, the compiler tells whoever adds a system what is missing. A microchip or a GPU is another kind of surrounding, with a contract of its own. See [the operating system](os.md).

## Trust is earned

A package is approved by the hash of its exact content, and has no powers beyond computing unless you grant them: `print`, `terminal`, `files`, `foreign`. The rules and their limits are in [SECURITY.md](../SECURITY.md).

## How the compiler is built

```
your text  -->  syntax tree  -->  Core  -->  checked Core  -->  a module
           lex, parse       lower      check
```

**Core is the center.** It is a small language in which every type and every step is written out. It is also valid Lily, so you can read it, save it, change it and run it (`lily core FILE`). Everything after it knows only Core.

**The checker trusts nobody.** It shares no code with the part that writes Core, so a mistake there is found and does not become a hole.

**What happens with Core is up to modules.** The interpreter is one, the writer of C headers is another, and one for machine code can join without a change to the core.

**As little C as possible.** The command line, the conversation, the terminal, files and the whole standard library are written in Lily. The aim is a compiler that is written in Lily completely. So before adding C, ask whether it can go into `compiler/library`.

## What was tried and dropped

| Idea | Why it went |
|---|---|
| objects, with functions called through a dot | two ways to do everything; see above |
| filtering as syntax inside loops | `filter` is an ordinary function and does the same |
| a word to mark functions for compile time | any function can run while compiling; `@` at the call says so |
| names like `read_whole`, `from_bytes`, `value_at` | replaced by `read(Type, from)` |
| a C function written as `f(x: Real) -> Real = foreign("m", "f")` | clumsy beside `library m:`. It remains as Core's way to write it |
| `copy xs` as a word of the language | `copy(xs)` is an ordinary function that can be handed over and extended |
| `null` | `T?` means "a `T` or `none`", and `none` cannot be overlooked |
