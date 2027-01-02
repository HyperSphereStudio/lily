# Changes

What is new in each version. The number has three parts: before 1.0, a change that can break a program raises the second one, and everything else the third.

## 0.1.0

The first version with a number, and the first that is meant to be handed on.

**The language** is what the [guides](docs/guide/1-first-steps.md) describe: functions chosen by the types of all values, types without classes, failures as ordinary values, arrays of any number of dimensions in the manner of Julia, a dot for value by value, concepts with laws, contexts for other machines, and code as a value.

**New since the last state of `main`:**

- **Types can be left out in more places.** A function that calls itself needs none: `fact(n) = if n == 0: 1 else: n * fact(n - 1)`.
- **`x == none`** asks whether something is there.
- **`d[i] += x`** and **`d[1..3]`** work for every type that says what `d[i]` is.
- **One `Array[T, N]`** for lists, matrices and everything beyond: the type of the values, then the number of dimensions. `Array[T]` is a list, short for `Array[T, 1]`. It takes the place of `Grid[T]`, and functions are written once for every `N`. `size(a)` is a tuple, and so is a place in all dimensions.
- **`NTuple[T, N]`** has the type first as well. A field in C such as `char name[16]` is `name: NTuple[u8, 16]`.
- A list has no length in its type any more: `length(xs)` instead of a named length `n`, in proven code too.
- **`any` and `all`** work as in Julia, for every array.
- **`uppercase` and `lowercase`,** for the Latin, Greek and Cyrillic alphabets.
- **`lily run FILE a b`** hands words to the program, which finds them with `arguments()` of `os`.
- **`lily version`.**
- **[The short form](docs/short-form.md):** the same program in the least room, with `lily shorter` and `lily longer`.
- **`use compiler`:** a program can look at the syntax tree, the words and the Core of another one.
- A loop on the last line of `in context gpu:` is the list that it gives, as everywhere else.
- On Windows, names of files and folders may have letters of every language: `lily run café.lil`.
- Text may hold the invisible joiners that Persian, Hindi and emoji need.

**Documents:** [interfaces](docs/interfaces.md) shows what each short form stands for, and how a type of yours joins in. [Contexts](docs/contexts.md) has a page of its own. Examples leave out types that say nothing.

**What is missing** stands in [the roadmap](docs/roadmap.md), above all machine code: Lily is interpreted for now.
