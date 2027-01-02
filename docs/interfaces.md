# Interfaces

Most of what looks like syntax in Lily is a function call in a nicer coat. `for x in d` asks `items(d)`, `d[i]` asks `at(d, i)`, and `print(d)` asks `show(d)`. So if you define that function for a type of yours, the syntax works for it, and with it everything in the library that is built on it.

This page has one section for each such group of functions: what you write, what Lily makes of it, and what you define. You never need all of them. Take what makes sense for your type.

| You define | and get | |
|---|---|---|
| `items` | `for x in d`, `x in d`, `sum(d)`, `sort(d)`, `map(f, d)` | [going through](#going-through) |
| `at`, `put`, `length` | `d[i]`, `d[i] = x`, `d[i] += x`, `d[1..3]`, `d[last]` | [places](#places) |
| `+`, `-`, `*`, `zero`, `one` | `a + b`, `a += b`, `sum`, `a^3`, `a .+ b` | [arithmetic](#arithmetic) |
| `<`, `==`, `hash` | `a > b`, `max`, `sort`, keys of a dictionary | [order and equality](#order-and-equality) |
| `show` | `print(d)`, `"{d}"` | [showing](#showing) |
| `convert` | `a + 1`, `Real(a)` | [numbers](#numbers) |
| `read`, `write` | `read(Player, text)`, `write(p, file)` | [reading and writing](#reading-and-writing) |

Two things are the same everywhere. `extend` means: this is one more definition of a function that is there already. And the type after the name of a value, as in `d: Deck`, says for which type it is. It is the only type these definitions need.

## Going through

| You write | Lily makes of it |
|---|---|
| `for x in d: print(x)` | `xs = items(d)`, then `for i in 0..<length(xs): print(xs[i])` |
| `ys = for x in d: x + 1` | an empty list, and `add(ys, x + 1)` in each pass |
| `for (i, x) in enumerate(d): ...` | the same loop, with `i` counting from 0 |
| `x in d` | `contains(d, x)` |

**Define** `items`, which gives a list.

```
type Deck:
    cards: Array[Int]
extend items(d: Deck) = d.cards

d = Deck([3, 1, 2])
for card in d: print(card)
print(2 in d, length(d), sum(d), max(d), sort(d), first(d), filter(c => c > 1, d))
```

It shows:

``` text
3
1
2
true 3 6 3 [1, 2, 3] 3 [3, 2]
```

Every function that takes a list now takes a deck. If you can answer one of them faster than by going through everything, say so with a definition of your own, such as `extend length(d: Deck) = 52`.

## Places

| You write | Lily makes of it |
|---|---|
| `r[i]` | `at(r, i)` |
| `r[i, j]` | `at(r, i, j)` |
| `r[i] = x` | `put(r, i, x)` |
| `r[i] += x` | `put(r, i, at(r, i) + x)`, and `i` is worked out once |
| `r[last]` | `at(r, length(r) - 1)` |
| `r[1..3]` | `for i in 1..3: at(r, i)`, which is a list |

**Define** `at`. If places can get new values, also `put`. For `last`, either `length` or `items`.

```
mutable type Ring:
    values: Array[Int]
extend length(r: Ring) = length(r.values)
extend at(r: Ring, i) = r.values[i % length(r)]
extend put(r: Ring, i, x): r.values[i % length(r)] = x

r = Ring([10, 20, 30])
r[4] = 99
r[0] += 1
print(r[3], r[4], r[last], r[2..4])
```

It shows:

``` text
11 99 30 [30, 11, 99]
```

A place need not be a number. A dictionary has names there, and `at(t: Table, row, column)` takes two.

`mutable` is there because `put` changes the ring for everybody who has it. An ordinary type is a value, and then the function says `var` and changes the value of the caller: `extend put(r: var Ring, i, x)`.

## Arithmetic

| You write | Lily makes of it |
|---|---|
| `a += b` | `a = a + b` |
| `a .+ b` | `for i in eachindex(a): a[i] + b[i]` |
| `f.(xs)` | `for x in xs: f(x)` |
| `xs .* 2 .+ 1` | one loop: `for x in xs: x * 2 + 1` |
| `a^3` | `a * a * a` |
| `sum(xs)` | `zero(x)` to begin with, then `+` |
| `fold(+, xs, start)` | `fold((a, b) => a + b, xs, start)` |

**Define** the operators that make sense, written as you would use them. `zero` is needed for `sum`, and `one` for `product` and `a^0`. They get a value, so that they can answer with one of the same kind.

```
type Vector:
    x: Real
    y: Real
(a: Vector) + (b: Vector) = Vector(a.x + b.x, a.y + b.y)
(a: Vector) * (k: Real) = Vector(a.x * k, a.y * k)
-(a: Vector) = Vector(-a.x, -a.y)
extend zero(a: Vector) = Vector(0, 0)

v = Vector(1, 2)
var w = v + v
w += v
print(w, -v, v * 0.5, sum([v, v, w]), [v, w] .+ [w, w])
```

It shows:

``` text
Vector(x: 3.0, y: 6.0) Vector(x: -1.0, y: -2.0) Vector(x: 0.5, y: 1.0) Vector(x: 5.0, y: 10.0) [Vector(x: 4.0, y: 8.0), Vector(x: 6.0, y: 12.0)]
```

You never define an operator with a dot. What it means for one value is enough.

## Order and equality

| You write | Lily makes of it |
|---|---|
| `a < b`, and `a > b`, `a <= b`, `a >= b` | `before(a, b)`, turned around where needed |
| `a == b`, and `a != b` | `same(a, b)` |
| `ages[key]`, `set(xs)`, `unique(xs)` | `hash(key)`, then `same` |
| `u == none` | is there nothing? This one works without any definition |

**Define** `<` if there is an order. There is none until you do, because Lily won't guess whether a big circle comes after a small one. Equality is there from the start, part by part. If yours differs, define `==`, and `hash` along with it: what is equal needs the same hash.

```
type Card:
    rank: Int
    suit: Text
(a: Card) < (b: Card) = a.rank < b.rank

cards = [Card(9, "hearts"), Card(4, "spades")]
print(max(cards), sort(cards)[0].suit, Card(4, "spades") == cards[1])
```

It shows:

``` text
Card(rank: 9, suit: hearts) spades true
```

## Showing

| You write | Lily makes of it |
|---|---|
| `print(a, b)` | `show(a)`, a space, `show(b)`, and a new line |
| `"{a} and {b}"` | the text that `show(a)` writes, then ` and `, then that of `show(b)` |

**Define** `show`, which writes with `write`. Without it, every type shows its name and its parts.

```
type Money:
    cents: Int
extend show(m: Money) = write("{m.cents / 100} euro")
print(Money(250), [Money(100), Money(50)], "for {Money(995)}")
```

It shows:

``` text
2.5 euro [1.0 euro, 0.5 euro] for 9.95 euro
```

## Numbers

| You write | Lily makes of it |
|---|---|
| `m + 1`, where there is no such `+` | `m + convert(Money, 1)` |
| `Real(m)` | `convert(Real, m)` |

**Define** `convert`. First comes what it should become, then what there is. `Type[Money]` is how Lily writes "the type `Money` itself, and not a value of it".

```
type Money:
    cents: Int
(a: Money) + (b: Money) = Money(a.cents + b.cents)
(a: Money) < (b: Money) = a.cents < b.cents
extend convert(as: Type[Money], euros: Int) = Money(100 * euros)
extend convert(as: Type[Real], m: Money) = m.cents / 100

price = Money(250)
print(price + 1, price < 3, Real(price))
```

It shows:

``` text
Money(cents: 350) true 2.5
```

## Reading and writing

`read` takes what you want, and then where it comes from. `write` takes what there is, and then where it goes.

**Define** `read` for your type, and say with `or` what you give back if it does not work.

```
type Player:
    name: Text
    points: Int
extend read(as: Type[Player], from: Text) -> Player?:
    parts = split(from, ";")
    if length(parts) != 2: return none
    Player(parts[0], try read(Int, parts[1]))

print(read(Player, "ann;12"), read(Player, "oops"))
if try read(Player, "bob;7", var p): print(p.name)
```

It shows:

``` text
Player(name: ann, points: 12) none
bob
```

`extend write(p: Player, to: File) = ...` is the other direction.

## Short forms that need nothing from you

These work for every type:

| You write | Lily makes of it |
|---|---|
| `xs \|> sort \|> print` | `print(sort(xs))` |
| `map(.age, people)` | `map(p => p.age, people)` |
| `map(double, xs)` | `map(x => double(x), xs)` |
| `(a, b) = (b, a)` | `old = a`, then `a = b`, then `b = old` |
| `(name, age) = person` | `name = person[0]`, `age = person[1]` |
| `f(x) = x + 1` | `f(x):` with `x + 1` on a line of its own |
| `Int?` | `Int or none` |
| `f(x) catch 0` | `if try f(x, var y): y else: 0` |
| `round(x, digits: 2)` | `round(x, 2)` |
| `a < b < c` | `a < b and b < c`, and `b` is worked out once |

## An interface of your own

The functions above belong to Lily. For your own, write down what a type must be able to do, as a **concept**. Then its name works like a type:

```
concept Shape:
    area(s: Shape) -> Real                                # every shape has to have this
    describe(s: Shape) = "it covers {round(area(s), digits: 1)}"    # and gets this

type Circle:
    r: Real
type Box:
    w: Real
    h: Real
area(c: Circle) = pi * c.r^2
area(b: Box) = b.w * b.h
claim Shape[Circle]
claim Shape[Box]

larger(a, b) = area(a) > area(b)
shapes: Array[Shape] = [Circle(1), Box(2, 3)]
for s in shapes: print(describe(s))
print(larger(shapes[0], shapes[1]))
```

It shows:

``` text
it covers 3.1
it covers 6.0
false
```

`larger` says no types, and needs no concept: it works for everything that has an `area`. A concept is worth its lines when a list holds different things, when others should add types of their own, or when you want Lily to tell you what is still missing. [Guide 3](guide/3-going-deep.md#laws) goes on from here, with laws that a type has to keep.
