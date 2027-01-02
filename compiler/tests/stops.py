"""Programs that must stop themselves, with a reason."""

import re

from common import CHECKED, check, finish, outcome, sh, write

stops = [
    ('x: i32 = 2147483647\nprint("before")\nprint(x + 1)', "does not fit in i32"),
    ("xs = [1, 2, 3]\nfor i in 0..3: print(xs[i])", "outside the list"),
    ("xs = [1]\nprint(xs[0 - 1])", "outside the list"),
    ("f(a: Int, b: Int) = div(a, b)\nprint(f(1, 0))", "divides by zero"),
    ("f(a: Int, b: Int) = a % b\nprint(f(1, 0))", "divides by zero"),
    ("f(a: i64) = -a\nprint(f(-9223372036854775807 - 1))", "does not fit in Int"),
    ("f(a: i32, b: i32) = div(a, b)\nprint(f(-2147483648, -1))", "does not fit in i32"),
    ("a: i64 = 300\nprint(u8(a))", "does not fit in u8"),
    ("a: i64 = -1\nprint(u64(a))", "does not fit in u64"),
    ("f(x: Real) where x > 0 = sqrt(x)\nprint(f(-1))", "f needs 'x > 0'"),
    ("print(sum(for i: [1, 2][0] * 1.0))", None),
    ("a = [1, 2]\nb = [1, 2, 3]\nprint(sum(for i: a[i] * b[i]))", "different lengths"),
    ("f(a: Array[Int, n], b: Array[Int, n]) = n\nprint(f([1], [1, 2]))", "different lengths"),
    ("f(a: Array[Int, 3]) = a[0]\nprint(f([1, 2]))", "must have length 3"),
    ("u: u64 = 18446744073709551615\nprint(u, u * u)", "does not fit in u64"),
    ("a: i8 = -128\nprint(abs(a))", "does not fit in i8"),
    ("for i in 0..<5 where i < 3: print(i)", "not true on this pass"),
]
for src, want in stops:
    if want is None:
        continue
    r, why = outcome(write(src))
    check(
        f"stops {src.splitlines()[-1][:44]!r}",
        r and r[2] == 1 and want in r[1],
        why or "-> " + r[1].strip().split("/")[-1],
    )
r, why = outcome(
    write(
        "print(-9223372036854775807 - 1, 18446744073709551615, 0xFF, 0b101)\nx: i32 = -2147483648\ny: i32 = -1\nprint(x % y)\nfor i in 254..255: print(u8(i))\nlastone: u8 = 255\nfor i in lastone..lastone: print(i)"
    )
)
check(
    "the largest and smallest numbers work",
    r and r[0].split() == ["-9223372036854775808", "18446744073709551615", "255", "5", "0", "254", "255", "255"],
    why or r,
)

r, why = outcome(
    write(
        "f(a: i32) = print(div(a, 8), a % 8, div(a, 1), a % 1, div(a, 3), a % 3)\ng(a: u64) = print(div(a, 16), a % 16)\nfor i in [-17, -16, -8, -1, 0, 7, 9]: f(i32(i))\ng(18446744073709551615)"
    )
)
check("dividing by fixed numbers rounds down", r and r[0].split("\n")[0] == "-3 7 -17 0 -6 1", why or "")

r, why = outcome(
    write(
        "x: f32 = 0.1\nprint(0.1 + 0.2, 5.0, 1e20, x, 1.0 / 3.0, 1e-7, sqrt(-1.0), 1.0 / 0.0, -0.0)\nprint(min([3, 1, 2]), max([1.5, 9.0]))\nprint((true and false) or true)"
    )
)
check(
    "real numbers print exactly",
    r and r[0] == "0.30000000000000004 5.0 1e+20 0.1 0.3333333333333333 1e-07 nan inf -0.0\n1 9.0\ntrue\n",
    why or r,
)

lib = "type E\nHOW f(x: Int)RET:\n    if x > 3: return E\n    x\nprint(f(1) catch 0)"


def says(how, ret="", cmd="check"):
    r = sh(CHECKED, cmd, write(lib.replace("HOW ", how).replace("RET", ret)))
    return r.returncode, r.stderr


check(
    "a public function that can fail gets advice, not an error",
    says("public ")[0] == 0
    and ":2: a small tip: 'f' is public and can fail with E" in says("public ")[1]
    and "add -> Int or E" in says("public ")[1],
    says("public "),
)
check(
    "no advice where it is not wanted",
    says("") == says("public ", " -> Int or E") == says("public ", "", "run") == (0, ""),
)
r = sh(CHECKED, "check", write("type E\nproven f(x: i32):\n    x"))
check("proven code must state its result", r.returncode == 1 and "needs a name and a type" in r.stderr, r.stderr)

MONOID = "concept Monoid[T, *]:\n    (a: T) * (b: T) -> T\n    unit: T\n"
r, why = outcome(
    write(
        "print(filter(x => x > 5, [3, 9, 7]), filter(x => x.a, for i in 0..3: P(i > 1, i)), length(filter(x => x > 9, [1])))\ntype P:\n    a: Bool\n    n: Int"
    )
)
check(
    "filter is an ordinary function that takes any list",
    r and r[0].startswith("[9, 7] [P(a: true, n: 2), P(a: true, n: 3)] 0"),
    why or r,
)
r, why = outcome(write("filter(good, xs) = 5\nprint(filter(x => x > 5, [3]))"))
check("your own filter comes first", r and r[0] == "5\n", why or r)
r, why = outcome(
    write(
        "type Pair2:\n    a: Int\n    b: Int\nextend filter(good, p: Pair2) = filter(good, [p.a, p.b])\nprint(filter(x => x > 1, Pair2(1, 2)), filter(x => x > 1, [3]))"
    )
)
check("and it can be extended to a type of yours", r and r[0] == "[2] [3]\n", why or r)
r = sh(CHECKED, "check", write("print(filter(x => x + 1, [3]))"))
check("a mistake in what filter is given names your line", r.returncode == 1 and "t.lil:1" in r.stderr, r.stderr[:300])
r = sh(CHECKED, "check", write("ys = for x in [1, 2]: if x > 1: x"))
check(
    "an if that gives a value still needs its else", r.returncode == 1 and "needs an 'else'" in r.stderr, r.stderr[:300]
)
LAW = MONOID + "    for all a, b, c in T: (a * b) * c == a * (b * c)\n"
FALSE = (
    LAW
    + 'type S:\n    v: Int where 0 <= v < 9\n(a: S) + (b: S) = S((a.v * 2 + b.v) % 9)\nclaim Monoid[S, +]:\n    unit = S(0)\nprint("ran")'
)
for cmd in ("run", "check"):
    r = sh(CHECKED, cmd, write(FALSE))
    check(
        f"{cmd} refuses a program that claims something false, and shows a case",
        r.returncode == 1
        and "makes a claim that has an exception" in r.stderr
        and "when a = S(v: " in r.stderr
        and "ran" not in r.stdout,
        r.stdout + r.stderr[:300],
    )
r, why = outcome(write(FALSE.replace("a.v * 2 + b.v", "a.v + b.v")))
check("and runs it when the claim is true", r and r[0] == "ran\n", why or r)
REALS = LAW + 'claim Monoid[Real, +]:\n    unit = 0.0\nprint("ran")'
r = sh(CHECKED, "run", write(REALS))
check("rounding must be admitted", r.returncode == 1 and "rounding.allowed" in r.stderr, r.stderr[:300])
r, why = outcome(write(REALS.replace("+]:", "+] where rounding.allowed:")))
check("and then it runs", r and r[0] == "ran\n", why or r)
SLOW = 'concept Calm[T]:\n    calm(a: T) -> Bool\n    for all a in T: calm(a)\ntype N:\n    s: KIND\ncalm(a: N) -> Bool:\n    print("hi")\n    var i = 0\n    while i >= 0: i = (i + 1) % 9\n    true\nclaim Calm[N]\nprint("ran")'
for kind, want in (("Int", "more steps than it was given"), ("Text", "more steps than it was given")):
    r = sh(CHECKED, "run", write(SLOW.replace("KIND", kind)))
    q = sh(CHECKED, "check", write(SLOW.replace("KIND", kind)))
    check(
        f"a law that cannot be tried refuses nothing, but check says so: {want}",
        (r.returncode, r.stdout, r.stderr, q.returncode) == (0, "ran\n", "", 0) and want in q.stderr,
        r.stdout + r.stderr[:300] + q.stderr[:300],
    )
GRID = "g = [1 2; 3 4]\n"
for src, line, want in [
    ("g = [1 2; 3]", 1, "this row has 1 value, and the first one has 2"),
    (GRID + "g[0, 0] = 5", 2, "not marked var"),
    ("xs = [1]\nprint(xs[0, 1])", 2, "a list has one dimension; a Grid can have more"),
    ("type P:\n    a: Int\nprint(P(1)[0])", 3, "P cannot be indexed"),
    ("var a = [1]\nb = a", 2, "write copy(a)"),
    ("use linear, complex\nprint(sovle([1.0;;], [1.0]))", 2, "Did you mean 'solve'"),
]:
    r = sh(CHECKED, "check", write(src))
    check(
        f"explains {src.splitlines()[-1][:44]!r}",
        r.returncode == 1 and f":{line}:" in r.stderr and want in r.stderr,
        "-> " + r.stderr.split("\n")[0].split("/")[-1],
    )
for src, want in [
    (GRID + "print(g[2, 0])", "outside the grid"),
    (GRID + "print(g + [1 2])", "different shapes"),
    (GRID + "print(g * [1 2])", "as many columns as"),
    ("use statistics\nx: Array[Real] = []\nprint(mean(x))", "the mean of no values"),
]:
    r, why = outcome(write(src))
    check(
        f"stops, and names your line: {src.splitlines()[-1]!r}",
        r and r[2] == 1 and want in r[1] and re.match(r"\S+:" + str(len(src.splitlines())) + ":", r[1]),
        why or r,
    )
r = sh(
    CHECKED,
    "test",
    write(
        'testgood(): expectclose([1.0, 2.0], [1.0, 2.0000001], 1e-6)\ntestbad():\n    check(1 == 2, "one is two")\nprint(1)'
    ),
)
check(
    "lily test runs each test on its own",
    r.returncode == 1
    and "ok     good" in r.stdout
    and "FAILED bad" in r.stdout
    and "one is two" in r.stdout
    and "1 of 2 tests passed" in r.stdout,
    r.stdout + r.stderr[:300],
)
for src, line, want in [
    (
        MONOID + "f(a: T, b: T) -> T where Monoid[T, +]: a * b",
        4,
        "nothing in the 'where' of 'f' promises '*' for (T, T)",
    ),
    (MONOID + "f(a: T) -> T where Monoid[T, +]: wobble(a)", 4, "don't know a function named 'wobble'"),
    (MONOID + "f(a: T) -> Bool where Monoid[T, +]: a < a", 4, "nothing in the 'where' of 'f' promises '<' for (T, T)"),
    (MONOID + "f(a: T) -> T where Monoid[T, +], Monoid[T, *]: a + unit", 4, "write unit[+] or unit[*]"),
    (MONOID + "f(a: T) -> T where Monoid[T, +] and Monoid[T, *]: a", 4, "write a comma between conditions"),
    ("xs = [1, 2]\nadd(xs, 3)", 2, "not marked var"),
    ("xs = []", 1, "what will go into this empty list"),
    ("xs = [for x in [1]: x]", 1, "drop the brackets"),
    ("f(x: Int) = x\nprint(f)", 2, "'f' is a function; to see a result, call it"),
    ("x = 3\nprint(x(1))", 2, "x"),
    ("print(div(7, 0))", 1, "always divides by zero"),
    ("a: i64 = 1\nb: u64 = 2\nprint(a + b)", 3, "convert one of them"),
    ("f(n) -> Array[Int, n] = fill(0, n)\nprint(f(2))", 1, "cannot be promised yet"),
]:
    r = sh(CHECKED, "check", write(src))
    check(
        f"explains {src.splitlines()[-1][:44]!r}",
        r.returncode == 1 and f":{line}:" in r.stderr and want in r.stderr,
        "-> " + r.stderr.split("\n")[0].split("/")[-1],
    )
r, why = outcome(
    write(
        "n = sqrt(-1.0)\nprint(max([1.0, n, 2.0]), max([n, 1.0]), max(n, 1.0), max(1.0, n), min(1.0, n), min([2.0, n, 1.0]))"
    )
)
check("max and min never lose a nan", r and r[0] == " ".join(["nan"] * 6) + "\n", why or r)
r, why = outcome(write('type P:\n    a: Int\nmin(a: P, b: P) = a\nf():\n    print("once")\n    3\nprint(min(f(), 5))'))
check("falling back to a built-in function works nothing out twice", r and r[0] == "once\n3\n", why or r)
r, why = outcome(write("print(Int(-3.0), u8(255.0), Int(round(2.5)), i8(-128.0))\nx = 2.5\nprint(Int(x))"))
check(
    "a real becomes whole only if it is whole",
    r and r[0] == "-3 255 3 -128\n" and "is not a whole number" in r[1],
    why or r,
)
for v in ["256.0", "-1.0", "1.0 / 0.0", "sqrt(-1.0)"]:
    r, why = outcome(write(f"x = {v}\nprint(u8(x))"))
    check(f"and only if it fits: u8({v})", r and r[2] == 1 and "that fits in u8" in r[1], why or r)
r, why = outcome(write("n = length([1]) - 3\nprint(fill(1, n))"))
check(
    "a list cannot have fewer than no values", r and r[2] == 1 and "cannot make a list of that length" in r[1], why or r
)
r = sh(
    CHECKED,
    "test",
    write(
        MONOID
        + "    for all a in T, b in T: a * b == b * a\ntype S:\n    v: Int where 0 <= v < 100\n(a: S) + (b: S) = if a.v == 41 and b.v == 97: a else: S((a.v + b.v) % 100)\nclaim Monoid[S, +]:\n    unit = S(0)"
    ),
)
check(
    "a law of a small type is tried for every case, so one bad pair in ten thousand is found",
    r.returncode == 1 and "WRONG" in r.stdout and "41" in r.stdout,
    r.stdout[:300] + r.stderr[:200],
)

r, why = outcome(write('print("a\\x41\\x7e", length("\\x1b\\x00"))'))
check("a character can be written as its number", r and r[0] == "aA~ 2\n", why or r)

r = sh(CHECKED, "run", write("""type A
type B:
    x: Int
f(n: Int) -> (A or B)?: if n == 0: A else if n == 1: B(7) else: none
h(t: (T or B)?) = match t:
    B(x): x
    none: -1
    else: -2
type C = A or none or B
c: C = none
print(f(0), f(1), f(2), h(f(0)), h(f(1)), c)
k(n: Int) -> none or Int: if n > 0: n else: none
m: Int or none = k(3)
j: Int? = m
print(j, k(0))
"""))
check("one of several types, or nothing at all", r.returncode == 0 and r.stdout == "A B(x: 7) none -2 7 none\n3 none\n", r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
