# The ladder: the more you understand, the less you write

Every short form in Lily stands for a longer one that you already know, and means exactly the same. So you never have to learn a program twice, and nothing you learned first turns out to be wrong later. Write at the height where you read without effort. Climb when a step has become easy.

`lily help for` or `lily help split` tells you what a word or a function does, with something to try.

## One program at five heights

The sum of the squares of the even numbers in a list. First, as you would tell it to somebody who has never seen a program:

```
xs = [3, 1, 2, 4]
var total = 0
for x in xs:
    if x % 2 == 0:
        total += x^2
print(total)
```

It shows:

``` text
20
```

**A loop is a value.** It is the list of what its passes give, and `sum` adds up a list. So nothing has to change any more:

```
xs = [3, 1, 2, 4]
even = filter(x => x % 2 == 0, xs)
print(sum(for x in even: x^2))
```

**A dot means: for each of them.** So there is no loop left to read:

```
xs = [3, 1, 2, 4]
even = filter(x => x % 2 == 0, xs)
print(sum(even .^ 2))
```

**A list of answers picks places.** A question about the whole list takes the place of `filter`:

```
xs = [3, 1, 2, 4]
even = xs[xs .% 2 .== 0]
print(sum(even .^ 2))
```

**A name is only worth its line if it says something new:**

```
xs = [3, 1, 2, 4]
print(sum(xs[xs .% 2 .== 0] .^ 2))
```

All five show 20. The first takes five lines, and five things to keep in mind: a total, a loop, its `x`, a question, and what happens to the total. The last is one line and three steps: pick, square, add up. Whether it is also the *best* depends on who reads it: the one before has a name in it, and a name is often worth more than a line.

## The steps

| The long way | The short way | What there is to understand |
|---|---|---|
| `n = n + 1` | `n += 1` | what changes is named once |
| `f(x: Int) -> Int:` and `return x * 2` | `f(x: Int) -> Int = x * 2` | a function can be one expression, as in mathematics |
| `f(x: Int) -> Int = x * 2` | `f(x) = 2 * x` | without types, it works for everything that can be doubled |
| `if x > 0: return true` `else: return false` | `return x > 0` | a question is a value |
| `if ok == true` | `if ok` | so is its answer |
| `for i in 0..<length(xs)` with `xs[i]` | `for x in xs` | a loop goes through the things, not through their places |
| the same, but `i` is needed too | `for (i, x) in enumerate(xs)` | things can come in pairs |
| a loop with `total += x` | `sum(xs)` | common loops have names |
| a loop with `if x > 3: n += 1` | `count(xs .> 3)` | the same |
| a loop that stops with `return true` | `any(x => x > 3, xs)`, `all(...)` | the same |
| a loop with `add(ys, x * 2)` | `ys = for x in xs: x * 2` | a loop is a value |
| `for x in xs: sqrt(x)` | `sqrt.(xs)` | a dot means: for each of them |
| `for x in xs: x * 2 + 1` | `xs .* 2 .+ 1` | with operators too |
| `x => double(x)` | `double` | a function is a value |
| `(a, b) => a + b` | `+` | an operator is a function |
| `p => p.age` | `.age` | asking for a field is a function |
| `t = a`, `a = b`, `b = t` | `(a, b) = (b, a)` | several things can move at once |
| `length(sort(xs))` | `xs \|> sort \|> length` | the same, in the order in which it happens |
| a loop over rows and columns | `a * b`, `a'`, `sum(g, dims: 0)` | a grid is one thing |
| the same function for `Circle` and for `Box` | `larger(a, b) = area(a) > area(b)` | what a type can *do* matters, not what it is |

Once all of this is easy, [the short form](short-form.md) can also leave out letters and spaces.

## The short forms work for your own types too

Many short forms are only another way to call a function. Whoever gives a type that function gets the short form with it, and everything in the library that is built on it:

| You write | Lily calls | so a type of yours needs |
|---|---|---|
| `for x in d` | `items(d)` | `extend items(d: Deck) = ...` |
| `x in d` | `contains(d, x)` | `items` is enough |
| `d[i]` | `at(d, i)` | `extend at(d: Deck, i: Int) = ...` |
| `d[i] = x` | `put(d, i, x)` | `extend put(d: var Deck, i: Int, x: Int): ...` |
| `a + b` | the `+` for these types | `(a: Deck) + (b: Deck) = ...` |
| `a < b`, `sort` | `before(a, b)` | `(a: Deck) < (b: Deck) = ...` |
| `"{d}"`, `print(d)` | `show(d)` | `extend show(d: Deck) = write(...)` |

One line makes a deck of cards something to go through, and `sum`, `max` and `in` come along:

```
type Deck:
    cards: Array[Int]
extend items(d: Deck) = d.cards
(a: Deck) + (b: Deck) = Deck(join(a.cards, b.cards))

d = Deck([3, 1]) + Deck([2])
for card in d: print(card)
print(sum(d), max(d), 2 in d)
```

It shows:

``` text
3
1
2
6 3 true
```

[Guide 3](guide/3-going-deep.md#make-your-type-behave-like-a-built-in-one) has the whole list.

## When not to climb

- **When it is no longer one thought.** A person can hold about four things in mind at once. A line with more than that is read in pieces, and then a name for each piece is faster.
- **When others read it** who are not there yet. The long way is never wrong, and it is as fast: a dot becomes the same loop that you would have written.
- **When it is only fewer letters.** `s` for `salary` saves typing and costs reading. Lily's short forms leave out *steps*, never meaning.

Why it is built this way, and what research says about it, stands in [the design](design.md#as-much-as-a-person-can-take-in).
