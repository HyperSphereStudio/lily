# State and roadmap

Lily is a first draft. This page says what you can rely on, what you cannot, and what would help most.

## What works

- The whole language as the [guides](guide/1-first-steps.md) describe it, run by an interpreter. Every example in the guides was run and gives what it shows.
- A [standard library](library.md) written in Lily: collections, text, files, the terminal, linear algebra, statistics, calculus, automatic derivatives and more. Its mathematics was compared with NumPy and SciPy.
- Calling C libraries, and being called from C.
- One way to use [the operating system](os.md) on Linux, macOS and Windows, and its definitions for five other languages.
- Approving packages by their content.
- A conversation, `lily`, for trying things.

## Where it was tested

| | |
|---|---|
| Linux on Intel and AMD | every test |
| Windows | under Wine, and the examples on a real one |
| macOS | never on a real one. Only its rules for calling C were tested, in an emulation |
| ARM, 64 and 32 bits | calling C in both directions, emulated, also on a Cortex-M7 without an operating system |
| GPUs and 16-bit chips | `in context gpu:` for a part of a program and `--for=gpu` for all of it act as if on one, with its numbers, sizes and functions, but run on your processor. There is no module that makes programs for them yet |

## Known weaknesses

- **Speed.** Calls take a few hundred nanoseconds. Heavy loops are many times slower than C.
- **A parallel loop copies what its passes give,** so a pass cannot write straight into a list that is already there.
- **A list in a `var` inside a loop keeps its room** until the function ends, or until the next pass begins.
- **The memory of a context is counted for lists only.** Numbers on their way and the calls themselves are not, so a program that just fits into `memory = 2048` here may not fit there. Lists inside of lists are counted as large as they are on this computer.
- **A list that is inside itself cannot be printed or compared.** Both stop with a message. `copy` can do it.
- **A call does not show that it changes a list.** `lily check` could say which functions change what they are given.
- **Sizes are not part of types,** so two matrices that do not fit are found while running, not before.
- `var` cannot be used for a value whose definition is only chosen while running.
- Only a few functions can be proven, and the prover is a separate program.
- The numbers in `macos.lil` were never compared with the headers of a real Mac.
- No outside expert has looked at the security.

## From the first hour to mastery

[The design](design.md#as-much-as-a-person-can-take-in) says that understanding should be rewarded with brevity. What is there: [the ladder](ladder.md), `lily shorter`, `lily help NAME`, messages that show what to write, and guides that build on each other. What is missing:

1. **The way down.** `lily longer FILE` would write a dense line out step by step, for whoever reads the program of somebody further up. It needs the same rules in the other direction.
2. **Exercises that answer.** A `lily learn` that asks what a line will show, comes back to what was wrong after a day and after a week, and goes on at the height where you are.
3. **Types in `lily shorter`.** It compares text. With the types it could say more, and never has to warn.
4. **Library names that can be guessed.** `some` and `every` are `any` and `all` nearly everywhere else. Lily answers with the right name, but the best message is the one nobody needs.
5. **Nobody was ever watched learning it.** Everything here is taken from research about other languages. Ten beginners and ten experts with the same tasks would show more than any of it.

## What would help most

1. **CSV, JSON and dates,** and upper and lower case. Small modules in Lily, good first contributions.
2. **A module for machine code,** with LLVM. It reads `core/ir.h`; nothing in the core has to change. Then each context can choose how its code runs, and `in context gpu:` can use a real GPU.
3. **Sizes in types:** `Matrix[T, rows, columns]`.
4. **Handing Lily functions to C,** for libraries that call back.
5. **Contracts for other surroundings** beside that for operating systems: microchips, and GPUs.
6. **Units,** such as `3 [m] / 2 [s]`. The parser reads them already.
7. **The parser in Lily,** as the first step to a compiler without C. `tests/parity.py` can already compare it.

Before a first public release: an address for reporting security holes, a run of every test on real Windows and macOS machines, and a promise about what will not change any more.
