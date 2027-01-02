# How Lily protects you

Lily makes three promises about safety:

1. **A mistake stays a mistake.** Whatever your program does, it ends with its result or with a message. It never damages memory.
2. **A stranger's code does only what you allowed.** You approve its exact content and its powers, one by one.
3. **You can see what is there.** Nothing important is hidden in a name, a message or a file.

This page says how, where each promise ends, and which test holds it up. Whoever changes the C code works by it.

## Who could attack, and with what

| Who | What they control | What they must not get |
|---|---|---|
| A package you approved | its code, types, function names and laws | anything you did not allow: files, the screen, C, your names |
| A package you did not approve | the same, and its file names | anything at all: it does not run |
| Somebody who sends you a program or asks you to look at one | the whole text | a crash, a hang or a false picture while you `look` at it or `check` it |
| Somebody who sends your program data | files, messages, bytes | a value that your types forbid |
| A C program that calls Lily | every value and length | a crash inside Lily |

Your own program is trusted: `lily run mine.lil` may do what you may do.

## The rules

Every rule has tests in `compiler/tests/security.py`, with the same number. `make security` runs them. A rule may become stricter, never weaker.

| | Rule | Where it is kept, in `compiler` |
|---|---|---|
| 1 | **A size is checked before it is used.** Every length, place and number of bytes has a limit, and no sum of them can run over | `core/layout.c`, `lists.c` |
| 2 | **A single value has a largest size**, 65,536 places. What is more goes into a list | `core_cells` in `core/ir.c` |
| 3 | **Deep and large things end in a message.** Everything that calls itself asks first whether there is stack left, and every piece of memory is counted | `run_low` and `run_memory` in the interpreter |
| 4 | **Core is checked before it runs.** The interpreter runs nothing that `check.c` has not accepted, so a mistake in the compiler cannot become a hole | `core/check.c` |
| 5 | **Nothing of a stranger runs without approval** of its exact content, by `run`, `test`, or while compiling | `core/packages.c` |
| 6 | **A package has only the powers you gave it**, also through other packages and through functions that you call for it. It may say how its own types look | `core/lower/functions.c`, `Run.quiet` |
| 7 | **What comes from outside is checked at the door**: lengths, number ranges, text, names with a zero byte, and every rule a type has. Bytes that break a rule are a failure, `BadBytes`, which the program has to deal with. That holds for results from C, for bytes, and for C calling Lily | `from_c.c`, `embed.c`, `library/files.lil` |
| 8 | **A claim cannot hide its own failure.** What a law writes does not reach the verdict | `core/lower/laws.c` |
| 9 | **Compiling comes to an end**, and takes at most half of the memory | `core/lower`, `core/base.c` |
| 10 | **Nobody takes over a name.** Your own definitions come first. A package can add to a name of Lily's for its own types; for any others, Lily asks which you mean. The order of `use` changes nothing | `core/packages.c`, `core/lower/choosing.c`, `names.c` |
| 11 | **Lily writes only its own files.** `lily export` follows no link, replaces nothing that it did not write itself, and puts no text of yours into C unchecked | `modules/export-c` |
| 12 | **What you see is what is there.** Hidden characters, letters of two alphabets in one name, and commands to the terminal are refused or shown as such | `core/lex.c`, `core/base.c`, `command/main.lil` |

## Where the promises end

It would be wrong to keep quiet about these:

- **C can do anything.** A program or package with `--allow=foreign` is as powerful as you are. A wrong signature in a `library` list can damage memory, and nobody can notice in time. [Calling C](docs/calling-c.md) says how to be careful.
- **`lily check` on a package works out its `@` code**, with no powers and within a limit, before you have approved it. `lily look` runs nothing at all.
- **Text can speak to your terminal.** Lily cleans its own messages. But if you `print` a text from a stranger, control characters in it reach the screen, as in any language.
- **`lily.lock` belongs to your project.** If somebody sends you a whole project, its lock file approves what they approved. That gives them nothing extra, since you are about to run their program anyway, but look before you do.
- **Starting programs counts as calling C.** `use os` in a package needs `--allow=foreign`, since a program can do anything that you can.
- **`--allow=files` means all your files**, not one folder.
- **A package can still waste your time.** While your program runs, an endless loop ends when you press Ctrl+C. Memory has a limit; time has none.
- **A package can give wrong answers.** Laws and tests find many of those. Reading the code finds more.
- **Approval is about content, not people.** `sha256` says that the code is the one you approved. It does not say who wrote it.
- **Names in one other alphabet** can look like Latin ones from beginning to end. `lily look` marks every such name; they are not refused, because people write programs in those alphabets.
- **Secrets are not wiped from memory**, and how long something takes can depend on a secret. Do not write cryptography in Lily yet.
- **Nobody outside has looked.** This was examined by AI reviewers and by tests. That is not the same as an independent audit, and for anything that matters you should want one.

If you run code that you truly do not trust, put a second wall around it: a separate user, a container or a virtual machine.

## For those who change the C code

- Ask for memory with `run_memory` or an arena, never with `malloc`. Work out sizes with the functions that check them.
- A function that calls itself begins with `run_low`, or counts how deep it is.
- Never trust a length, a pointer or a number that came over the C interface. Look at it in `from_c.c`, once, and then use the copy.
- Something you keep while Lily code runs may be gone afterwards: a call can grow a list, and then it lies somewhere else.
- Text goes to people through `ly_harmless`, so it cannot speak to their terminal.
- Write into text with `buf_fmt`, never into an array by hand.
- A new built-in function never decides silently. If a package has one that fits as well, Lily asks which is meant. So a new name in the library can make an old program ask once, and is worth a thought.
- Where a library is may come from the program (`library z(findz()):`), and only for that one `library`. Never let one file change where another one's library is loaded from.
- The less C, the less can go wrong. If it can be Lily, write it in Lily.

Before a change goes in: `make test SET=safety`. Before a version is complete: `make test SET=full`, which also gives the compiler thousands of damaged programs, with a build that stops at the first wrong step in memory.

## If you find a hole

Add the smallest program that shows it to `compiler/tests/security.py`, see it fail, and then fix it. There is no private address for reports yet. There has to be one before the first public release.

## What has been found so far

Lily was examined several times by AI reviewers whose task was to break it, never by an outside expert. They found several dozen holes, and each one that was closed left a test behind. The worst, so that you know where to look:

- A package without any powers could write to the screen, use the powers of the program around it through quoted code, or run without approval if its path was written differently.
- Types of an enormous size, and values nested very deeply, damaged memory or ended in a crash.
- A value that came from C, and `x[i] = v`, could break the condition of a type.
- `lily export` could write through a link into another file.
