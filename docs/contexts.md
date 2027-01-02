# Contexts: where code runs

A program does not say what machine it is for. `Int` is a word in it, not a number of bits. What the word means is said by a **context**: the place where the code runs. Your computer is one, a GPU is another, and you can describe one of your own in a few lines.

Most programs never mention them. You need this page if a part of your program runs somewhere else, if you write for a chip, or if you want to change what Lily itself knows.

## Going there

```
about() = "{context.name}: Int has {8 * sizeof(Int)} bits"
print(in context gpu: about())
```

It shows:

``` text
gpu: Int has 32 bits
```

- `in context gpu:` runs a block there. What it gives comes back, and values from around it are copied there. A whole number that does not fit there stops the program at that line. A real number keeps as many digits as there is room for, which is about 7 on a GPU.
- `context` is the place where this code is running. Ask it for `context.name`, `context.system`, `sizeof(context.Pointer)`, or whatever is `public` there.
- `lily run FILE --for=gpu` runs the whole program there. `lily check FILE --for=gpu,msp430,windows` finds what would not fit, for several at once.

A function can have a definition of its own for one place. Lily knows the place while it compiles, so the other one is not even there:

```
best(a, b) = "the usual way"
best(a, b) where context.name == "gpu" = "the way for a GPU"
print(best(1, 2), in context gpu: best(1, 2))
```

It shows:

``` text
the usual way the way for a GPU
```

Today every context is run by the same interpreter on your computer. You see what a GPU would compute, and not its speed.

## Describing one

A context is a block of definitions, and says on which other one it stands:

```
context mychip on chip:
    extend type Pointer = u16            # chip left this open
    open memory = 8192                   # and whoever stands on mychip may change this
    public lanes = 8                     # context.lanes
    extend sqrt(x: Real) -> Real = x     # its better way for a function that is open
print(in context mychip: context.lanes)
```

What it does not say comes from the one below. `open` means that others may change it, `extend` changes something that is open, and `public` makes a name readable from outside. Everything else is settled, as in a module.

The block can stand in your program, or in a file `mychip.lil` beside it. If there is nothing to add, `context board on mychip` is enough. A module that needs names of `gpu` says `use gpu`, and is then refused everywhere else, with the reason.

**What a context can say** is itself written down as a concept:

``` text
concept Context:
    type Int                 # whole numbers, if nobody says how wide
    type Real                # numbers with a dot
    type Pointer             # a whole number that can hold any address
    type Clong               # what C calls long there
    system: Text             # the operating system, or "bare"
    alignment: Int
    highfirst: Bool
    memory: Int = 0          # bytes for lists; 0 if that is no concern
    constants: Int = 0       # bytes for texts and tables that never change
    growing: Bool = true     # can a list get longer?
    promotion: Bool = true   # does a number become wider where it has to?
    about: Text = "a context"
```

Only `Int` and `Real` are needed to run anything. If `Pointer` is missing, that is a mistake at the line that asks for the size of an address, and nowhere else.

## The ones that come with Lily

| Context | What it says |
|---|---|
| `computer` | nothing. A quantum computer has no bytes and cannot copy a value, so nothing is common to all |
| `digital` on `computer` | has bits: the base library, and all that only computes |
| `system` on `digital` | has an operating system: files, a terminal. `Int` and `Real` have 64 bits |
| `chip` on `digital` | has none, and `Int` and `Real` have 32 |
| `linux`, `macos`, `windows` on `system`; `gpu`, `avr`, `msp430`, `cortex_m` on `chip` | what is different there |

They are files in `compiler/contexts`, and nothing else in Lily lists them.

The one that you run in is called `here`. It is written nowhere: Lily makes it when it starts, and asks the computer which system it is, how long an address is, and in which order bytes lie.

## Libraries

Which libraries there are is said by the context too:

``` text
context digital on computer:
    public use base                      # every file here sees the names of base
    use linear, statistics               # these are ready for a file that says: use linear
```

So `use files` on a GPU is refused, and the message names the contexts that have it. Without `base` only the language itself is left: numbers, `if`, loops and your own functions, and not even `print`.

## Little room

An Arduino has 2048 bytes for everything that changes, and no way to hand out more while a program runs. So `avr` says `memory = 2048` and `growing = false`. Lily refuses what cannot work there as early as it can:

| What | When |
|---|---|
| `add(xs, 1)` where lists cannot grow | while compiling |
| lists whose lengths are written in the program, along the worst way through all calls | while compiling |
| texts and tables that never change, against `constants` | while compiling |
| lists whose length is only known later | while running, at the line that wanted too much |

Only lists are counted. Registers and the depth of calls are not, so leave some room.

## Settings

`promotion` says whether a number becomes wider by itself, as in `n * 1.5`. It is on, and a context can say no:

```
context strict on here:
    extend promotion = false
print(in context strict: div(7, 2))
```

In there, `7 / 2` and `n * 1.5` are refused, with what to write instead. A setting reaches everything that the block calls. Each context has its own copy of every function, so nothing outside notices.

## Opening them while a program runs

With `use contexts`, a program can give Lily a text and have it compiled and run in as many contexts as you like, each with its own definitions. The library says how, in `compiler/library/contexts.lil`. A program in C does the same with `lily_open_in`. Both can hand over the text of a context where a name could stand.

Forty contexts that are open together take about half a megabyte each, since what they have in common is there once.

## Not yet

- A context can load the libraries that came with Lily, and not one of yours.
- The arithmetic of built-in numbers, `Text` and `Array` are made by the compiler, and not by a library.
- No context makes machine code for its device.
- A function cannot be handed from one context to another as a value.

Why contexts are built this way stands in [the design](design.md#contexts-where-code-runs).
