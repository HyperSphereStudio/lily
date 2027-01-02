"""Arrays of any number of dimensions against NumPy: writing them down, taking parts, changing parts, and what goes along one dimension. All of it with random shapes.

NumPy counts from 0 as Lily does, and keeps an array in another order, which must not show."""

import concurrent.futures
import random
import re

import numpy as np

from common import CHECKED, QUICK, check, finish, sh, write

R = random.Random(11)


def lit(a):
    """[1, 2] is a list, [1 2; 3 4] a matrix, and ;;; is between the pages of three dimensions."""
    if a.ndim < 2:
        return "[" + ", ".join(map(str, a)) + "]" if a.ndim else str(a)
    if a.ndim == 2:
        return "[" + "; ".join(" ".join(map(str, row)) for row in a) + (";;]" if a.shape[1] == 1 else "]")
    marks = ";" * a.ndim
    parts = [lit(a[..., k]) for k in range(a.shape[-1])]
    return "[" + f"{marks} ".join(parts) + (marks if len(parts) == 1 else "") + "]"


def made(*shape):
    return np.array([R.randint(-9, 9) for _ in range(int(np.prod(shape)))]).reshape(shape)


lines, names = [], []


def same(code, want):
    """One line of the program: does this give that?"""
    lines.append(f"print({code} == {lit(np.asarray(want))})")
    names.append(code)


def place(n, one):
    """Some places among n: as Lily and as NumPy write them"""
    kind = R.choice(["one", "all", "range", "from", "list", "yes", "back"] if one else ["all", "range", "from", "list", "yes", "back"])
    i = R.randrange(n)
    k = R.randrange(i, n)
    if kind == "one":
        return (str(i), i) if R.random() < 0.7 else (f"last - {n - 1 - i}", i)
    if kind == "all":
        return "..", list(range(n))
    if kind == "range":
        return f"{i}..{k}", list(range(i, k + 1))
    if kind == "from":
        return f"{i}..", list(range(i, n))
    if kind == "back":
        return "last..0 by -1", list(range(n))[::-1]
    if kind == "list":
        at = [R.randrange(n) for _ in range(R.randint(1, 3))]
        return str(at), at
    yes = [R.random() < 0.5 for _ in range(n)]
    yes[R.randrange(n)] = True
    return "[" + ", ".join(str(y).lower() for y in yes) + "]", [j for j, y in enumerate(yes) if y]


def places(shape):
    """For every dimension; at least one of them has several"""
    sure = R.randrange(len(shape))
    each = [place(n, d != sure) for d, n in enumerate(shape)]
    return ", ".join(s for s, _ in each), np.ix_(*[[p] if isinstance(p, int) else p for _, p in each]), tuple(d for d, (_, p) in enumerate(each) if isinstance(p, int))


starts = []
for k in range(60 if QUICK else 400):
    if k % 40 == 0:  # a program of its own, because one with all of them would need more memory than there may be to spare
        starts.append((len(lines), len(names)))
    shape = [R.randint(1, 4) for _ in range(R.choice([2, 2, 3, 4]))]
    a, g = made(*shape), f"g{k}"
    lines.append(f"{g} = {lit(a)}")
    lines.append(f"print(size({g}) == {tuple(shape)})")
    names.append(f"size of {lit(a)}")
    at, which, gone = places(shape)
    same(f"{g}[{at}]", np.squeeze(a[which], axis=gone))

    # giving several places new values: one for all of them, as many as there are, or some that are stretched
    lines.append(f"var v{k} = {g} .+ 0")
    b = a.copy()
    for _ in range(3):
        at, which, gone = places(shape)
        wide = [n for d, n in enumerate(a[which].shape) if d not in gone]
        how = R.choice(["=", ".=", ".= 1", ".+=", ".*="])
        new = made() if how in (".= 1", ".+=") else made(*[n if how != ".=" or R.random() < 0.6 else 1 for n in wide])
        full = np.expand_dims(np.asarray(new), gone) if np.ndim(new) else new
        op = how.split()[0]
        b[which] = b[which] + full if op == ".+=" else b[which] * full if op == ".*=" else full
        lines.append(f"v{k}[{at}] {op} {lit(np.asarray(new))}")
        names.append(f"v{k}[{at}] {op} {lit(np.asarray(new))}")
        lines.append(f"print(v{k} == {lit(b)})")

    d = R.randrange(len(shape))
    same(f"sum({g}, dims: {d})", a.sum(d, keepdims=True))
    same(f"max({g}, dims: {d})", a.max(d, keepdims=True))
    same(f"cumsum({g}, dims: {d})", a.cumsum(d))
    same(f"sort({g}, dims: {d})", np.sort(a, d))
    same(f"reverse({g}, dims: {d})", np.flip(a, d))
    by = R.randint(-5, 5)
    same(f"circshift({g}, {by}, dims: {d})", np.roll(a, by, d))
    i = R.randrange(shape[d])
    if len(shape) > 2:
        same(f"selectdim({g}, {d}, {i})", a.take(i, d))
    other = made(*[R.randint(1, 3) if e == d else n for e, n in enumerate(shape)])
    same(f"cat({g}, {lit(other)}, dims: {d})", np.concatenate([a, other], d))
    order = R.sample(range(len(shape)), len(shape))
    same(f"permutedims({g}, {tuple(order)})", a.transpose(order))
    times = [R.randint(1, 2) for _ in shape]
    same(f"repeat({g}, {tuple(times)})", np.tile(a, times))
    same(f"vec({g})", a.ravel(order="F"))
    same(f"{g}[{g} .> 0]", a.ravel(order="F")[a.ravel(order="F") > 0]) if (a > 0).any() else None
    if len(shape) == 2:
        m, n = shape
        same(f"{g}'", a.T)
        same(f"[{g} {lit(made(m, 2) * 0)}]", np.hstack([a, np.zeros((m, 2), int)]))
        x, y = made(m), made(1, n)
        same(f"[{g} {lit(x)}; {lit(y)} 7]", np.vstack([np.column_stack([a, x]), np.append(y[0], 7)]))
        same(f"{g} * {lit(made(n, 3) * 0 + 2)}", a @ (np.zeros((n, 3), int) + 2))
        same(f"rotl90({g})", np.rot90(a))
        same(f"rotr90({g})", np.rot90(a, -1))
        same(f"rot180({g})", np.rot90(a, 2))



def part(k):
    (line, name), (line_end, name_end) = starts[k], [*starts, (len(lines), len(names))][k + 1]
    r, mine = sh(CHECKED, "run", write("\n".join(lines[line:line_end]) + "\n", f"part{k}.lil")), names[name:name_end]
    got = r.stdout.split()
    bad = [n for n, g in zip(mine, got) if g != "true"]
    return "" if r.returncode == 0 and len(got) == len(mine) and not bad else f"{bad[:3]} {r.stdout[-200:] if r.returncode else ''}{r.stderr[:600]}"


with concurrent.futures.ThreadPoolExecutor(3) as pool:
    wrong = [w for w in pool.map(part, range(len(starts))) if w]
check(f"{len(names)} random uses of arrays agree with NumPy", not wrong, " ".join(wrong[:1]))

# ---- what is printed can be read back, and the numbers stand below each other
shapes = [[2, 3], [3, 1], [1, 3], [2, 2, 2], [2, 1, 3], [1, 1, 2], [2, 2, 1, 2], [2, 1, 2, 2], [2, 2, 1]]
r = sh(CHECKED, "run", write("\n".join(f"print({lit(made(*s))})\nprint(\"--\")" for s in shapes)))
shown = r.stdout.split("--\n")[:-1]
again = sh(CHECKED, "run", write("\n".join(f"g{k} = {s.strip()}\nprint(g{k})\nprint(\"--\", size(g{k}))" for k, s in enumerate(shown))))
check("what is printed can be read back", r.returncode == 0 and re.sub(r"-- .*", "--", again.stdout) == r.stdout and [eval(s) for s in re.findall(r"-- (.*)", again.stdout)] == [tuple(s) for s in shapes], again.stderr[:600] + again.stdout[:300])


def runs(name, source, want):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def stops(name, source, *said):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


runs("lists of lists stay lists", "xs = [[1, 2], [3]]\nprint(xs, [xs[0]; 9; xs[1]], [1; 2])\n", "[[1, 2], [3]] [1, 2, 9, 3] [1, 2]\n")
runs("sizes", "g = zeros(2, 3)\n(m, n) = size(g)\nprint(m, n, size(g, 1), size(g, 5), length(g), ndims(g), size([1, 2]), for i in axes(g, 1): i, g[last, last])\n", "2 3 3 1 6 2 (2,) [0, 1, 2] 0.0\n")
runs("zeros, ones and fill", "print(zeros(2), ones(Int, 1, 2), fill(7, 1, 2), size(zeros(2, 3, 4)), ones(Int, (1, 1, 2)))\n", "[0.0, 0.0] [1 1] [7 7] (2, 3, 4) [1;;;\n 1]\n")
runs("numbers, calls and minus signs in a matrix", "x = 2\nprint([1 -2], [1 - 2 3], [x -x], [abs(-3) (1 + 1)], [1 2\n    3 4])\n", "[1 -2] [-1 3] [2 -2] [3 2] [1 2\n 3 4]\n")
runs("places as one value", "g = [1 2; 3 4]\np = argmax(g)\nprint(g[p], p[0], g[findall(g .> 2)], g[p - (1, 0)])\nfor q in cartesianindices(g): write(\"{g[q]} \")\nprint()\n", "4 1 [3, 4] 2\n1 3 2 4 \n")
runs("lists take several places too", "var xs = [5, 6, 7, 8]\nxs[1..2] = [0, 1]\nxs[[0, 3]] .= 9\nprint(xs, xs[xs .> 1], xs[[3, 1]])\nxs[2..] .+= 1\nxs .*= 2\nprint(xs)\n", "[9, 0, 1, 9] [9, 9] [9, 0]\n[18, 0, 4, 20]\n")
runs("places with a side effect are worked out once", "next1(n: var Int) -> Int:\n    n += 1\n    n\nvar n = -1\nvar g = [10 10; 20 20; 30 30]\ng[next1(var n), ..] .+= 1\nvar xs = [1, 2, 3]\nxs[next1(var n)..2] .*= 5\nprint(g, n, xs)\n", "[11 11\n 20 20\n 30 30] 1 [1, 10, 15]\n")
runs("arrays inside of other values", "type P:\n    g: Array[Real, 2]\nvar p = P(zeros(2, 2))\np.g[0, ..] = [1, 2]\np.g .-= 1\nvar l = [p.g, p.g]\nl[1][1, ..] .= 4\nprint(p.g, l[1])\n", "[0.0 1.0\n 4.0 4.0] [0.0 1.0\n 4.0 4.0]\n")
runs("equations", "use linear\na = [2.0 1.0; 1.0 3.0]\nprint(a \\ [3.0, 5.0], tr(a), diag(a), diagm([1, 2]), triu(a), issymmetric(a), kron([1 2], [1; 3;;]))\n", "[0.8, 1.4] 5.0 [2.0, 3.0] [1 0\n 0 2] [2.0 1.0\n 0.0 3.0] true [1 2\n 3 6]\n")

runs("every kind of number", "print(ones(u8, 1, 2), identity(2, i16(7)), zero(u64(3)))\n".replace("print", "use linear\nprint"), "[1 1] [1 0\n 0 1] 0\n")
runs("the type that is wanted reaches a list in a call", "a: Array[i8, 2] = reshape([1, 2, 3, 4], 2, 2)\ne: Array[u8, 2] = reshape([], 0, 2)\nprint(a, size(e), close(ones(2, 2), ones(2, 2)), close(ones(2, 2), ones(2, 3)))\n", "[1 3\n 2 4] (0, 2) true false\n")
stops("rows of different lengths", "g = [1 2 3; 4 5]\n", "this row has 2 values, and the first one has 3")
stops("outside", "g = [1 2; 3 4]\nprint(g[0..2, 1])\n", ".lil:2:", "outside")
stops("one value for several places", "var g = [1 2; 3 4]\ng[0, ..] = 5\n", "g[0, 0..last] .= 5")
stops("too many new values", "var g = [1 2; 3 4]\ng[0, ..] = [1, 2, 3]\n", "(2,)", "(3,)")
runs("a matrix is shared, as a list is", "g = [1 2; 3 4]\nh = g\nh[0, ..] = [5, 6]\nk = copy(g)\nk[1, ..] = [7, 8]\nprint(g)\n", "[5 6\n 3 4]\n")
stops("parts that do not fit", "a = [1 2; 3 4]\nprint([a [1, 2, 3]])\n", "do not fit next to each other")
stops("a list of lists where a matrix goes", "f(g: Array[Int, 2]) = sum(g)\nprint(f([[1, 2], [3, 4]]))\n", "[1 2; 3 4]")
stops("a real number as a place", "g = [1 2; 3 4]\nprint(g[1.5, 0])\n", "a place is a whole number")
stops("the wrong number of names", "(a, b) = [1, 2, 3]\n", "2 names")
stops("equations without the library", "print([1.0 2.0; 3.0 4.0] \\ [1.0, 2.0])\n", "use linear")
stops("the old names say the new ones", "print(transpose([1 2]), row([1 2], 0))\n", "g[i, ..]")

if __name__ == "__main__":
    finish()
