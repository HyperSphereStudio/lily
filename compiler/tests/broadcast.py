"""a .+ b and f.(xs): random expressions on lists and matrices, compared with a model in Python, and that one loop is enough for them."""

import random

from common import CHECKED, LILY, check, finish, sh, write

R = random.Random(5)


def text(v):
    """As it is written in Lily: [1, 2] is a list, [1 2; 3 4] a matrix, and ;;; is between the pages of three dimensions."""
    s = shape_of(v)
    if len(s) < 2:
        return "[" + ", ".join(map(str, v)) + "]" if s else str(v)
    pages = [[[x if len(s) == 2 else x[k] for x in row] for row in v] for k in range(s[2] if len(s) > 2 else 1)]
    end = ";;;" if s[2:] == [1] else ";;" if s[1:] == [1] else ""
    return "[" + ";;; ".join("; ".join(" ".join(map(str, row)) for row in p) for p in pages) + end + "]"


def made(shape):
    return [made(shape[1:]) for _ in range(shape[0])] if shape else R.randint(-9, 9)


def shape_of(v):
    return [len(v)] + shape_of(v[0]) if isinstance(v, list) else []


def at(v, place):
    for d in range(len(shape_of(v))):
        v = v[place[d] if len(v) > 1 else 0]
    return v


def build(shape, f, place=()):
    return [build(shape[1:], f, place + (i,)) for i in range(shape[0])] if shape else f(place)


def common(a, b):
    n = max(len(a), len(b))
    a, b = a + [1] * (n - len(a)), b + [1] * (n - len(b))
    return [max(x, y) for x, y in zip(a, b)]


OPS = {"+": lambda a, b: a + b, "-": lambda a, b: a - b, "*": lambda a, b: a * b}


def expression(leaves, deep):
    """its text, its shape and how to work out the value at a place"""
    if not deep or R.random() < 0.2:
        name, v = R.choice(leaves)
        return name, shape_of(v), lambda p: at(v, p)
    a, sa, fa = expression(leaves, deep - 1)
    if R.random() < 0.2:
        return f"abs.({a})", sa, lambda p: abs(fa(p))
    b, sb, fb = expression(leaves, deep - 1)
    if R.random() < 0.2:
        return f"larger.({a}, {b})", common(sa, sb), lambda p: max(fa(p), fb(p))
    o = R.choice("+-*")
    return f"({a} .{o} {b})", common(sa, sb), lambda p: OPS[o](fa(p), fb(p))


lines, wanted = ["larger(a, b) = if a > b: a else: b"], []
for k in range(120):
    rank = R.choice([1, 2, 2, 3])
    full = [R.randint(2, 4) for _ in range(rank)]
    shapes = [full] + [[] if R.random() < 0.3 else full if rank == 1 else [n if R.random() < 0.6 else 1 for n in full][: R.randint(1, rank)] for _ in range(2)]
    leaves = [(f"v{k}{'abc'[i]}", made(s)) for i, s in enumerate(shapes)]
    if any(len(s) == 1 and rank > 1 and s[0] not in (1, full[0]) for s in shapes):
        continue
    lines += [f"{name} = {text(v)}" for name, v in leaves]
    e, s, f = expression(leaves, 3)
    if rank > 1 and len(s) == 1:
        continue  # only lists and no matrix: then nothing is stretched, which has a test of its own
    lines.append(f"print({e} == {text(build(s, f))})")
    wanted.append(e)
for command in ([CHECKED, "run"],):
    r = sh(*command, write("\n".join(lines) + "\n"))
    got = r.stdout.split()
    wrong = [e for e, g in zip(wanted, got) if g != "true"]
    check(f"{len(wanted)} random expressions agree with the model", r.returncode == 0 and len(got) == len(wanted) > 60 and not wrong, f"{wrong[:3]} {r.stderr}")


def runs(name, source, want):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def stops(name, source, *said):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


runs("operators and functions on lists", "xs = [1.0, 4.0]\nprint(xs .+ 1, sqrt.(xs .* 4 .+ 0), 2 .^ [1, 2, 3], [7, 8] .% 4, [1.0] ./ 2, 0 .<= [1, -1] .< 1, [1, 2] .!= 1)\n", "[2.0, 5.0] [2.0, 4.0] [2, 4, 8] [3, 0] [0.5] [false, false] [false, true]\n")
runs("ranges, functions written in place, named values, types", "print((1..3) .* 2, (x => x * x).([1, 2]), round.([1.26, 2.345], digits: 1), Real.([1, 2]), 1 .+ 2, (+).([1], [2]))\n", "[2, 4, 6] [1, 4] [1.3, 2.3] [1.0, 2.0] 3 [3]\n")
runs("texts are single values, and a type of your own works", 'type P:\n    x: Int\n(a: P) + (b: P) = P(a.x + b.x)\nprint("a" .+ ["b", "c"], [P(1), P(2)] .+ P(3))\n', "[ab, ac] [P(x: 4), P(x: 5)]\n")
runs("what has no dot is worked out once", "f(c: var Int) -> Int:\n    c += 1\n    c\nvar n = 0\nys = [1, 2, 3] .* f(var n)\nprint(ys, n, fill(1, 0) .+ 1)\n", "[1, 2, 3] 1 []\n")
runs("inside of functions, loops and contexts", "g(xs: Array[T], y: T) = xs .* y .+ y\nvar xs = [1, 2]\nfor i in 1..2: xs = xs .+ i\nprint(g([1, 2], 3), g([0.5], 2.0), xs, parallel for i in 1..2: sum([i, 2] .* 2), in context gpu: sqrt.([4.0] .+ 5), for _at in 1..2: [_at] .+ _at)\n", "[6, 9] [3.0] [4, 5] [6, 8] [3.0] [[2], [4]]\n")
stops("lists have to be equally long", "print([1, 2] .+ [1])\n", "different lengths: 2 and 1")
stops("arrays that do not fit", "print([1 2; 3 4] .+ [1 2 3])\n", "do not go together")
stops("dots for all comparisons or for none", "print([1] .< 2 < 3)\n", "write all of them with one")
stops("nothing is changed in place", "var xs = [1]\nadd.(var xs, 2)\n", "a for loop can")
stops("print gives nothing", "xs = [1]\nprint.(xs)\n", "for x in xs: print(x)")
stops("a failure is dealt with for each value", 'print(read.(Int, ["4"]))\n', "can fail with none")
stops("the dot needs no definition", "(a: Int) .+ (b: Int) = 3\n", "without the dot")

loop = "f(xs: Array[Real], ys: Array[Real]) = sqrt.(abs.(xs .* 2 .+ ys) ./ 3)\nprint(f([1.0], [1.0]))\n"
r = sh(LILY, "core", write(loop))
f = r.stdout[r.stdout.index("\nf(") :].split("\n\n")[0]
check("one loop and one list, however long the expression is", f.count("while") == 1 and f.count("= []\n") == 1, f)
p = write(r.stdout)
r = sh(LILY, "run", p)
check("and its Core can be read back", r.returncode == 0 and r.stdout == "[1.0]\n", r.stdout + r.stderr)

from decimal import ROUND_HALF_UP, Decimal, getcontext

getcontext().prec = 400


def halfup(x, d):
    return float(Decimal(x).quantize(Decimal(1).scaleb(-d), ROUND_HALF_UP))


# round(x, digits: n) is the closest number with so many digits
xs = [R.uniform(-1, 1) * 10.0 ** R.randint(-6, 17) for _ in range(300)]
places = [R.randint(0, 12) for _ in xs]
for d in range(40):  # close to the middle, where the product alone would be wrong; and more digits than a power of ten can be exact for
    xs[d], places[d] = (R.randint(1, 10**6) * 2 + 1) / 2 / 10 ** (d % 12), d % 12
for d in range(23, 33):
    xs[d + 40], places[d + 40] = R.uniform(-1, 1) * 10.0 ** (4 - d), d
r = sh(CHECKED, "run", write("\n".join(f"print(round({x!r}, digits: {d}) == {halfup(x, d)!r})" for x, d in zip(xs, places)) + "\n"))
check("round with digits agrees with exact decimals for 300 numbers", r.returncode == 0 and r.stdout == "true\n" * 300, f"{[(x, d) for x, d, g in zip(xs, places, r.stdout.split()) if g != 'true'][:5]} {r.stderr}")
runs("halves go away from 0, as without digits", "print(round(0.125, digits: 2), round(-0.125, digits: 2), round(2.5, digits: 0), round(2.675, digits: 2), round(1250, digits: -2), round(-1250, digits: -2), round(-1249, digits: -2), round(1234.5, digits: -2), round(7, digits: 2))\n", "0.13 -0.13 3.0 2.67 1300 -1300 -1200 1200.0 7\n")
# where Real has 32 bits and Int too
import struct


def short(x):
    return struct.unpack("f", struct.pack("f", x))[0]


xs = [short(R.uniform(-1, 1) * 10.0 ** R.randint(-5, 12)) for _ in range(150)]
places = [R.randint(0, 9) for _ in xs]
best = [short(float(Decimal(x).quantize(Decimal(1).scaleb(-d), ROUND_HALF_UP))) for x, d in zip(xs, places)]
r = sh(CHECKED, "run", write("\n".join(["ok(x: f64, d: Int, y: f64) -> Bool = in context gpu: round(f32(x), digits: d) == f32(y)", "print([" + ", ".join(f"ok({x!r}, {d}, {y!r})" for x, d, y in zip(xs, places, best)) + "])"]) + "\n"))
got = r.stdout.strip("[]\n").split(", ")
check("and for 150 numbers where Real has 32 bits", r.returncode == 0 and got == ["true"] * 150, f"{[(x, d, y) for x, d, y, g in zip(xs, places, best, got) if g != 'true'][:5]} {r.stderr[:400]}")
runs("f32 on a computer", "print(round(f32(3.14159), digits: 2), round.([f32(2.5)], digits: 0))\n", "3.14 [3.0]\n")

if __name__ == "__main__":
    finish()
