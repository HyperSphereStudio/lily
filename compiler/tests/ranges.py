"""Ranges: a..b by s as a loop, as a value and as a part of a list, compared with what Python says; and `last` inside of [...]."""

import random

from common import CHECKED, LILY, check, finish, sh, write

R = random.Random(11)


def model(a, b, s, with_):
    return list(range(a, b + ((1 if s > 0 else -1) if with_ else 0), s))


# ---- whole numbers. What is written down goes another way through the compiler than what is known only while running
lines, want = ["hold(n: Int) -> Int = n", "xs = for i in 0..60: i * i"], []
kinds = {"Int": (-(2**63), 2**63 - 1), "i8": (-128, 127), "u8": (0, 255), "i32": (-(2**31), 2**31 - 1)}
for n in range(150):
    kind = R.choice(["Int", "Int", "i8", "u8", "i32"])
    low, high = kinds[kind]
    near = R.choice([0, low, high]) if kind != "Int" else 0
    a, b = (min(high, max(low, near + R.randint(-60, 60))) for _ in "ab")
    s = R.choice([1, 1, 2, 3, 7, 50, 100])
    if R.random() < 0.5:
        s = -s
    with_ = R.random() < 0.6
    dots = ".." if with_ else "..<"
    expect = model(a, b, s, with_)
    if (a > b if s > 0 else a < b) and R.random() < 0.9:
        a, b = b, a
        expect = model(a, b, s, with_)
    clear = a <= b if s > 0 else a >= b
    step = "" if s == 1 else f" by {s}"
    if clear:
        lines.append(f"print(for i in {kind}({a})..{'' if with_ else '<'}{kind}({b}){step}: i)" if kind != "Int" else f"print(for i in {a}{dots}{b}{step}: i)")
        want.append(expect)
    lines += [f"a{n}: {kind} = {a}", f"b{n}: {kind} = {b}", f"ys{n} = for i in {kind}(a{n}){dots}{kind}(b{n}){step}: i", f"print(ys{n})"] if kind != "Int" else [
        f"print(for i in hold({a}){dots}hold({b}){step}: i)"]
    want.append(expect)
    if kind == "Int":
        r = f"(hold({a}){dots}hold({b}) by hold({s}))"
        lines += [f"r{n} = {r[1:-1]}", f"print(items(r{n}), length(r{n}), sum(r{n}), for i in r{n}: i, {R.choice(expect or [1])} in r{n}, {a + 1} in r{n}, items(reverse(r{n})))"]
        want.append((expect, len(expect), sum(expect), expect, bool(expect), a + 1 in expect, expect[::-1]))
        if expect:
            k = R.randrange(len(expect))
            lines.append(f"print(r{n}[{k}], r{n}[last], items(r{n}[{k}..]), items(r{n}[last..0 by -2]), min(r{n}), max(r{n}))")
            want.append((expect[k], expect[-1], expect[k:], expect[::-2], min(expect), max(expect)))
        if expect and min(expect) >= 0:
            lines.append(f"print(xs[r{n}])")
            want.append([i * i for i in expect])


def shown(x):
    return " ".join(shown(y) for y in x) if isinstance(x, tuple) else str(x).lower() if isinstance(x, bool) else str(x)


path = write("\n".join(lines) + "\n")
r = sh(CHECKED, "run", path)
got = r.stdout.split("\n")[:-1]
bad = [(g, shown(w)) for g, w in zip(got, want) if g != shown(w)]
check("ranges of whole numbers agree with Python", len(got) == len(want) and not bad, (bad or r.stderr)[:600] if bad or r.stderr else f"{len(want)} lines")
r = sh(CHECKED, "core", path)
again = sh(CHECKED, "run", write(r.stdout, "again.lil"))
check("their Core can be read back", again.stdout.split("\n")[:-1] == got, again.stderr[:600])

# ---- real numbers: the decimals that people write, and exactly the end
lines, want = ["hold(x: Real) -> Real = x"], []
for n in range(120):
    digits = R.choice([1, 1, 2, 3])
    step = R.choice([1, 2, 5, 10, 25]) * (1 if R.random() < 0.7 else -1)
    a, many = R.randint(-30, 30), R.randint(0, 40)
    b = a + many * step
    to = lambda k: repr(k / 10**digits)
    expect = [(a + k * step) / 10**digits for k in range(many + 1)]
    f = R.choice(["", "hold"])
    lines.append(f"print(for x in {f}({to(a)})..{f}({to(b)}) by {to(step)}: x)")
    want.append(expect)
    lines.append(f"print(for x in {f}({to(a)})..<{f}({to(b)}) by hold({to(step)}): x)")
    want.append(expect[:-1])
r = sh(CHECKED, "run", write("\n".join(lines) + "\n"))
got = [[float(x) for x in g.strip("[]").split(", ") if x] for g in r.stdout.split("\n")[:-1]]
near = lambda g, w: len(g) == len(w) and all(abs(x - y) <= 1e-15 * max(1, abs(y)) for x, y in zip(g, w)) and (not w or g[0] == w[0])
bad = [(g, w) for g, w in zip(got, want) if not near(g, w)]
check("ranges of real numbers reach their end and no further", len(got) == len(want) and not bad, str(bad[:2])[:900] + r.stderr[:500])
ends = [w[-1] == g[-1] for g, w in zip(got[::2], want[::2])]
check("and end exactly there", all(ends), ends.count(False))


def says(name, source, *parts):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode and all(p in r.stderr for p in parts), r.stdout[:200] + r.stderr[:500])


def gives(name, source, wanted):
    r = sh(CHECKED, "run", write(source))
    check(name, r.stdout == wanted, r.stdout[:600] + r.stderr[:500])


gives("0.1 by 0.1 is what people expect", "for x in 0.0..0.7 by 0.1: write(\"{x} \")\nprint()", "0.0 0.1 0.2 0.3 0.4 0.5 0.6 0.7 \n")
gives("32 bits too", "print(for x in f32(0.0)..f32(0.5) by f32(0.1): x)\nprint(in context gpu: \"{0.0..0.5 by 0.1}\")", "[0.0, 0.1, 0.2, 0.3, 0.4, 0.5]\n" * 2)
gives("the ends of a type are no problem", """for i in 9223372036854775800..9223372036854775807 by 3: write("{i} ")
for i in u8(0)..u8(255) by 100: write("{i} ")
for i in i8(-128)..i8(127) by 100: write("{i} ")
n = -9223372036854775807
for i in n + 2..n - 1 by -2: write("{i} ")
print()""", "9223372036854775800 9223372036854775803 9223372036854775806 0 100 200 -128 -28 72 -9223372036854775805 -9223372036854775807 \n")
gives("a range goes where a list goes", "print(map(x => 2 * x, 1..3), filter(x => x > 2, 0..4), fold((a, b) => a * b, 1..5, 1), sum(1..1_000_000), length(0..<10), sort(3..1 by -1))",
      "[2, 4, 6] [3, 4] 120 500000500000 10 [1, 2, 3]\n")
gives("spaced", "r = spaced(0.0, 1.0, 5)\nprint(r, r[1], r[last], length(r), sum(r), 2.0 * items(r))", "[0.0, 0.25, 0.5, 0.75, 1.0] 0.25 1.0 5 2.5 [0.0, 0.5, 1.0, 1.5, 2.0]\n")
gives("with a type", "r: Range[i32] = 1..4\nf(r: Range[T]) -> T = r[last]\nprint(f(r), sizeof(i32), items(r) == items(i32(1)..i32(4)), 0..4 by 2 == 0..5 by 2)", "4 4 true true\n")
gives("parallel", "r = 2..8 by 3\nprint(parallel for i in r: i, parallel for i in 9..1 by -4: i, parallel for x in 0.0..1.0 by 0.5: x)", "[2, 5, 8] [9, 5, 1] [0.0, 0.5, 1.0]\n")
gives("by is no reserved word", "by = 3\nf(by: Int) = for i in 0..by: i\nprint(f(by), for i in 0..6 by by: i, for i in 0..by by 2: i)", "[0, 1, 2, 3] [0, 3, 6] [0, 2]\n")
gives("break and continue", "for i in 1..9 by 2:\n    if i == 3: continue\n    if i == 7: break\n    write(\"{i} \")\nprint()", "1 5 \n")

# ---- last
gives("last, in any sum", """xs = [1, 2, 3, 4, 5]
ys = [0, 1]
print(xs[last], xs[last - 1], xs[div(last, 2)], xs[min(9, last)], xs[ys[last]], xs[last - ys[last]], xs[last - 1..], xs[0..last by 2], xs[last..0 by -1])
g = [1 2 3; 4 5 6]
print(g[last, 0], g[0, last], g[last, last - 1], "hello"[last..0 by -1], "hello"[1..last - 1])
var zs = [1, 2, 3]
zs[last] = 9
zs[last - 1] += 5
var h = [1 2; 3 4]
h[last, 0] = 7
print(zs, h[1, 0])
""", "5 4 3 5 2 4 [4, 5] [1, 3, 5] [5, 4, 3, 2, 1]\n4 3 5 olleh ell\n[1, 7, 9] 7\n")
gives("a last of your own stays yours", "last = 1\nxs = [5, 6, 7]\nprint(xs[last])\nf(last: Int) = xs[last]\nprint(f(0))", "6\n5\n")

# ---- what is said about mistakes
says("counting down has to be said", "for i in 5..1: print(i)", "nothing in 5..1", "5..1 by -1")
says("the wrong way", "for i in 1..5 by -1: print(i)", "counts down", "1..5 by 1")
says("a step of 0", "for i in 1..5 by 0: print(i)", "a step of 0 never gets anywhere")
says("and one that is found out while running", "f(s: Int) -> Int = sum(for i in 1..5 by s: i)\nprint(f(0))", "a step of 0 never gets anywhere")
says("real numbers without a step", "for x in 0.0..1.0: print(x)", "by 0.1", "spaced(0.0, 1.0, 11)")
says("text", "for x in \"a\"..\"z\": print(x)", "a range goes from one number to another")
says("end", "xs = [1]\nprint(xs[end])", "'last'")
says("for 3 times", "for 3 times: print(1)", "for _ in 1..3:")
says("outside the list", "xs = [1, 2]\nprint(xs[0..4 by 2])", "outside the list")
says("several places need several values", "var xs = [1, 2, 3]\nr = 0..1\nxs[r] = 5", "several places", "xs[r] .= 5")
says("two names", "for (a, b) in 1..3: print(a)", "one number for each pass")

r = sh(CHECKED, "run", write("""type A
type B
xs = [3, 1, 2]
var ys = copy(xs)
ys[first] += 10
m = build(2, 3, (i, j) => 10 * i + j)
print(xs[first], xs[first + 1], xs[first..1], xs[last..first by -1], ys, m[first, last], (4..9)[first])
print("abc"[first..1])
one(first: Int, xs: Array[Int]) = xs[first]
print(one(2, xs), slice(xs, 1, 3), selectdim(m, 0, 1))
"""))
check("first is a place, as last is", r.returncode == 0 and r.stdout.startswith("3 1 [3, 1] [2, 1, 3] [13, 1, 2] 2 4\nab\n2 [1, 2] "), r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
