"""Promotion: a number becomes one of a wider kind where nothing else fits, and never of a narrower one. And 7 / 2 is 3.5."""

from common import CHECKED, check, finish, sh, write


def runs(name, program, want):
    r = sh(CHECKED, "run", write(program))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def stops(name, program, *said):
    r = sh(CHECKED, "run", write(program))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


HEAD = "n = 7\nx = 1.5\nsmall: i32 = 5\nsingle: f32 = 0.5\n"
runs("operators", HEAD + "print(n * 1.5, n * x, x + n, 2.5 - n, small + n, single * x, n * single)\n", "10.5 10.5 8.5 -4.5 12 0.75 3.5\n")
runs("comparing", HEAD + "print(n < 7.5, x < n, 1 < x < n, n == 7.0, small == n)\n", "true true true true false\n")
runs("dividing gives a real number, and div a whole one", HEAD + "print(n / 2, 7 / 2, 6 / 3, div(n, 2), div(-7, 2), -7 % 2, sum([1, 2, 4]) / 2)\n", "3.5 3.5 2.0 3 -4 1 3.5\n")
runs("a list of whole numbers by one", "print([1, 2, 3] / 2, [1 2; 3 4] / 2 == [0.5 1.0; 1.5 2.0], [1, 2] .* 1.5)\n", "[0.5, 1.0, 1.5] true [1.5, 3.0]\n")
runs("functions of real numbers", HEAD + "print(sqrt(n), exp(0), hypot(3, 4), max(n, 7.5), 2^0.5 == sqrt(2), n^2, log2(8))\n", "2.6457513110645907 1.0 5.0 7.5 true 49 3.0\n")
runs(
    "functions of your own",
    HEAD + """f(a: Real) = a * 2
g(a: T, b: T) -> T = a + b
h(k: Int, r: Real) = "{k} {r}"
only(k: Int) = "whole"
only(k: Real) = "real"
print(f(n), f(3), g(n, x), h(small, n), only(small), only(single), only(n))
""",
    "14.0 6.0 8.5 5 7.0 whole real whole\n",
)
runs("fields, lists, branches and names with a type", HEAD + """type Spot:
    a: Real
    b: Real
give(k: Int) -> Real = k
y: Real = n
print(Spot(n, 2), [1, 2.5], [n, 2.5], [1, n, x], if n > 3: n else: 0.5, give(3), y)
""", "Spot(a: 7.0, b: 2.0) [1.0, 2.5] [7.0, 2.5] [1.0, 7.0, 1.5] 7.0 3.0 7.0\n")
runs("types that say how a number becomes one", """use complex, fractions
n = 3
z = Complex(1.0, 2.0)
print(z * n, n + z, fraction(1, 2) + n, n * fraction(1, 2), [1.0 2.0; 3.0 4.0] * n == [3.0 6.0; 9.0 12.0], [1.0, 2.0] * n)
""", "3.0 + 6.0i 4.0 + 2.0i 7/2 3/2 true [3.0, 6.0]\n")
runs("matrices of whole numbers", "use linear\nprint(round(det([1 2; 3 4]), digits: 9), try inv([2 0; 0 4]) * 8 == [4.0 0.0; 0.0 2.0], [2 0; 0 4] \\ [1, 2])\n", "-2.0 true [0.5, 0.5]\n")
stops("never the other way round", "x: Int = 2.5\n", "not a whole number")
stops("nor from a name", "x = 2.5\ny: Int = x\n", "Int is needed here")
stops("7 / 2 where a whole number has to be says what to write", "n = 7\nk: Int = n / 2\n", "div(n, 2)")
stops("also in a range", "n = 7\nfor i in 0..<n / 2: print(i)\n", "write div(n, 2)")
stops("neither holds the other", "a: i64 = 1\nb: u64 = 2\nprint(a + b)\n", "mixes")
stops("what a function changes has to be exactly that", "bump(x: var Real): x += 1\nvar n = 1\nbump(var n)\n", "bump")
stops("div is for whole numbers", "print(div(7.5, 2))\n", "floor(7.5 / 2)")
finish()
