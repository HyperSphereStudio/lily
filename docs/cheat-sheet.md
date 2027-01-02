# Lily on a card

Here is most of the language, to look things up. To learn it, take the guide that fits you:

| Guide | For you, if | What you can do afterwards |
|---|---|---|
| [1. First steps](guide/1-first-steps.md) | you have never programmed | write small programs of your own |
| [2. Everyday Lily](guide/2-everyday.md) | you know what a loop and a function are | write useful programs: your own types, files, failures, tests |
| [3. Going deep](guide/3-going-deep.md) | you want the full power | general code, interfaces, laws, matrices, derivatives, C, code that writes code |

```
x = 5                                  # a name, fixed for good
var total = 0                          # this one may change
total += x
print(7 / 2, div(7, 2), 7 % 2, x * 1.5)  # 3.5 3 1 7.5
half: Real = 0.5                       # you can say the type: Int Real Bool Text Array[Int] (Int, Text) Int?
print("total is {total}, half is {half}")

double(x) = 2 * x                      # a function; after = one expression
area(w, h):                            # after : several steps, and the last value is the result
    a = w * h
    a

if x > 3 and x < 9: print("mid")
else if x == 9: print("nine")
else: print("other")
sizeword = if x > 3: "big" else: "small"

for i in 1..3: print(i)                # 1 2 3.    0..<3 is 0 1 2
for i in 10..0 by -5: print(i)        # 10 5 0
for x in 0.0..1.0 by 0.25: print(x)
while total < 20: total += 5
squares = for i in 0..<5: i * i        # as a value, a loop makes a list
odd = abs.(squares .* 2 .- 9)          # a dot: value by value, all in one loop

xs = [3, 1, 2]
add(xs, 9)
ys = xs                                # the same list under another name. copy(xs) is one of its own
xs[0] = 7
print(xs[0], xs[last], xs[last - 1], xs[1..], xs[last..0 by -1], length(xs), sum(xs), sort(xs), filter(n => n > 2, xs))
g = [1 2; 3 4]                         # a matrix: a space for the next column, ; for the next row
print(g[0, 1], g[0, ..], g[.., 1], size(g), g * g, g .* g, g', [g; 5 6], sum(g, dims: 0))
ages = dict([("ann", 31), ("bob", 25)])
print(ages["ann"], "bob" in ages, 3 in set([1, 3]))

mutable type Account:                  # shared, as a list is: whoever has it sees its changes
    balance: Int
type Point:                            # a value: every name has its own
    x: Real
    y: Real
type Figure = Circle(r: Real) or Box(w: Real, h: Real) or Dot
area(f) = match f:
    Circle(r): pi * r^2
    Box(w, h): w * h
    Dot: 0.0
(a: Point) + (b: Point) = Point(a.x + b.x, a.y + b.y)
print(Point(1, 2) + Point(3, 4), area(Box(2, 3)))

n = read(Int, "42") catch 0            # what may fail says so: use this instead, or catch return ..., or try
if try read(Int, "7", var k): print(k)  # or ask first. k exists only if it worked
bump(c: var Int): c += 1               # var: the caller's name gets another value, and the call shows it
bump(var total)

concept Named:                         # what a type must be able to do. Its name then works like a type
    name(x: Named) -> Text             # a type stands where it decides which definition is meant
type Cat
name(c: Cat) = "cat"
claim Named[Cat]
greet(x) = "hello, {name(x)}"
print(greet(Cat), total, n, odd[first])
```

| When you want to | Write |
|---|---|
| run a program | `lily run hello.lil`, and with words for it: `lily run hello.lil a b`, which `arguments()` of `os` gives |
| look for mistakes without running it | `lily check hello.lil` |
| the same for other machines | `lily check hello.lil --for=gpu,msp430` |
| run it as if it were on one | `lily run hello.lil --for=gpu` |
| run a part of it there | `soft = in context gpu: blur(image)` |
| let the passes of a loop run at the same time | `ys = parallel for x in xs: work(x)` |
| ask where this code is running | `context.name`, `context.system`, also after `where` |
| describe a chip of your own | `context mychip on chip:` with what differs under it, such as `open memory = 8192`, then `in context mychip: ...`; see [contexts](contexts.md) |
| give a type another name | `type Meters = Real` |
| run your tests | `lily test hello.lil` |
| try things, line by line | `lily` |
| make `for`, `x[i]`, `+` or `print` work for a type of yours | [interfaces](interfaces.md) |
| fit more on a screen: `ret`, `{ }`, no spaces | `lily shorter hello.lil`, and back with `lily longer hello.lils`; see [the short form](short-form.md) |
| look into a program from a program: its syntax tree, its words, its Core | `use compiler`, `parse(text)`, `sourceof(tree)` |
| know what a word or a function does | `lily help for`, `lily help split` |
| see everything the command can do | `lily help` |

[The library](library.md) lists what is ready to use. If a message ever leaves you stuck, that is a fault in the message. Please report it like any other bug.
