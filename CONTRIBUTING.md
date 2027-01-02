# Working on Lily

Welcome. Start with [the design](docs/design.md), which gives the reasons, and then [the compiler](compiler/README.md), which shows where things are. [The roadmap](docs/roadmap.md) says what would help most.

## Setting up

``` text
cd compiler
make                                    # ./lily
make test                               # the quick tests, for after every change
make test SET=numbers                   # the set for the part you work on: language, numbers, machines or safety
make test SET="ranges docs"             # or only these files of tests/
make test SET=full                      # every check, before a version is complete
make format                             # lays out the code, with clang-format and black
```

| You changed | Run |
|---|---|
| anything | `make test` |
| the parser, or how programs are compiled | `make test SET=language` |
| arithmetic, lists, grids or the library | `make test SET=numbers` |
| contexts, systems, or calling C | `make test SET=machines` |
| memory, packages, or anything a stranger's program can reach | `make test SET=safety` |

Only the full set tries thousands of random programs, so it finds rare mistakes that the others miss.

The tests need Python 3.9 or later with `numpy`, `scipy`, `z3-solver` and `antlr4-python3-runtime==4.13.2`. If clang, mingw, Wine or cross compilers with qemu are there, they are used too, and otherwise skipped with a note.

**A change of the grammar** goes into [`grammar/Lily.g4`](grammar/Lily.g4) first, where it is easiest to see whether it is natural. What needs a special case there is usually hard to learn, too. Then `make grammar`, which needs Java, makes a parser of it, and `compiler/core/parse.c` gets the same change. `make test SET=language` compares the two on hundreds of programs.

What you contribute is published under the [MIT license](LICENSE), like the rest.

## Before you change the language

Write down, on one page:

- **The problem,** as a real program that is hard to write, hard to read or wrong today.
- **The change,** as the same program afterwards. Take the smallest one that solves it.
- **The price:** what every reader has to learn. "Nothing" is the best answer, and "one rule less" is better still.
- **The long form,** if it is a shorter way to write something. It has to mean exactly the same, and goes into [the ladder](docs/ladder.md) and, if it can be recognised, into `compiler/modules/shorter`. Why is in [the design](docs/design.md#as-much-as-a-person-can-take-in).

Three things are not up for trade: what runs is what was written, a security rule never gets weaker, and code marked `proven` stays provable.

## Before you change the code

- **Can it be Lily?** If so, it goes into `compiler/library` or `compiler/command`, not into C.
- **Comments say why,** or what a thing is for. The code says how.
- **Names** follow [these rules](docs/naming.md): whole words, no underscores, and no types in them. The C code keeps the habits of C.
- **Each bug gets a test** that fails without the fix.
- **For the C code,** read "For those who change the C code" in [SECURITY.md](SECURITY.md) first.

## The voice of the messages

Somebody reads a message when something just went wrong, and wants to get back to their idea. So:

1. **The fact first, then the way out.** Show the code to write whenever there is any.
2. **Never blame.** Say what the program does, not what the person did. No "illegal", "invalid" or "bad".
3. **Own what is ours.** If Lily cannot do something yet: "I can't do that yet".
4. **One sentence, two at most.** No jokes and no exclamation marks. A message is read a hundred times.
5. **Everyday words:** "a value goes here", not "expected expression".
6. **Praise only what was checked.** A thousand tries are a good sign, not a proof.

| Instead of | Lily says |
|---|---|
| `'y' is not defined` | `I don't know 'y' here. Did you mean 'x'?` |
| `no matching overload for 'area'` | `I know 'area', but not for (Int); line 2 defines area(w: Real, h: Real)` |
| `expected an indented block` | `the lines after ':' need to be indented, so I can tell they belong to it` |

The documents follow the same rules: what something is for before how it works, a program that runs, and the limits admitted.
