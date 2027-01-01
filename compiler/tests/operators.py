"""Every operator has a function of the same meaning, and both can be handed over."""

from common import CHECKED, check, finish, sh, write


def runs(name, source, want):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


PAIRS = [("+", "plus"), ("-", "minus"), ("*", "times"), ("/", "divide"), ("%", "modulo"), ("^", "pow"), ("==", "same"), ("!=", "different"), ("<", "less"), ("<=", "atmost"), (">", "more"), (">=", "atleast")]
for o, f in PAIRS:
    for a, b in (("7", "3"), ("2.5", "2.5"), ("-9", "4")):
        if o == "%" and "." in a:
            continue
        r = sh(CHECKED, "run", write(f"g(f, a, b) = f(a, b)\nprint(({a} {o} {b}) == {f}({a}, {b}), {f}({a}, {b}) == g({o}, {a}, {b}), g({f}, {a}, {b}) == g(({o}), {a}, {b}))\n".replace("(-9 ^", "((-9) ^")))
        check(f"{a} {o} {b} is {f}", r.returncode == 0 and r.stdout == "true true true\n", r.stdout + r.stderr)
runs("words are operators too", "g(f, a, b) = f(a, b)\nfor a in [true, false], b in [true, false]: print(g(and, a, b) == (a and b), g(or, a, b) == (a or b), both(a, b) == (a and b), anyof(a, b) == (a or b))\nprint(map(not, [true, false]), opposite(true), g(in, 2, [1, 2]), within(3, [1, 2]))\n", "true true true true\n" * 4 + "[false, true] false true false\n")
runs("one side only: a minus", "print(map(-, [1, 2]), minus(3), minus(5, 3), fold(-, [1, 2], 10))\n", "[-1, -2] -3 2 7\n")
runs("folds and maps take operators", "f = (+)\nprint(fold(+, [1, 2, 3], 0), map(*, [1, 2], [3, 4]), accumulate(+, [1, 2, 3]), f(1, 2), sort(>, [1, 3, 2]))\n", "6 [3, 8] [1, 3, 6] 3 [3, 2, 1]\n")
runs("with types of your own, and texts", """type P:
    x: Int
(a: P) + (b: P) = P(a.x + b.x)
(a: P) * (b: P) = P(a.x * b.x)
(a: P) < (b: P) = a.x < b.x
extend one(p: P) = P(1)
(a: P) == (b: P) = a.x % 10 == b.x % 10
print(fold(+, [P(1), P(2)], P(0)), plus(P(1), P(2)), less(P(1), P(2)), atmost(P(2), P(1)), same(P(1), P(11)), pow(P(3), 2), plus("a", "b"), same("a", "a"), same([1], [1]), before(P(1), P(2)))
k = 3
print(pow(P(2), k))
""", "P(x: 3) P(x: 3) true false true P(x: 9) ab true true true\nP(x: 8)\n")
runs("places by name", "var xs = [1, 2, 3]\nput(var xs, 0, 9)\nprint(at(xs, 0), range(1, 3), range(10, 0, -5), for i in range(1, 7, 3): i)\n", "9 1..3 10..0 by -5 [1, 4, 7]\n")
r = sh(CHECKED, "run", write("use collections\nvar q = queue([4, 5, 6])\ns = set([7, 8])\nd = dict([(\"a\", 1), (\"b\", 2)])\ng = build(2, 2, (i, j) => 10 * i + j)\nprint(first([1, 2]), last([1, 2]), first(\"abc\"), last(\"abc\"), first(q), last(q), first(s), last(s), first(2..9), last(0..9 by 2), last(g))\nprint(first(d), last(d), [1, 2][first])\n"))
check("first and last, also where nothing can be indexed", r.returncode == 0 and r.stdout.startswith("1 2 a c 4 6 7 8 2 8 11\n"), r.stdout + r.stderr)
runs("x^y and pow(x, y) are the same for every kind of number", "use complex\nz = Complex(1.0, 2.0)\nprint(pow(7, 3), 7^3, pow(2.0, 3), pow(2.0, 0.5) == 2.0^0.5, pow(z, 2) == z^2, pow(z, 0.5) == z^0.5)\n", "343 343 8.0 true true true\n")

if __name__ == "__main__":
    finish()
