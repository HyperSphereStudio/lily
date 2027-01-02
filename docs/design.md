# The design of Lily, and the reasons

This page explains how Lily thinks. Read it if you want to change something, or if you wonder why it is not like the language you know. Each section says what was decided, why, and what it costs.

## What it is for

One language for people who usually need several: the beginner, the scientist, the mathematician, the person who trusts no stranger's code, and the person who writes for a chip. Languages that try this tend to grow until nobody knows all of them. So four questions decide every change:

1. **Can a stranger read it?** A program is read far more often than written. Plain words win over symbols, except in mathematics, where the symbols are the plain words.
2. **Is it one rule fewer, or one more?** A feature should replace something. Exceptions to rules are the most expensive thing a language can have.
3. **Is anything hidden?** Costs, failures, changes and powers are visible where they happen.
4. **Does understanding make it shorter?** Who knows more should have to write less, and lose nothing of what it says.

## As much as a person can take in

**Decided:** a line of Lily carries as much meaning as a person can take in, stays exact, and a beginner can use the language from the first hour. One rule makes these three into one: **every short form stands for a longer one, and means exactly the same.** So nobody learns a program twice, and nothing that was learned first turns out to be wrong later. [Interfaces](interfaces.md) shows what each short form stands for.

**What is known about people:**

- Attention holds [about four things at once](https://www.cambridge.org/core/journals/behavioral-and-brain-sciences/article/magical-number-4-in-shortterm-memory-a-reconsideration-of-mental-storage-capacity/44023F1147D4A1D44BDC0AD226838496), and what a *thing* is depends on what one knows. So density is meaning per thing, not per letter: `sum(xs)` is one thing, and the same loop is five.
- Mistakes were found [19 % faster with whole words](https://www.se.cs.uni-saarland.de/publications/docs/HoSeHo17.pdf) than with abbreviations. So short forms leave out steps, and never shorten words.
- What helps beginners [gets in the way of experts](https://link.springer.com/article/10.1007/s10648-007-9054-3). So help stands beside a program, in messages and in `lily help`, and not in the language.
- Certain tiny patterns make people [predict the wrong result](https://pure.psu.edu/en/publications/understanding-misunderstandings-in-source-code/). So what can be read two ways is refused, however short it is: `a and b or c` needs parentheses.

**What it asks of a new short form:** it has a long form that people know. Nobody needs it to get on. It leaves out a step and keeps the meaning. And it reaches far: one dot for every function and operator is one thing to learn, and five special cases are five.

**Types are left out too.** `larger(a, b) = area(a) > area(b)` works for everything with an area, and Lily finds out the rest. A type is written where it decides something: in the fields of a type, where one of several definitions is meant, and where a number has to have a certain size.

**Cost:** there are several ways to write one thing. That is allowed only where one of them is shorter.

**A second spelling:** [the short form](short-form.md) has `ret` for `return` and braces for indentation. It is the same language, word for word, and `lily longer` turns it back. The usual form is for learning, for documents and for packages.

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

**A claim may have gaps.** While you are still writing a type, `claim Shape[Square]` stands even if `name` is not there yet. What is there must fit, and everything that gets by without `name` runs. The line that needs `name` for a `Square` is where Lily stops, still while compiling, and it says which claim promised it. Laws that need something missing wait, and `lily test` lists them as `later`. `lily check` lists every gap of your own claims.

**Cost:** a forgotten function is no mistake until something needs it. In a library, where nothing may need it yet, run `lily check`.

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

## Memory without a collector, and who sees a change

**Decided:** numbers, texts and values of an ordinary type are values: whoever has one has his own. A list is shared, as in Julia. After `ys = xs` both names mean the same list, and a change through one is seen through the other. A type of your own says for itself which it is:

``` text
type Point:                     # a value: every name and every place has its own
mutable type Account:           # shared: a change is seen by everybody who has it
```

`copy(x)` gives one that shares nothing with `x`, at any depth. `frozen(x)` gives one that nobody can change. `var` has nothing to do with it: it says that a *name* may get another value.

**Why on the type:** whether an account is one thing that many look at, or a number like 7, is decided once, by whoever writes the type. Before, every function that changed a list and every call of it had to say `var`, so the same fact was written down again and again.

**Why no collector:** one that stops the program at moments nobody chose does not fit on a small chip, and freeing by hand is the largest source of security holes there is. In Lily each shared thing knows how many names and places have it, and goes at once when the last one does. Only types that can lead back to themselves, such as a node with neighbours, are also looked through for circles now and then. What merely passes through a function is not counted at all.

**What several threads may do:** the passes of a parallel loop read what is shared and change only what they made themselves. A change to anything else stops the program with its line.

**Cost:** `add(xs, 3)` does not show at the call that `xs` is changed. Whoever hands a list on and wants to be sure hands on `frozen(xs)` or a copy. And an ordinary type with a list in it is a value whose list is still shared by its copies.

**How things lie in a list:** every number has its true size there, and so has a struct or a choice that is made of nothing but numbers. A million `i8` are a megabyte, and a list of numbers looks exactly as C expects it. Only on its way through a function does a number take 8 bytes, because that is quicker to work with.

## Parallel work without locks

**Decided:** `ys = parallel for x in xs: work(x)` runs its passes at the same time. Each gives one value, and that is the only thing it can write. It reads copies of the names around it and cannot change them, print, call C or ask the computer.

**Why:** two threads that change the same thing are the hardest mistakes there are, because they show up only sometimes. Here such a program cannot be written. So there are no locks to learn, and the result is the same with one processor and with sixty-four. If several passes stop with a mistake, the first one in the order of the loop is told.

**Why it is the same shape as a GPU:** there, too, many passes run one function on different places. So this is the loop that a module for GPUs can take as it is.

**Cost:** each pass is a call, and starting threads takes a moment. Lily does the first passes alone and starts threads only if that took longer than a fifth of a millisecond. Adding up works by giving a list first: `sum(parallel for x in xs: work(x))`.

## Counting from zero, and indentation

Positions start at 0, and `0..<n` leaves out the end, so lengths and offsets need no `+ 1`. In a loop, a range costs one register for the counter and one for the end, and none for what is written down as a number, so it suits small chips. It stops when it has reached the last number, which is worked out once; so one comparison is enough in both directions, and `250..255` works for a `u8`. Real numbers come from the count and not from adding up steps, which would add up their mistakes: `0.0..1.0 by 0.1` has `0.3` in it, and not `0.30000000000000004`. Where you do not need positions, you do not see them: `for x in xs`, `xs[last]`, `sum(xs)`. Blocks are indented, because people read the indentation anyway. **Cost:** inside `( )` a block has room for one step only.

**A dot means value by value,** as in Julia: `sqrt.(xs .* 2 .+ 1)`. `*` between matrices stays the matrix product, so a reader sees which one is meant, and `+` without a dot never hides that lists are stretched. Everything with a dot in one expression becomes one loop without lists in between, so it needs the memory of the result and nothing else. Parts without a dot are worked out once, before the loop. Two lists must be equally long; only with more dimensions is a length of 1 stretched, because there it can be seen in the shape. **Cost:** `xs .+ [5]` is a mistake here, where Julia allows it. `xs .+= 1` changes what is there; for now it still makes one list on the way.

**Arrays are Julia's,** in how they are written, in their names and in nearly all rules, because few things in scientific programming are so well thought out, and because people who know one should know the other. `[1 2; 3 4]` is a matrix, `g[0, ..]` a part of it, and a list of lists stays a list of lists. What differs, differs for a reason: places count from 0 as everywhere in Lily, `..` stands where Julia has `:`, and whole numbers and reals are not mixed silently. **Cost:** inside of `[ ]` a space has a meaning, so `[1 -2]` has two values and `[1 - 2]` one. There is one type, `Array[T, N]`, for lists, matrices and everything beyond, so a function is written once for all of them. The letter for the type comes first and the number second, here and in `NTuple[T, N]`. And a part is a copy and never a view, so changing it does not change the whole; a large part costs its memory.

**A second way needs a reason.** There is no `for 3 times` beside `for _ in 1..3`, because it could do nothing else. But every operator has a function of the same meaning, `a + b` and `plus(a, b)`, so that it can be handed over: `fold(plus, xs, 0)`, or just `fold(+, xs, 0)`. `first(x)` works for a set or a queue too, where `x[first]` has no meaning. And `Int or none` is there beside `Int?`, because `or` works the same for every type.

## Arithmetic tells the truth

Whole numbers stop the program when they overflow. Wrapping around is there by name: `wrapadd`. `7 / 2` is `3.5`. How many times 2 goes into 7 is `div(7, 2)`, which rounds down, so that `div(a, b) * b + a % b` is always `a`.

**A number becomes one of a wider kind by itself,** where nothing else fits: `n * 1.5`, `sqrt(n)`, `[1, 2.5]`, and `Point(1, 2)` for fields that are `Real`. A whole number becomes a longer one or a real one, and `f32` becomes `f64`. It never goes the other way without a word, and `i64` with `u64` is refused, because neither holds the other. This is tried only after everything else, so it gives a meaning to lines that would be refused, and changes none that work. A type of yours takes part if it says how a number becomes one: `extend convert(as: Type[Money], x: Int) = ...`. **Cost:** a whole number above 9,007,199,254,740,992 is rounded when it becomes a `Real`. Lists are not converted, because that would make a copy nobody asked for. Proven code says every step itself.

**Real numbers come out the same everywhere,** to the last digit. The mathematics library of each system rounds in its own way, so Lily brings its own `sin`, `exp` and the others, made only of the steps that the standard for real numbers fixes exactly. There are three kinds: for `Real`; for `f32`, which never uses a longer number on the way; and `Fixed`, with its small relatives `Fixed8`, `Fixed4` and `Fixed2`, for chips without real numbers.

**Cost:** such a function takes about a tenth of a microsecond longer than that of the system.

## Contexts: where code runs

**Decided:** a program is read once and stays a syntax tree that knows of no machine: `Int` is a word in it, not a number of bits. Only when something is to run does a **context** turn it into functions. The context is all that the compiler knows. How wide `Int` is, which libraries there are and how `sqrt` is done comes from there, and from nowhere else. [Contexts](contexts.md) describes them.

**Why:** the compiler itself knows only how Lily is written, so it stays small, and a new machine is a page of definitions in Lily. Nothing in the compiler lists the machines, so one for your own chip is as good as those that came with Lily.

**What a context replaces is replaced only there,** and only what is marked `open`. If a module could replace things, the meaning of `sqrt` in your file would depend on a line in somebody else's.

**Going there is a block,** `in context gpu: blur(image)`. It looks like nothing else in Lily, so neither a reader nor the compiler can mistake it.

**Why `Int` is not the same everywhere:** on computers `Int` and `Real` have 64 bits. On a GPU and on small chips they have 32, because 64 are slow there or missing. Who needs a size everywhere writes it: `i64`, `f32`. `lily check FILE --for=gpu,msp430,windows` finds a number that does not fit while you are still at the desk.

**Cost:** values are copied there and back. Each context makes its own copy of the functions it uses.

## Code is lowered when it is needed

**Decided:** code stays a syntax tree until somebody needs it. Then it is lowered, once, for the types and the context it is needed for. It is not worked on again after that.

| You say | What is lowered |
|---|---|
| `lily run` | a function when the program first gets to it |
| compile it, as `lily core` does | everything that can be reached from the program's own lines, or from `main` |
| `lily check`, or a library without lines of its own | everything in the file, because that is what was asked for |

What the program cannot reach is never looked at after it was parsed. A claim asks whether a function is there and has the right types, and not what is in it. So it lowers nothing, unless a law has to be tried or a function does not say what it gives.

**Why:** the later this happens, the more is known. By then the types of all values, the context with its sizes and constants, and the lengths that are part of a type are settled, so they cost nothing while the program runs. What nobody needs costs nothing at all.

**Watching a program while it runs,** to tune it for what it really does, is something you can ask for. It is never what happens by itself, because then the same program could behave differently from one run to the next.

**Cost:** a mistake in a branch shows when the program gets there, and not before. `lily check` finds it at the desk.

**Not yet:** a program with `parallel`, `in context` or function values of mixed kinds is lowered before it starts, and so is one for a chip with little memory, because there something has to be known about all of its functions. And nothing can be watched so far.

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

## Where the ideas come from

Little in Lily is new by itself. Much of it was drawn from languages that got something right, above all from Julia, and then made to fit together:

| From | What |
|---|---|
| [Julia](https://docs.julialang.org/en/v1/manual/arrays/) | the types of all values choose the definition; short functions written `f(x) = ...`; one dot for value by value; matrices, their syntax and their names; `zero` and `one`, `eachindex`, `mapslices` and many other names in the library; names of their own for the types of C; code that is a value |
| Python | blocks by indentation, counting from 0, and how much can be said without signs; NumPy and SciPy are what the library is measured against |
| Swift | `..<` for a range without its end, and `T?` for a value that may be missing |
| Rust | that memory can be safe without a collector. Lily takes simpler rules and counts |
| APL | that a notation can carry thought, and that whole lists and matrices are single things |
| ML and Haskell | types that are one thing *or* another, `match`, and saying what a type must be able to do. Algebra adds the laws |
| F# and Elixir | `x \|> f` |
| Fortran and LAPACK | the first dimension lies together in memory |

Nobody there is to blame for what became of it here. If you find an idea whose source is missing from this table, please say so.

## What was tried and dropped

| Idea | Why it went |
|---|---|
| objects, with functions called through a dot | two ways to do everything; see above |
| filtering as syntax inside loops | `filter` is an ordinary function and does the same |
| a word to mark functions for compile time | any function can run while compiling; `@` at the call says so |
| names like `read_whole`, `from_bytes`, `value_at` | replaced by `read(Type, from)` |
| a C function written as `f(x: Real) -> Real = foreign("m", "f")` | clumsy beside `library m:`. It remains as Core's way to write it |
| `copy xs` as a word of the language | `copy(xs)` is an ordinary function that can be handed over and extended |
| nested lists as matrices, `[[1, 2], [3, 4]]` | the same text meant a list or a matrix, depending on what was around it |
| `Grid[T]` beside `Array[T]` | two names for one idea; now there is `Array[T, N]` |
| a length in the type of a list, `Array[T, n]` | it looked like a number of dimensions. `length(xs)` says it, and an `NTuple[T, N]` has its length in its type |
| `var` at every call that changes a list | the type says once whether a value is shared |
| `null` | `T?` means "a `T` or `none`", and `none` cannot be overlooked |
