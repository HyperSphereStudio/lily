# Guide 2: Everyday Lily

This guide is for you if you know what a loop and a function are, from [Guide 1](1-first-steps.md) or from another language. It covers what you need to write useful programs. Every example runs as it stands.

| If you come from Python | In Lily |
|---|---|
| `def f(x): return x + 1` | `f(x) = x + 1` |
| `x = 5; x = 6` | `var x = 5`, then `x = 6` |
| `f"{a} and {b}"` | `"{a} and {b}"` |
| `[x * 2 for x in xs]` | `for x in xs: x * 2` |
| `xs[1:3]` | `xs[1..<3]` |
| `len(xs)`, `xs.append(5)` | `length(xs)`, `add(xs, 5)` |
| `class` with methods | `type` with functions beside it |
| `raise`, `except` | a failure is given back; ask with `if try`, or deal with it with `catch` |
| `int("42")` | `read(Int, "42")` |

## Functions

Short ones take one line. Longer ones use a colon, and the last line is the result:

```
area(w, h) = w * h
describe(w: Real, h: Real) -> Text:
    a = area(w, h)
    if a > 100.0: "large" else: "small"
print(area(3, 4), describe(20.0, 30.0))
```

It shows:

``` text
12 large
```

You may say which types go in and come out, or leave it to Lily. Without types, `area` works for everything that can be multiplied. The usual types are `Int` (whole numbers), `Real` (numbers with a dot), `Bool` (`true` or `false`) and `Text`.

Functions are values. You can hand one to another function, and write a small one on the spot with `=>`:

```
numbers = [5, 12, 8, 20]
print(filter(n => n > 7, numbers))
print(map(n => n * n, numbers))
print(sortby(n => -n, numbers))
```

It shows:

``` text
[12, 8, 20]
[25, 144, 64, 400]
[20, 12, 8, 5]
```

`x |> f` means `f(x)`, which reads well when there are several steps: `numbers |> sort |> print`.

## Lists and loops

```
numbers = [5, 12, 8, 20]
doubled = for n in numbers: 2 * n
print(doubled, sum(for n in numbers: n * n))
print(numbers[0], numbers[last], numbers[1..], numbers[..1], numbers[1..<3])
for (i, n) in enumerate(numbers):
    if n == 8: continue
    print("{i}: {n}")
```

It shows:

``` text
[10, 24, 16, 40] 633
5 20 [12, 8, 20] [5, 12] [12, 8]
0: 5
1: 12
3: 20
```

- A `for` that is used as a value makes a list. It is the only kind of loop there is.
- `1..3` includes the 3, and `1..<3` does not. In brackets, a range takes a part of a list or a text, as a copy.
- `0..10 by 2` takes bigger steps, and `10..0 by -1` counts down. `5..1` alone would be empty, so Lily tells you. Real numbers need a step: `0.0..1.0 by 0.1`. If you know how many values you want instead, write `spaced(0.0, 1.0, 11)`.
- Several places at once: `xs[[3, 0]]` takes those two, and `xs[xs .> 9]` what is above 9. In a list marked `var` they can get new values: `xs[1..2] = [5, 6]`, or `xs[1..2] .= 0` for one value everywhere.
- `first(xs)` and `last(xs)` also work for what has no positions, such as a set.
- Inside of `[...]`, `first` and `last` are the first and the last place: `xs[last - 1]`, `xs[0..last by 2]`, `xs[last..0 by -1]`, and `g[last, 0]` in a grid.
- A range can have a name: `r = 0..20 by 5`. It never becomes a list, however long it is, but goes wherever a list does: `sum(r)`, `r[2]`, `10 in r`, `xs[r]`, `map(f, r)`. `items(r)` makes the list.
- `break` leaves a loop, and `continue` goes on with the next one.

### A dot works on every value

Put a dot in front of an operator, or between a function and its `(`, and it works value by value:

```
prices = [2.5, 4.0, 10.0]
print(prices .* 1.2 .+ 1, prices .> 3, round.(prices .* 0.333, digits: 1))
print([1, 2, 3] .+ [10, 20, 30], max.([1, 5], [3, 2]))
```

It shows:

``` text
[4.0, 5.8, 13.0] [false, true, true] [0.8, 1.3, 3.3]
[11, 22, 33] [3, 5]
```

Any function can do this, also your own. The lists have to be equally long, and a single value is used for all of them. However long the expression is, it becomes one loop, so it is as fast as if you had written the loop yourself.

A list is shared. A second name for it means the same list, and a function that you hand it to can change it. If you want another one that starts the same, make a `copy`:

```
scores = [3, 1, 2]
other = copy(scores)
add(scores, 9)
scores[0] = 100

raiseall(xs: Array[Int], by: Int):
    for i in eachindex(xs): xs[i] += by
raiseall(other, 10)
print(scores, other)
```

It shows:

``` text
[100, 1, 2, 9] [13, 11, 12]
```

`raiseall` changed `other`, and `scores` is a list of its own. Without `copy`, both names would show the same. To hand out a list that nobody may change, hand out `frozen(scores)`.

`var` is about names, not about lists. `scores[0] = 100` changes the list, and `scores` still means that list. `scores = [1]` would give the *name* another list, and for that it has to be a `var`.

## Dictionaries and sets

A dictionary finds what belongs to a key:

```
var ages = dict([("ann", 31), ("bob", 25)])
ages["cleo"] = 40
ages["ann"] += 1
print(ages["ann"], "bob" in ages, get(ages, "zed", 0))
for (name, age) in ages: print(name, age)

seen = set([3, 1, 3])
add(seen, 4)
print(seen, 3 in seen)
```

It shows:

``` text
32 true 0
ann 32
bob 25
cleo 40
{3, 1, 4} true
```

The keys stay in the order in which they came. `ages["zed"]` would stop the program, because nothing is there. `get` lets you say what to use instead.

Start with an empty one by saying what goes in: `var ages = Dict[Text, Int]()`.

## Your own types

A type keeps together what belongs together:

```
type Point:
    x: Real
    y: Real
length(p: Point) = sqrt(p.x^2 + p.y^2)
(a: Point) + (b: Point) = Point(a.x + b.x, a.y + b.y)

p = Point(3, 4)
print(p, length(p), p + Point(1, 1))
```

It shows:

``` text
Point(x: 3.0, y: 4.0) 5.0 Point(x: 4.0, y: 5.0)
```

Types hold data. What can be done with them are ordinary functions: write `length(p)`, never `p.length()`.

Something that can be one of several kinds is a choice. `match` looks at which one it is:

```
type Payment = Cash or Card(number: Text) or Transfer(bank: Text, days: Int)

explain(p: Payment) = match p:
    Cash: "paid in cash"
    Card(number): "card ending in {number[last - 3..]}"
    Transfer(_, days): "arrives in {days} days"

for p in [Cash, Card("12345678"), Transfer("Home Bank", 2)]: print(explain(p))
```

It shows:

``` text
paid in cash
card ending in 5678
arrives in 2 days
```

Every kind needs its line, so Lily tells you if you forget one. `_` is for a part you don't need.

A `type` is a value, like a number: after `q = p`, each has its own. If a change should be seen by everybody who has it, as with a list, say so once, at the type:

```
mutable type Account:
    owner: Text
    balance: Int
pay(a: Account, amount: Int): a.balance += amount

mine = Account("Ann", 10)
same = mine
pay(same, 5)
print(mine.balance)
```

It shows:

``` text
15
```

## When something can go wrong

Some things can fail: a file may be missing, a text may not be a number. In Lily a failure is an ordinary result, and a function says so with `or`. `Int?` means "an `Int`, or `none`", and is short for `Int or none`.

```
type TooYoung:
    age: Int
checkin(answer: Text) -> Text or TooYoung:
    age = read(Int, answer) catch return "'{answer}' is not a number"
    if age < 18: return TooYoung(age)
    "welcome"

print(checkin("35") catch "no")
print(checkin("abc") catch "no")
print(checkin("12") catch TooYoung(age): "come back in {18 - age} years")
```

It shows:

``` text
welcome
'abc' is not a number
come back in 6 years
```

Often you only want to go on if it worked. Then ask with `if try`. The result gets the name after `var`, and that name exists only where there is a result:

```
addup(a: Text, b: Text) -> Text:
    if try read(Int, a, var x) and try read(Int, b, var y): "{a} + {b} = {x + y}"
    else: "I can't add '{a}' and '{b}'"

print(addup("3", "4"))
print(addup("3", "four"))
```

It shows:

``` text
3 + 4 = 7
I can't add '3' and 'four'
```

This works with every function that can fail, yours included, without writing anything extra for it. `while try next(..., var x):` goes on for as long as there is a result.

So there are four things you can do with something that may fail:

| You write | What happens |
|---|---|
| `if try f(x, var y): ...` | go on with the result `y`, if there is one; otherwise the `else` |
| `f(x) catch 0` | use this value instead |
| `f(x) catch return ...` | leave the function; `catch continue` goes on with the next one in a loop |
| `try f(x)` | let whoever called you deal with it |

You cannot forget: a program that ignores a failure does not run.

A plain mistake in the program is something else. Asking for place 10 of a list with 3 things stops the program, with the line and the reason.

## Text

```
line = "  Ada Lovelace, 1815 "
parts = split(trim(line), ", ")
print(parts, length(parts[0]), parts[0][0..<3])
print(replace("2-3-5", "-", "+"), join(["a", "b"], " and "), contains("lily", "il"))
print(round(3.14159, digits: 2), "{1.0 / 3.0}")
```

It shows:

``` text
[Ada Lovelace, 1815] 12 Ada
2+3+5 a and b true
3.14 0.3333333333333333
```

`round(x, digits: 2)` gives the closest number with two digits after the dot. Zeros at the end are not shown: 2.5 stays `2.5`.

## Reading things: one word for all

`read` always works the same way: first **what you want**, then **where it comes from**.

```
print(read(Int, "42"), read(Real, "2.5"), read(Int, "x"))
```

It shows:

``` text
42 2.5 none
```

It works for files too. This program makes a file and reads it again:

```
use files
notes = File("notes.txt")
try write("buy milk\ncall Zoë\n", notes)
try add(notes, "sleep\n")
for line in lines(try read(Text, notes)): print("- {line}")
print(exists(notes), contents(Folder(".")) catch [])
try remove(notes)
```

`use files` brings in a part of Lily's library. [The library](../library.md) lists everything that is ready for you: statistics, matrices, random numbers, colours in the terminal and much more.

Your own types can join in, so that `read` works for them like for everything else:

```
type Player:
    name: Text
    points: Int
type BadLine:
    line: Text
extend read(as: Type[Player], from: Text) -> Player or BadLine:
    parts = split(from, ";")
    if length(parts) != 2: return BadLine(from)
    points = read(Int, parts[1]) catch return BadLine(from)
    Player(parts[0], points)

print(read(Player, "ann;12"), read(Player, "oops"))
```

It shows:

``` text
Player(name: ann, points: 12) BadLine(line: oops)
```

`extend` means: add another definition to a function that already exists.

## One function, many definitions

This is the heart of Lily. A function can have several definitions, and the types of the values decide which one is used:

```
type Cat
type Dog
meets(a: Cat, b: Cat) = "they stare"
meets(a: Dog, b: Cat) = "the cat runs"
meets(a: Cat, b: Dog) = "the cat hisses"
meets(a, b) = "nothing special"
print(meets(Cat, Cat), meets(Dog, Cat), meets(Dog, Dog), meets(1, 2))
```

It shows:

``` text
they stare the cat runs nothing special nothing special
```

The one that says most about the types wins. Only if two say equally much does Lily ask you which you meant.

## Things that can do the same

Often you don't care what something *is*, only what it *can do*. Write that down as a **concept**:

```
concept Shape:
    area(s: Shape) -> Real
    describe(s: Shape) -> Text = "it covers {round(area(s), digits: 1)}"

type Circle:
    r: Real
type Box:
    w: Real
    h: Real
area(c: Circle) = pi * c.r^2
area(b: Box) = b.w * b.h
claim Shape[Circle]
claim Shape[Box]

things: Array[Shape] = [Circle(1), Box(2, 3)]
for t in things: print(describe(t))
print(round(sum(for t in things: area(t)), digits: 2))
```

It shows:

``` text
it covers 3.1
it covers 6.0
9.14
```

- The concept says: every `Shape` has an `area`. In return it gets `describe` for free.
- `claim Shape[Circle]` says that a circle is one. If it had no `area`, Lily would tell you.
- `Shape` then works like a type: for what a function takes, and for lists with a mix in them.

Adding a triangle later means writing the type, its `area` and its `claim`. Nothing else changes.

## Several files

Put functions in `helpers.lil` and mark what others may use with `public`:

``` text
public double(x) = 2 * x
```

In the program beside it, write `use helpers`, and `double(4)` works. If two files have a function of the same name, the types decide, as always. `helpers.double(4)` says it outright.

## Tests

```
double(x) = 2 * x
testdouble():
    check(double(4) == 8)
    check(double(-1) == -2, "negative numbers work too")
print("run me with: lily test")
```

`lily test file.lil` runs every function whose name begins with `test`. `lily check file.lil` looks for mistakes without running anything.

## Shorter, now that you know it

These mean the same, line by line. Cover the right side and say what it will be:

| The long way | The short way |
|---|---|
| `for x in xs: sqrt(x)` | `sqrt.(xs)` |
| `map(p => p.age, people)` | `map(.age, people)` |
| a loop with `if x > 3: n += 1` | `n = count(xs .> 3)` |
| `t = a`, `a = b`, `b = t` | `(a, b) = (b, a)` |
| `print(length(sort(xs)))` | `xs \|> sort \|> length \|> print` |

`lily shorter file.lil` finds such places in what you wrote, and [the ladder](../ladder.md) explains each step.

## What next

[The library](../library.md) shows what is ready to use. [Guide 3](3-going-deep.md) is for when you want more: general code, laws, matrices, calling C, and code that writes code.
