"""A claim does not have to be complete. What is missing is a mistake only where something needs it, for that very type."""

from common import CHECKED, check, finish, sh, write

SHAPE = """concept Shape:
    area(s: Shape) -> Real
    name(s: Shape) -> Text
    about(s: Shape) = "{name(s)} of {area(s)}"
type Square:
    side: Real
type Circle:
    r: Real
area(s: Square) = s.side * s.side
area(c: Circle) = 3.0 * c.r * c.r
name(c: Circle) = "circle"
claim Shape[Square]
claim Shape[Circle]
all: Array[Shape] = [Square(2), Circle(1)]
print(area(Square(2)), for s in all: area(s), about(Circle(1)))
"""


def runs(name, source, want, *command):
    r = sh(CHECKED, *(command or ["run"]), write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def stops(name, source, *said):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


runs("what is there can be used", SHAPE, "4.0 [4.0, 3.0] circle of 3.0\n")
stops("what is missing is asked for where it is needed", SHAPE + "print(name(Square(1)))\n", ":16:", "'name' is needed for Square", "Shape[Square] (line 12)", "name(s: Shape) -> Text")
stops("also where any Shape can come", SHAPE + "print(for s in all: name(s))\n", "'name' is needed for Square", "nobody has written it yet")
stops("and in what the concept brings along", SHAPE + "print(about(Square(1)))\n", "'name' is needed for Square")
r = sh(CHECKED, "check", write(SHAPE))
check("lily check says what is missing", r.returncode == 0 and "Shape[Square] is not complete: nobody has written name(s: Shape) -> Text yet" in r.stdout + r.stderr and "Circle" not in r.stdout + r.stderr, r.stdout + r.stderr)
stops("what is there still has to fit", SHAPE.replace('name(c: Circle) = "circle"', "name(c: Circle) = 7"), "needs 'name' to give Text, but it gives Int")

MONOID = """concept Monoid[T, *]:
    (a: T) * (b: T) -> T
    unit: T
    for all a, b, c in T: (a * b) * c == a * (b * c)
    for all a in T: a * unit == a
type Mod3:
    value: Int where 0 <= value < 3
(a: Mod3) + (b: Mod3) = Mod3((a.value + b.value) % 3)
claim Monoid[Mod3, +]
twice(x: T) -> T where Monoid[T, +] = x + x
total(xs: Array[T]) -> T where Monoid[T, +]:
    var sofar = unit
    for x in xs: sofar += x
    sofar
print(twice(Mod3(2)))
"""
runs("a value can be missing too", MONOID, "Mod3(value: 1)\n")
stops("until something uses it", MONOID + "print(total([Mod3(1)]))\n", "needs a value for 'unit'")
r = sh(CHECKED, "test", write(MONOID))
check("laws that need it wait, and the others are tried", r.returncode == 0 and "always Monoid[Mod3, +]" in r.stdout and "later  Monoid[Mod3, +]" in r.stdout, r.stdout + r.stderr)
wrong = MONOID.replace("(a.value + b.value) % 3", "(a.value * 2 + b.value) % 3")
r = sh(CHECKED, "run", write(wrong))
check("a law that can be tried must hold", r.returncode and "has an exception" in r.stdout + r.stderr, r.stdout + r.stderr)
runs("order can be missing", "concept Ranked:\n    (a: Ranked) < (b: Ranked) -> Bool\n    size2(a: Ranked) -> Int\ntype P:\n    x: Int\nsize2(p: P) = p.x\nclaim Ranked[P]\nprint(size2(P(3)))\n", "3\n")

r = sh(CHECKED, "check", write(MONOID))
check("also a missing value", r.returncode == 0 and "nobody has written unit: T yet" in r.stdout + r.stderr, r.stdout + r.stderr)
runs("a claim about many types can be partial", """concept Shape:
    area(s: Shape) -> Real
    name(s: Shape) -> Text
type Pair2[A, B]:
    a: A
    b: B
area(p: Pair2[A, B]) = 2.0
claim Shape[Pair2[A, B]] where Num[A], Num[B]
print(area(Pair2(1, 2.0)))
""", "2.0\n")
runs("what comes later in the file completes it", SHAPE + 'name(s: Square) = "square"\nprint(about(Square(1)))\n', "4.0 [4.0, 3.0] circle of 3.0\nsquare of 1.0\n")

if __name__ == "__main__":
    finish()
