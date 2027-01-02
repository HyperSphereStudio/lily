# Names

A name is read a hundred times for every time it is written. This page says how names are made in Lily, in the library and, if you like, in your own programs. Lily does not enforce any of it.

**In short:** `iswindows`, not `on_windows` or `isWindows`. One whole word if the types can say the rest. Two words written together if they still read at first sight. Types are written `LikeThis`. No underscores.

## Find the name in four steps

**1. Is one word enough?** Usually it is, because the types of the values say the rest. Ask what the second word is:

| The second word is | So it becomes | Example |
|---|---|---|
| a type | a value | `read_int(text)` → `read(Int, text)` |
| a thing that is handled | the type of the value | `remove_file(name)` → `remove(File(name))` |
| a way of doing it | a named value | `sum_columns(g)` → `sum(g, dims: 0)` |
| a second job | a second function | `sort_and_print(xs)` → `print(sort(xs))` |

**2. Are two words needed?** Then write them together, in small letters: `startswith`, `sortby`, `hostname`.

**3. Read it aloud.** If a stranger could stumble, take another word and not an underscore. Be careful when

- two vowels meet: `gammaabove` became `gammaupper`;
- another word appears: is `nowhere` "no where" or "now here"?
- there are three words or more. A long name often means that step 1 was too quick.

**4. Look at the line where it is used.** `if startswith(line, "#")` reads like a sentence. That line is what counts, not the definition.

## By kind

| What | How | Examples |
|---|---|---|
| a question, answered by yes or no | `is` or `has` in front, or a verb that asks | `iseven`, `issorted`, `contains`, `exists` |
| doing something | a verb | `write`, `remove`, `sleep` |
| giving something | what it gives | `size`, `hostname`, `mean` |
| giving a changed copy | the verb. What you hand over stays as it was | `sort(xs)`, `reverse(xs)` |
| a type | capital letters at the start of each word | `File`, `BadBytes`, `ProcessInformation` |
| a concept | the same. What something **is**, or can do | `Shape`, `Monoid` |
| a type not known yet | one capital letter | `T`, `K`, `V` |
| a value in your program | what it stands for. Short where it lives for two lines, whole words where it lives longer | `i`, `line`, `total` |
| a test | `test` and what is tested | `testarea()` |
| a file | one word in small letters | `linear.lil` |

Whether a function changes something is **not** part of its name. Julia adds a `!` for that. In Lily, its type says whether a value is shared, so that a function *can* change it, and its description says whether it does. Where a name gets another value, `var` says it at the definition and at the call: `bump(var n)`.

## Whole words

Write `position`, not `pos`. What everyone in a field says stays as it is, though, because there the short form *is* the word: `fft`, `svd`, `gcd`, `sin`, `argmax`. Matrices keep the names they have in Julia, such as `inv`, `det` and `permutedims`, so that nobody has to learn them twice. The same goes for established terms: `leastsquares`, `standarderror`.

Say units with a type or in the description, not in the name: `sleep(0.5)` takes seconds, as everything in `os` does.

## Names that belong to others

A function of another library keeps the name its owners gave it, letter by letter: `c._wfopen`, `kernel32.GetStdHandle`, `posix.F_SETFD`. That way you find it in their documentation. The C code of the compiler follows the habits of C, with underscores.

One underscore has a meaning in Lily: `_` alone is a part that you do not need, as in `Card(number, _)`.

## Why this way

**Short words beat abbreviations.** In one experiment, programmers found defects 19% faster with whole words than with letters or abbreviations ([Hofmeister, Siegmund and Holt, 2017](https://www.se.cs.uni-saarland.de/publications/docs/HoSeHo17.pdf)).

**The place of use decides.** That is the first rule of the [Swift guidelines](https://www.swift.org/documentation/api-design-guidelines), and it fits every language.

**Types instead of words** is what multiple dispatch is for. The [style guide of Julia](https://docs.julialang.org/en/v1/manual/style-guide/) draws the same conclusion: a name of several words may hide several ideas.

**Writing words together has a price.** Julia's own library does it in names like `splitpath`, but its style guide now advises packages to use underscores. An eye-tracking study also found that names with underscores were recognised faster than names in camelCase ([Sharif and Maletic, 2010](https://ieeexplore.ieee.org/document/5521745)). Lily takes the calmer look and pays for it with the steps above: at most two words, both short, and a better word when they blur. If a name only works with an underscore, it is the wrong name.
