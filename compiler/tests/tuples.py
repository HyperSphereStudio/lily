"""Tuples of any length: their parts, going through them, and N as a number in a type. Compared with what Python says."""

import random

from common import check, finish, sh, write, LILY

R = random.Random(5)


def said(t):
    return "(" + ", ".join(map(str, t)) + ("," if len(t) == 1 else "") + ")"


lines, want = [
    "hold(n: Int) -> Int = n",
    "scalar(a: NTuple[N, Int], b: NTuple[N, Int]) -> Int = sum(for i in 0..<N: a[i] * b[i])",
    "shorter(t: NTuple[N, T]) -> NTuple[N - 1, T] = t[1..]",
    "turned(t: NTuple[N, T]) -> NTuple[N, T] = ntuple(i => t[N - 1 - i], N)",
    "largest(t: NTuple[N, Int]) -> Int:\n    var m = t[0]\n    for x in t: m = max(m, x)\n    m",
], []
for n in range(40):
    k = R.randint(1, 9)
    a, b = ([R.randint(-50, 50) for _ in range(k)] for _ in "ab")
    i = R.randrange(k)
    lines += [f"a{n} = {said(a)}", f"b{n} = {said(b)}"]

    def ask(text, answer):
        lines.append(f"print({text})")
        want.append(str(answer).lower() if isinstance(answer, bool) else said(answer) if isinstance(answer, tuple) else str(answer))

    ask(f"a{n}", tuple(a))
    ask(f"a{n}[{i}]", a[i])
    ask(f"a{n}[hold({i})]", a[i])
    ask(f"a{n}[last]", a[-1])
    ask(f"length(a{n})", k)
    ask(f"sum(a{n})", sum(a))
    ask(f"max(a{n})", max(a))
    ask(f"largest(a{n})", max(a))
    ask(f"scalar(a{n}, b{n})", sum(x * y for x, y in zip(a, b)))
    ask(f"turned(a{n})", tuple(a[::-1]))
    ask(f"a{n} + b{n}", tuple(x + y for x, y in zip(a, b)))
    ask(f"a{n} < b{n}", a < b)
    ask(f"a{n} == b{n}", a == b)
    ask(f"{a[i]} in a{n}", True)
    ask(f"sort(a{n})", sorted(a))
    if k > 1:
        ask(f"shorter(a{n})", tuple(a[1:]))
        j = R.randrange(i, k)
        ask(f"a{n}[{i}..{j}]", tuple(a[i : j + 1]))
p = write("\n".join(lines) + "\n")
r = sh(LILY, "run", p)
got = r.stdout.splitlines()
bad = [(g, w) for g, w in zip(got, want) if g != w]
check(f"{len(want)} random uses of tuples", r.returncode == 0 and len(got) == len(want) and not bad, str(bad[:3]) + r.stderr[:500])


def runs(name, src, out):
    r = sh(LILY, "run", write(src))
    check(name, r.returncode == 0 and r.stdout == out, r.stdout + r.stderr)


def stops(name, src, text):
    r = sh(LILY, "run", write(src))
    check(name, r.returncode != 0 and text in r.stdout + r.stderr, r.stdout + r.stderr)


runs("parts of several types", 't = (1, "a", 2.5, true)\n(a, b, c, d) = t\nprint(t, t[1], t[last], b, d, t[1..2], length(t))\n', '(1, a, 2.5, true) a true a true (a, 2.5) 4\n')
runs("in a field, in a list, as a key", 'type Cell:\n    at: NTuple[2, Int]\nd = dict([((1, 2), "a"), ((3, 4), "b")])\nprint(Cell((1, 2)).at[1], d[(3, 4)], sort([(2, 1, 0, 0), (1, 5, 0, 0)]))\n', "2 b [(1, 5, 0, 0), (2, 1, 0, 0)]\n")
runs("numbers that are written down become what is wanted", "t: NTuple[3, Real] = (1, 2, 3)\nprint(t, -t, t - t)\n", "(1.0, 2.0, 3.0) (-1.0, -2.0, -3.0) (0.0, 0.0, 0.0)\n")
runs("and go to another context", "t = (1, 2, 3, 4)\nprint(in context gpu: t + t)\n", "(2, 4, 6, 8)\n")
stops("outside, known while compiling", "t = (1, 2)\nprint(t[2])\n", "there is no part 2 here")
stops("outside, known while running", "hold(n: Int) -> Int = n\nt = (1, 2)\nprint(t[hold(2)])\n", "the place lies outside")
stops("which one, of several types", 'hold(n: Int) -> Int = n\nt = (1, "a")\nprint(t[hold(1)])\n', "have different types")
stops("two lengths", "f(a: NTuple[N, Int], b: NTuple[N, Int]) = N\nprint(f((1, 2), (1, 2, 3)))\n", "but not for")
stops("a number is no type", "f(a: NTuple[N, Int]) -> Int:\n    x: N = 1\n    x\nprint(f((1, 2)))\n", "is a number here, not a type")
stops("a length known only while running", "hold(n: Int) -> Int = n\nprint(ntuple(i => i, hold(3)))\n", "must be known before the program runs")
finish()
