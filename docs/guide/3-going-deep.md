# Guide 3: Going deep

This guide is for you if you know [Guide 2](2-everyday.md) and want the full power: general code, interfaces, laws, matrices, derivatives, C, code that writes code, and how Lily thinks about memory and speed.

## Code that works for every type

Leave the types out, and a function works for everything that fits. To say how the types hang together, use a capital letter for a type you don't know yet:

```
largest(xs: Array[T]) -> T:
    var best = xs[0]
    for x in xs: if x > best: best = x
    best
type Box[T]:
    content: T
    label: Text = "new"
swapped(p: (A, B)) -> (B, A) = (p.second, p.first)
print(largest([3, 9, 4]), largest(["b", "c", "a"]), Box(3), swapped((1, "x")))
```

It shows:

``` text
9 c Box(content: 3, label: new) (x, 1)
```

`T` stands for one type, whichever it is, and it must be the same one everywhere in that definition. Lily makes an exact copy of the function for each type you use it with. So general code costs nothing when it runs, and everything is checked.

## How Lily picks a definition

Every function can have many definitions, in many files. For each call, Lily looks at the types of **all** the values:

1. A definition in your own file that fits comes first.
2. Otherwise, of all the others you can see (files you use, and Lily's library), the one that says most about the types wins. `Array[Int]` says more than `Array[T]`, and that says more than `T`.
3. If two say equally much, nobody could know, so Lily asks you to write `helpers.f(x)` or `base.f(x)`.
4. A package by somebody else cannot quietly replace something of Lily's for types that are not its own. Then Lily asks as well.

If the types are known, all this happens while compiling and costs nothing later. If a value can be several things, such as an item of an `Array[Shape]`, one jump at run time leads to the right definition, however many there are. Lily sees the whole program before it starts, so it always knows every type that is possible.

## Interfaces

A concept says what a type must be able to do. Its name can then stand where a type stands:

```
concept Animal:
    name(a: Animal) -> Text
    sound(a: Animal) -> Text
    speak(a: Animal) = "{name(a)} says {sound(a)}"

type Dog:
    called: Text
name(d: Dog) = d.called
sound(d: Dog) = "woof"
claim Animal[Dog]

type Fish
name(f: Fish) = "the fish"
sound(f: Fish) = "nothing"
speak(f: Fish) = "..."                      # its own, instead of the usual one
claim Animal[Fish]

greet(a: Animal, b: Animal) = "{speak(a)} / {speak(b)}"
zoo: Array[Animal] = [Dog("Rex"), Fish]
print(greet(Dog("Rex"), Fish), for a in zoo: speak(a))
```

It shows:

``` text
Rex says woof / ... [Rex says woof, ...]
```

`greet(a: Animal)` is made once for each type, so it is as fast as if you had written it for a dog. `Array[Animal]` holds a mix. If a concept and its types are in different files, each type writes `extend name(d: Dog) = ...` to add to it.

You can write a type bit by bit. A claim may stand before everything is there, and only a line that needs the missing part is a mistake:

```
concept Shape:
    area(s: Shape) -> Real
    title(s: Shape) -> Text
type Square:
    side: Real
area(s: Square) = s.side * s.side
claim Shape[Square]
print(area(Square(2)))      # fine. title(Square(2)) is still to be written, and Lily says so where you use it
```

`lily check` lists what is still missing.

### Make your type behave like a built-in one

Lily has a small set of functions that everything else is built on. Define the ones that make sense for your type, and the rest follows:

| Define | And this works |
|---|---|
| `extend items(x: Mine) = ...`, which gives a list | `for v in x`, `sum(x)`, `max(x)`, `map`, `filter`, `sort`, `length(x)`, `contains`, and any function that takes a list |
| `extend at(x: Mine, i: Int) = ...` | `x[i]`, `x[last]`. With more places, `x[i, j]` |
| `extend put(x: var Mine, i: Int, v: T)` | `x[i] = v` |
| `extend show(x: Mine) = write("...")` | `print(x)` and `"{x}"` |
| `(a: Mine) < (b: Mine) = ...` | `<`, `>`, `sort`, `max`, `Heap` |
| `(a: Mine) == (b: Mine) = ...` with `extend hash(x: Mine) -> u64` | `==`, and your type as a key |
| `(a: Mine) + (b: Mine) = ...` and `extend zero(x: Mine)` | `a + b`, `sum` of a list of them |
| `(a: Mine) * (b: Mine) = ...` and `extend one(x: Mine)` | `a * b`, `x^k`, `product` |
| `extend convert(as: Type[Mine], x: Int) = ...` | `x + 1`, `x < 0`: a number that is written down becomes one of yours |
| `extend convert(as: Type[Real], x: Mine) = ...` | `Real(x)` |
| `extend read(as: Type[Mine], from: Text) = ...` | `read(Mine, "...")` |
| `extend write(x: Mine, to: File) = ...` | `write(x, File("a.txt"))` |

```
type Ring:
    values: Array[Int]
extend items(r: Ring) = r.values
extend at(r: Ring, i: Int) = r.values[i % length(r.values)]
extend put(r: var Ring, i: Int, v: Int): r.values[i % length(r.values)] = v

var r = Ring([10, 20, 30])
r[4] = 99
print(r[0], r[3], r[4], sum(r), sort(r), for v in r: v + 1)
```

It shows:

``` text
10 10 99 139 [10, 30, 99] [11, 100, 31]
```

`==`, `hash` and `print` work for every type without a word from you, part by part. An order does not: Lily won't guess whether a big circle comes after a small one.

## Laws

A concept can also say which laws must hold. This is for algebra, and for everyone who wants to be sure:

```
concept Monoid[T, *]:
    (a: T) * (b: T) -> T
    unit: T
    for all a, b, c in T: (a * b) * c == a * (b * c)
    for all a in T: a * unit == a

type Mod7:
    value: Int where 0 <= value < 7
(a: Mod7) + (b: Mod7) = Mod7((a.value + b.value) % 7)
claim Monoid[Mod7, +]:                      # here + takes the place of *
    unit = Mod7(0)

total(xs: Array[T]) -> T where Monoid[T, +]:
    var sofar = unit
    for x in xs: sofar += x
    sofar
print(total([Mod7(5), Mod7(4)]))
```

It shows:

``` text
Mod7(value: 2)
```

- `where 0 <= value < 7` is checked whenever a `Mod7` is made, wherever it comes from. So a wrong one cannot exist.
- `lily test` tries every law. Types with few values are tried completely and reported as `always`. Others are tried on 1,000 made-up values and reported as `seems`, which is a good sign but not a proof.
- A program with a claim that a case disproves does not run.
- `total` may use on `T` only what its conditions promise. That is checked where it is written, even if nobody calls it.

A claim can be about many types at once: `claim Monoid[Set[T], +]: unit = Set()`.

## Arrays with any number of dimensions

```
g = [1 2 3; 4 5 6]                          # a space goes to the next column, a ; or a new line to the next row
print(g, size(g), size(g, 1), length(g))
print(g[1, 2], g[0, ..], g[.., 1..2], g[.., [2, 0]], g[g .> 3])
z = zeros(2, 3)
z[0, ..] = [1.0, 2.0, 3.0]                  # as many new values as there are places
z[.., 1] .= 7                               # with a dot: one value for all of them
print(z)
print([g; 7 8 9], [g [0, 0]], g * g', sum(g, dims: 0))
```

It shows:

``` text
[1 2 3
 4 5 6] [2, 3] 3 6
6 [1, 2, 3] [2 3
 5 6] [3 1
 6 4] [4, 5, 6]
[1.0 7.0 3.0
 0.0 7.0 0.0]
[1 2 3
 4 5 6
 7 8 9] [1 2 3 0
 4 5 6 0] [14 32
 32 77] [5 7 9]
```

If you know Julia, you know this already: the way to write them, the names and nearly all rules are Julia's. Two things differ. Places and dimensions count from 0, and a range is `0..2`, or `..` for everything.

**Writing them down.** `[1, 2, 3]` with commas is a list, and `[[1, 2], [3]]` is a list of lists. Spaces and `;` make a grid. Between the brackets there can also be lists and grids, which are put together: `[a b; c d]`, `[xs ys]`. `;;;` starts the next page of a third dimension. A column is `[1; 2;;]`, because `[1; 2]` is a list. Mind the minus: `[1 -2]` has two values, and `[1 - 2]` has one.

**Taking parts.** Each dimension takes a place, a range, a list of places, or a `true` or `false` for every place. A dimension with one place goes away, so `g[0, ..]` is a list. `g[4]` counts through all values, column after column. `findall(g .> 3)` says where, and `g[p]` takes such a place.

**Size.** `size(g)` is `[2, 3]`, `size(g, 1)` is 3, `length(g)` counts all values. `(m, n) = size(g)` gives both a name.

**Along one dimension.** `sum`, `max`, `min`, `product`, `cumsum`, `sort` and `reverse` take `dims`. `sum(g, dims: 0)` adds up each column and keeps the dimension with length 1, so that `g ./ sum(g, dims: 0)` works. `mapslices(f, g, dims: 1)` does it with any function.

`*` between two grids is the matrix product, and `a .* b` goes value by value. With a dot, a length of 1 is stretched, and a list is a column: `g .- [10 20 30]` takes 10 from the first column, `g .- [10, 20]` takes 10 from the first row. `g'` turns rows into columns. The first dimension lies together in memory, as in Julia and MATLAB, so put the first index in the innermost loop.

`build([2, 3, 4], at => at[0] + at[1] * at[2])` makes a grid of any number of dimensions from a function. `use linear` adds `a \ b`, `inv`, `det`, `eigen`, `svd` and more, for every kind of number that can do what they need: reals, complex numbers, exact fractions, or a type of yours. [The library](../library.md#grids) has the whole list.

## Exact derivatives

```
use automatic
f(x) = if x > 0.0: x^3 + sin(x) else: -x
print(derivative(f, 2.0), 3.0 * 4.0 + cos(2.0))
```

It shows:

``` text
11.583853163452858 11.583853163452858
```

No tricks with small steps: `f` runs once with a number type that carries its slope along. It works on your ordinary functions because they are general.

## Worked out beforehand

Any function that only computes can run while the program is being compiled. `@` insists on it:

```
crcstep(c: u32, k: Int) -> u32 = if k == 0: c else: crcstep(if c % 2 == 1: bitxor(div(c, 2), 0xEDB88320) else: div(c, 2), k - 1)
table = for i in 0..<256: crcstep(u32(i), 8)
lookup(i: Int) = table[i]                  # the table becomes a part of the program
print(lookup(1), @crcstep(2, 8))
```

It shows:

``` text
1996959894 3993919788
```

## Code as a value

A formula can be a value: something to look at, take apart, change and put to work.

```
use code
f = quote(x * x * 3 + sin(x))
print(f, count(f), uses(f, "sin"))
twice(c: Code) -> Code = quote($c + $c)
g(x: Real) = @twice(f)
print(g(2.0))
nozeros(c: Code) -> Code = match c:
    Call(name, args, _): if name == "+" and args[1] == Whole(0): args[0] else: c
    else: c
print(rewrite(quote((a + 0) * (b + 0)), nozeros))
```

It shows:

``` text
x * x * 3 + sin(x) 8 true
25.818594853651362
a * b
```

`quote` does not work the formula out, `$` puts something into it, and `@` puts the finished code into the program. So whoever reads a program always sees where code was written by code. `Code` is an ordinary type with nine kinds; `compiler/library/code.lil` is one page.

## Bytes, C and small machines

A type made of numbers can lie in memory exactly as another program needs it:

```
type Header where packed:                   # no gaps between the fields
    kind: u8 where kind < 4
    length: u32 where bigendian            # the high byte first
raw = bytes(Header(1, 258))
print(raw, sizeof(Header), read(Header, raw))
print(read(Header, [u8(9), 0, 0, 0, 1]), read(Header, [u8(1)]))

s = Stream([1, 0, 0, 0, 5, 7])          # bytes, read one thing after another
h = try read(Header, s)
k = try read(u8, s)
print(h, k, rest(s))
```

It shows:

``` text
[1, 0, 0, 1, 2] 5 Header(kind: 1, length: 258)
BadBytes(why: these bytes break a condition of Header) BadBytes(why: a Header takes 5 bytes, and these are more or fewer)
Header(kind: 1, length: 5) 7 []
```

Bytes come from outside, so they may be wrong. Then `read` gives `BadBytes`, a failure like any other.

To use a C library, list the functions you need, as its documentation has them. Then call them like any other function:

```
library m:
    cos(x: Real) -> Real
    frexp(x: Real, power: var i32) -> Real             # var: C may change it
library c:
    labs(x: i64) -> i64
    snprintf(to: var Array[u8], room: u64, format: Text, ...) -> i32

print(m.cos(0), c.labs(-5))
var power: i32 = 0
part = m.frexp(10.0, var power)
print(part, power)
```

It shows:

``` text
1.0 5
0.625 4
```

A C function has one signature, so you write it down once. Every value is then converted to what C wants: `0` became `0.0` here. A number that does not fit stops the program, and a `Real` is never cut to a whole number without a word from you. You can go on with `library m:` further down whenever you need more of it. If the file of the library has another name, say so: `library z("libz.so.1, z, zlib1"):`. A function of yours can decide it too, as in `library z(findz()):`; it is asked once, when the library is first needed.

[Calling C](../calling-c.md) explains it from top to bottom, also how C calls Lily. Nobody can check what C does, so wrap such a function in one of your own that is safe to use.

For exact sizes there are `i2`, `i4`, `i8` to `i64`, `u2`, `u4`, `u8` to `u64`, `f32` and `f64`. C has none with 2 or 4 bits, so those stay inside Lily. A whole number that gets too large stops the program. Where it should start again at 0, as in checksums, use `wrapadd` and `wrapmul`. `bitand`, `bitxor`, `shiftleft` and the others work on all of them.

## Small numbers for machine learning

A network has many weights, and they need few digits. `quantize` keeps real numbers as small whole ones, with one scale for all of them:

```
use packed
weights = quantize(i4, [0.25, -1.75, 1.0])
print(weights, weights.scale, weights.values, dot(weights, [1.0, 2.0, 3.0]))

w = [fixed4(0.5), fixed4(-0.25)]            # a fixed dot instead of a scale: from -1 to just below 1
x = [fixed8(0.75), fixed8(0.5)]
print(dot(w, x), nearest(Fixed4, 3.0))
```

It shows:

``` text
[0.25, -1.75, 1.0] 0.25 [1, -7, 4] -0.25
0.25000 0.875
```

Sixteen `i4` fit into 8 bytes, and 32 `i2`. Arithmetic with `Fixed8`, `Fixed4` and `Fixed2` gives a `Fixed`, which is wide enough to be exact, so only going back to a small one rounds. `examples/network.lil` has a whole network.

## Running a part somewhere else

A GPU and a small chip have other numbers than your computer. With `in context` a part of your program runs as it would there, while the rest stays here:

```
about() = "{context.name}: Int has {8 * sizeof(Int)} bits"
print(about(), in context gpu: about())
```

`context` is the place where this code is running. Ask it for `name`, `system` or anything that is public in its file. After `where` it gives one context a version of its own:

```
dot(a: Array[Real], b: Array[Real]) = sum(for i: a[i] * b[i])
dot(a: Array[Real], b: Array[Real]) where context.name == "gpu" = sum(for i: b[i] * a[i])
print(in context gpu: dot([1.0, 2.0], [3.0, 4.0]))
```

Values are copied there, and the last line comes back. A number that is too long for the other place stops the program there, so nothing is lost silently. For now every context is run by the interpreter on your computer, so you see what a GPU would compute, but not its speed. `examples/contexts.lil` shows more, and [the design](../design.md#contexts-where-code-runs) has the reasons.

A device of your own is a block that says what it stands on and what differs there:

```
context mychip on chip:
    extend type Pointer = u16
    public lanes = 4
print(in context mychip: (sizeof(context.Pointer), context.lanes))
```

What you leave out comes from `chip`. What `chip` calls `open` can be replaced with `extend`, and the rest is settled. The block can also be in a file `mychip.lil` beside your program.

A context can also say how little room there is. An Arduino has 2048 bytes, and lists cannot grow there:

``` text
xs = [1, 2]
in context avr:
    ys = [1, 2]
    add(ys, 3)        # a list cannot get longer in the context 'avr' ...
    zs = fill(0, 3000)    # the lists ... take 12000 bytes, and the context 'avr' has room for 2048
```

In your own context you write `memory = 8192`, `constants = 65536` and `growing = false`, or leave them out if they are no concern.

## Many things at the same time

Put `parallel` in front of a `for` that makes a list, and its passes run on all processors at once:

```
steps(start: Int) -> Int:
    var n = start
    var k = 0
    while n != 1:
        n = if n % 2 == 0: div(n, 2) else: 3 * n + 1
        k += 1
    k
long = parallel for n in 1..3000: steps(n)
print(max(long), sum(long))
```

It shows:

``` text
216 215063
```

The result is the same as without `parallel`. Each pass gives one value, and that is all it can do to the outside: changing a name from around the loop, printing or reading a file there is refused, with the reason. What the passes give is joined afterwards, as `sum` and `max` do here. It pays off when a pass has something to do; for `x + 1` the plain loop is as good.

## Memory, without surprises

- In a list every number has its true size: a million `i8` are a megabyte.
- A list, and a value of a `mutable type`, is shared. A second name costs nothing. `copy` makes one that shares nothing, and is the only thing that copies a list.
- There is no garbage collector. A list goes at once when nobody has it any more. Types that can lead back to themselves are also looked through for circles, now and then.
- `frozen(x)` can be read by everybody and changed by nobody. So can what you wrote with `@`.
- `var` at a call means that the function gives your name another value.
- A value of an ordinary type that holds a list shares that list with its copies.
- A mixed list takes as much room for each item as its largest kind needs. If one kind is huge, put its big part into a list.

Lily is interpreted for now, so a hot loop is many times slower than in C or Julia. What matters for later speed is already decided while compiling: types, which definition is called, and tables worked out beforehand.

## Other people's code

``` text
lily look shapes                     # what it offers, and what it wants to do. Runs nothing
lily trust shapes sha256:2e0c...     # approves exactly this code
```

Packages live in `packages/NAME/NAME.lil`. Nothing in one runs until you have approved its exact content, and it can only compute unless you allow more: `--allow=print`, `terminal`, `files` or `foreign`. [SECURITY.md](../../SECURITY.md) says what this protects you from, and what it does not.

To see what Lily makes of your program, type `lily core file.lil`. That is the language inside the compiler, and you can read it, change it and run it.

## Good to know

- `where` in a function or type is a promise that is checked, not a filter. For the layout in C, `where packed` and its friends describe what must hold in memory.
- A line that hands over `var n` cannot use `n` elsewhere in the same expression.
- A failure is a number and a branch: nothing is allocated or unwound. So `try`, `catch` and `if try` also work on a chip without an operating system.
- `try:` with several lines, `catch SomeFailure(x):` and `finally:` work as you would expect. `finally` always runs when you leave the block, but not when a mistake stops the program.
- `x^k` needs a whole `k`, except for real numbers.
- Dividing whole numbers rounds down. A real number divided by zero gives `inf`.
- If you leave out the result type, Lily works it out, including every way to fail. For others, write it down: they can then see how it can fail.
- A library function can be handed over as a value, such as `map(sqrt, xs)`. So can a field: `map(.age, people)`. So can an operator: `fold(+, xs, 0)`, `sort(>, xs)`, and with a name `add2 = (+)`. Each has a named function too: `plus`, `minus`, `times`, `divide`, `modulo`, `pow`, `same`, `different`, `less`, `atmost`, `more`, `atleast`, `both` for `and`, `anyof` for `or`, `opposite` for `not`, and `within` for `in`. If several files have one of that name, say which: `base.sqrt`.
