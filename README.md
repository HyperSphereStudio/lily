# Lily

<img src="assets/lily-256.png" alt="A pink lily with circuit lines on its petals" width="128">

Lily is a general-purpose programming language that reads like plain language and refuses to hide anything. It is meant to grow from a first program to numerical science to firmware, without changing its rules on the way.

**The more you understand, the less you write.** Lily carries as much meaning per line as a person can take in, stays exact, and can be used from the first hour. Types are left out wherever Lily can find them out. Each short form stands for a longer one, and means exactly the same:

``` text
var total = 0                             # everybody can write this on the first day
for x in xs:
    total += x^2

total = sum(for x in xs: x^2)             # a loop is a value
total = sum(xs .^ 2)                      # a dot means: for each of them
```

``` text
type Circle:
    radius: Real
type Box:
    width: Real
    height: Real

area(c: Circle) = pi * c.radius^2         # the type says which definition this is
area(b: Box) = b.width * b.height

larger(a, b) = area(a) > area(b)          # works for everything that has an area

print(larger(Circle(1), Box(2, 2)))       # false
if try read(Int, "42", var n): print(n)   # a failure is an ordinary value, and nobody can forget it
```

> **This is version 0.1.0.** The language is complete as the guides describe it, has a standard library and is heavily tested. It is interpreted, so heavy calculations are slow, and details may still change before 1.0. [What works and what is missing](docs/roadmap.md) is written down without decoration, and [CHANGELOG.md](CHANGELOG.md) says what is new.

## What makes it different

- **Little to learn.** Types hold data, functions do the work, and the types of *all* values choose which function runs. There are no classes, no inheritance, no exceptions and no macros with a language of their own.
- **No garbage collector.** A list goes at the moment when nobody has it any more. You never free anything by hand either. A type says itself whether its values are shared or copied.
- **Mistakes are caught, and explained.** Overflow, a wrong index or an ignored failure never passes in silence. Messages name your line and show what to write.
- **Claims are tested.** A type can claim to obey the laws of algebra. If a counterexample is found, the program does not run.
- **Strangers' code has no powers** until you have approved its exact content and what it may do.

## Try it

You need a C compiler and `make`. Nothing else.

``` text
cd compiler
make
./lily                                  # a conversation: type 2 + 2
./lily run ../examples/hello.lil
```

It builds on Linux and is written for macOS and Windows too. `make lily.exe` makes the Windows program with mingw.

Much of Lily was drawn from other languages, above all from [Julia](https://julialang.org): how definitions are chosen, working value by value, and matrices. [The design](docs/design.md#where-the-ideas-come-from) says what came from where.

## Where to go from here

| You want to | Read |
|---|---|
| learn Lily, having never programmed | [Guide 1: first steps](docs/guide/1-first-steps.md) |
| learn Lily, knowing another language | [Guide 2: everyday Lily](docs/guide/2-everyday.md) |
| use its full power | [Guide 3: going deep](docs/guide/3-going-deep.md) |
| make your own types work with `for`, `+`, `print` and the rest | [interfaces](docs/interfaces.md) |
| write for a GPU or a chip | [contexts](docs/contexts.md) |
| fit even more on a screen, once you know Lily well | [the short form](docs/short-form.md) |
| look something up | [the cheat sheet](docs/cheat-sheet.md), [the library](docs/library.md), [the operating system](docs/os.md), [calling C](docs/calling-c.md) |
| know **why** it is the way it is | [the design](docs/design.md) |
| know what comes next | [state and roadmap](docs/roadmap.md) |
| know what it protects you from | [security](SECURITY.md) |
| work on Lily itself | [contributing](CONTRIBUTING.md), then [the compiler](compiler/README.md) |

## What is in here

| Folder | Content |
|---|---|
| `compiler` | Lily: the core and its modules in C, the command line and the standard library in Lily, and the tests |
| `docs` | the guides, references and the design |
| `examples` | small programs that run, each with its output |
| `grammar` | the whole grammar of Lily in one readable file, [`Lily.g4`](grammar/Lily.g4) |
| `prover` | proves functions marked `proven`. Written in Python |
| `assets` | the icon, and what Windows needs to know about the program |

## License

[MIT](LICENSE). Use it, change it and pass it on, also in commercial work, as long as the license text stays with it.
