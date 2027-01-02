"""Programs that say no types. What a function gives back is worked out, also where it calls itself."""

from common import CHECKED, check, finish, sh, write


def gives(source, want):
    r = sh(CHECKED, "run", write(source))
    check(source.split("\n")[0][:60], r.returncode == 0 and r.stdout == want + "\n" and not r.stderr, r.stdout + r.stderr)


def stops(source, *said):
    r = sh(CHECKED, "run", write(source))
    check("refused: " + source.split("\n")[0][:60], r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


# functions that call themselves, and each other
gives("fact(n) = if n == 0: 1 else: n * fact(n - 1)\nprint(fact(10))", "3628800")
gives("fact(n) = if n == 0: 1 else: n * fact(n - 1)\nprint(fact(3.0))", "6.0")
gives(
    """fib(n):
    if n < 2: return n
    a = fib(n - 1)
    b = fib(n - 2)
    a + b
print(fib(15))""",
    "610",
)
gives("even(n) = if n == 0: true else: odd(n - 1)\nodd(n) = if n == 0: false else: even(n - 1)\nprint(even(10), odd(4))", "true false")
gives("gcd2(a, b) = if b == 0: a else: gcd2(b, a % b)\nprint(gcd2(12, 18))", "6")
gives(
    """type T:
    v: Int
    kids: Array[T]
total(t) = t.v + sum(for k in t.kids: total(k))
print(total(T(1, [T(2, []), T(3, [])])))""",
    "6",
)
gives(
    """type T:
    v: Int
    kids: Array[T]
total(t):
    var s = t.v
    for k in t.kids: s += total(k)
    s
print(total(T(1, [T(2, []), T(3, [])])))""",
    "6",
)
gives(
    """type T:
    v: Int
    kids: Array[T]
walk(t, into):
    add(into, t.v)
    for k in t.kids: walk(k, into)
xs: Array[Int] = []
walk(T(1, [T(2, []), T(3, [])]), xs)
print(xs)""",
    "[1, 2, 3]",
)
gives(
    """type L = End or Link(v: Int, rest: L)
size2(l) = match l:
    End: 0
    Link(_, r): 1 + size2(r)
print(size2(Link(1, Link(2, End))))""",
    "2",
)
stops("f(n) = f(n - 1)\nprint(f(3))", "calls itself")
stops("f(n) = if n == 0: 1 else: \"{f(n - 1)}\"\nprint(f(3))", "calls itself")
gives("find2(xs, x, i) = if i == length(xs): none else if xs[i] == x: i else: find2(xs, x, i + 1)\nprint(find2([4, 5], 5, 0), find2([4], 5, 0))", "1 none")
gives(
    """down(n):
    if n > 0:
        down(n - 1)
        print(n)
down(3)""",
    "1\n2\n3",
)
gives("rev(xs) = if length(xs) == 0: xs else: join(rev(xs[1..]), [xs[0]])\nprint(rev([1, 2, 3]))", "[3, 2, 1]")
gives(
    """a(n) = if n == 0: 0 else: 1 + b(n - 1)
b(n) = if n == 0: 0 else: 1 + c(n - 1)
c(n) = if n == 0: 0 else: 1 + a(n - 1)
print(a(7), b(5), c(3))""",
    "7 5 3",
)
gives("ack(m, n) = if m == 0: n + 1 else if n == 0: ack(m - 1, 1) else: ack(m - 1, ack(m, n - 1))\nprint(ack(2, 3))", "9")
gives("relu(x) = if x > 0: x else: 0\nprint(relu(2.5), relu(-1.5), relu(3))", "2.5 0.0 3")
gives("g(x) = if x > 0: 1.5 else: x\nprint(g(1), g(-2))", "1.5 -2.0")
gives(
    """sgn(x):
    if x > 0: return 1
    x * 0.5
print(sgn(2.0), sgn(-2.0))""",
    "1.0 -1.0",
)
stops("h(x) = if x: 1 else: \"a\"\nprint(h(true))", "in another")

# is there something, or nothing?
gives(
    """type Person:
    name: Text
    boss: Person?
ann = Person("Ann", none)
bob = Person("Bob", ann)
print(ann.boss == none, bob.boss == none, bob.boss != none, none == ann.boss)
missing(x) = x == none
print(missing(3), missing(ann.boss), map(missing, [1, 2]))""",
    "true false true true\nfalse true [false, false]",
)
gives("f(x):\n    none = 3\n    x == none\nprint(f(3), f(4))", "true false")
stops("type P:\n    n: Int?\nprint(P(3).n == 3)", "can fail with none")

gives("double(t):\n    print(2 * (read(Int, t) catch return))\ndouble(\"21\")\ndouble(\"x\")", "42")

# a loop as the value of a block in another context
gives("""x = in context gpu: for i in 0..<3: i * 2
y = in context gpu:
    a = 2
    for i in 0..<3: i * a
print(x, y)""", "[0, 2, 4] [0, 2, 4]")

# concepts about what changes
gives(
    """concept Stack:
    push(s: Stack, x: Int) -> nothing
    top(s: Stack) -> Int
mutable type Pile:
    xs: Array[Int]
push(s: Pile, x) = add(s.xs, x)
top(s: Pile) = s.xs[last]
claim Stack[Pile]
twice(s: Stack, x):
    push(s, x)
    push(s, x)
p = Pile([1])
twice(p, 5)
print(top(p), p)""",
    "5 Pile(xs: [1, 5, 5])",
)
stops("concept A:\n    push(s: var A, x: Int) -> nothing\ntype S:\n    x: Int\nclaim A[S]", "mutable type")
stops("concept A:\n    push(s: A, x: Int)\ntype S:\n    x: Int\nclaim A[S]", "-> nothing")

# every language
gives('print("می‌خواهم", "👨‍👩‍👧", uppercase("straße, año, λόγος, привет"), lowercase("ÀÉ ŁÓDŹ ΣΑΣ ЁЖ"))', "می‌خواهم 👨‍👩‍👧 STRASSE, AÑO, ΛΌΓΟΣ, ПРИВЕТ àé łódź σας ёж")
stops("می‌خواهم = 3", "U+200C cannot be in a name")
stops("a\u200db = 3", "hidden character here, U+200D")

# what is typed after the file is for the program
r = sh(CHECKED, "run", write("use os\nprint(length(arguments()), arguments())\n"), "one", "two words", "--three", "é")
check("arguments", r.stdout == "4 [one, two words, --three, é]\n", r.stdout + r.stderr)
r = sh(CHECKED, "version")
newest = next(line for line in open("../CHANGELOG.md", encoding="utf-8") if line.startswith("## "))
check("the version is the newest in the list of changes", r.stdout.strip() == "Lily " + newest.split()[1], r.stdout + newest)

if __name__ == "__main__":
    finish()
