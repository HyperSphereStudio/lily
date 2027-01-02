"""The small numbers of machine learning: i2, i4, u2, u4, the small ones with a fixed dot, and lists that pack them. There are so few
that every pair is tried, and Python, which has whole numbers and fractions of any size, says what is right."""

import random
import shutil
from fractions import Fraction as F

from common import CHECKED, LILY, check as say, finish, sh, tmp, write

R = random.Random(5)
WHOLE = {"i2": (-2, 1), "i4": (-8, 7), "u2": (0, 3), "u4": (0, 15)}


def check(name, good, *notes):
    say(name, good, " ".join(str(n) for n in notes if n))


def run(source, *more):
    r = sh(CHECKED, "run", write(source), *more)
    return r.stdout.split("\n")[:-1], r.stderr[:400]


def wrapped(v, low, high):
    return (v - low) % (high - low + 1) + low


# ---- whole numbers: each pair that has an answer, and then each that has none
for name, (low, high) in WHOLE.items():
    every = range(low, high + 1)
    width = (high - low + 1).bit_length() - 1
    asked, want, refused = [], [], []
    ask = lambda text, value: (asked.append(text), want.append(str(value)))
    for a in every:
        for b in every:
            A, B = f"{name}({a})", f"{name}({b})"
            for op, v in (("+", a + b), ("-", a - b), ("*", a * b), ("div", b and a // b), ("%", b and a % b)):
                said = f"div({A}, {B})" if op == "div" else f"{A} {op} {B}"
                if b or op not in ("div", "%"):
                    ask(said, v) if low <= v <= high else refused.append((A, op, B))
            ask(f"wrapadd({A}, {B})", wrapped(a + b, low, high))
            ask(f"wrapmul({A}, {B})", wrapped(a * b, low, high))
            ask(f"bitxor({A}, {B})", wrapped(a ^ b, low, high))
            ask(f"bitand({A}, {B})", a & b)
            ask(f"{A} < {B}", str(a < b).lower())
            if 0 <= b < width:
                ask(f"shiftleft({A}, {B})", wrapped(a << b, low, high))
                ask(f"shiftright({A}, {B})", a >> b)
        ask(f"read({name}, bytes({name}({a}))) catch {name}(0)", a)
        ask(f"read({name}, [u8({R.randrange(16) << 4 | a & 15 if width == 4 else R.randrange(64) << 2 | a & 3})]) catch {name}(0)", a)
    got, why = run("\n".join(f"print({a})" for a in asked))
    bad = [(a, w, g) for a, w, g in zip(asked, want, got + ["nothing"] * len(asked)) if w != g]
    check(f"{name}: all pairs of numbers give what they should", not bad, bad[:3] or f"{len(asked)} answers", why)
    # what does not fit stops, also when it is only known while running
    bad = []
    for a, op, b in R.sample(refused, min(8, len(refused))):
        got, why = run(f"f(a: {name}, b: {name}) = a {op} b\nprint(f({a}, {b}))")
        if got or f"does not fit in {name}" not in why:
            bad.append((a, op, b, got, why))
    check(f"{name}: what does not fit stops the program", not bad, bad[:1])
    got, why = run(f"x: {name} = {high + 1}")
    check(f"{name}: and is found beforehand where it is written down", f"{high + 1} does not fit in {name}" in why, why)

# ---- with a fixed dot. raw numbers go in and come out, so nothing is rounded on the way to this test
SMALL = {"Fixed2": ("i2", 2), "Fixed4": ("i4", 8), "Fixed8": ("i8", 128)}
for a, (raw_a, one_a) in SMALL.items():
    for b, (raw_b, one_b) in SMALL.items():
        pairs = [(x, y) for x in range(-one_a, one_a) for y in range(-one_b, one_b)]
        source = f"for x in -{one_a}..<{one_a}: for y in -{one_b}..<{one_b}: print(({a}({raw_a}(x)) * {b}({raw_b}(y))).raw"
        if a == b:
            source += f", ({a}({raw_a}(x)) + {b}({raw_b}(y))).raw, ({a}({raw_a}(x)) - {b}({raw_b}(y))).raw, {a}({raw_a}(x)) < {b}({raw_b}(y))"
        want = []
        for x, y in pairs:
            p, q = F(x, one_a), F(y, one_b)
            row = [p * q * 65536] + ([(p + q) * 65536, (p - q) * 65536, str(p < q).lower()] if a == b else [])
            want.append(" ".join(map(str, row)))
        got, why = run(source + ")\n", "--for=msp430")
        check(f"{a} and {b}: every product{' and sum' if a == b else ''} is exact, also on a 16-bit chip", got == want, why)


def nearest(x, one):  # from the middle away from 0
    n = abs(x) * one
    n = n.numerator // n.denominator + (n - n.numerator // n.denominator >= F(1, 2))
    return max(-one, min(one - 1, n if x >= 0 else -n))


for name, (raw, one) in SMALL.items():
    steps = [R.randint(-80000, 80000) for _ in range(200)] + [2147483647, -2147483648]
    steps += [65536 // one // 2 * k + d for k in range(-9, 9) for d in (-1, 0, 1)]
    source = f"for x in {steps}: print(nearest({name}, Fixed(i32(x))).raw, nearest({name}, Real(x) / 65536.0).raw)"
    want = [f"{nearest(F(x, 65536), one)} {nearest(F(x, 65536), one)}" for x in steps]
    got, why = run(source)
    check(f"nearest finds the closest {name}", got == want, [x for x in zip(steps, want, got) if x[1] != x[2]][:3] or why)
    make = name.lower()
    got, why = run(f"print({make}(-1.0), {make}(0.5), {make}(fixed(0.5)))\nprint({make}(1.0))")
    check(f"{make} makes one, and stops outside", got == ["-1.0 0.5 0.5"] and "nearest(Fixed4, x)" in why, got, why)
got, why = run("w = [fixed4(0.5), fixed4(0.875), fixed4(0.75)]\nprint(w, sum(w), dot(w, w), max(w), sort(w), -fixed4(-1.0), abs(fixed4(-1.0)), Real(w[1]), w[0] / w[2])")
check("lists of them add up without running over", got == ["[0.5, 0.875, 0.75] 2.12500 1.57813 0.875 [0.5, 0.75, 0.875] 1.00000 1.00000 0.875 0.66667"], got, why)

# ---- packed
for name, (low, high) in {**WHOLE, "i8": (-128, 127), "u8": (0, 255)}.items():
    width = (high - low + 1).bit_length() - 1
    each, good, why = 64 // width, True, ""
    for n in (0, 1, each - 1, each, each + 1, 3 * each + 2):
        xs, ys = ([R.randint(low, high) for _ in range(n)] for _ in range(2))
        words = [sum((x & (1 << width) - 1) << k * width for k, x in enumerate(xs[i : i + each])) for i in range(0, n, each)]
        source = f"use packed\nxs: Array[{name}] = {xs}\nys: Array[{name}] = {ys}\nvar p = pack(xs)\nprint(p.words)\nprint(p)\n"
        source += "for i in eachindex(ys): p[i] = ys[i]\nprint(p, length(p))"
        got, said = run(source, R.choice(["--for=here", "--for=gpu"]))
        if got != [str(words), str(xs), f"{ys} {n}"]:
            good, why = False, (n, got, said)
    check(f"{name}: {each} in every 8 bytes, and all come back", good, why)
got, why = run("use packed\np = pack([fixed2(0.5), fixed2(-1.0)])\nprint(p, length(p.words))\nprint(p[2])")
check("a place outside stops, and the free bits are never read", got == ["[0.5, -1.0] 1"] and "outside the packed list" in why, got, why)

for name, top in (("i2", 1), ("i4", 7), ("i8", 127)):
    xs, ys = ([R.uniform(-3, 3) for _ in range(50)] for _ in range(2))
    got, why = run(f"use packed\na = quantize({name}, {xs})\nb = quantize(i8, {ys})\nprint(a.scale)\nprint(items(a))\nprint(dot(a, b))\nprint(dot(a, {ys}))")
    good = len(got) == 4
    if good:
        scale, back, both, one = float(got[0]), eval(got[1]), float(got[2]), float(got[3])
        b = max(map(abs, ys)) / 127
        fine = [round(y / b) * b for y in ys]
        good = abs(scale - max(map(abs, xs)) / top) < 1e-12
        good &= all(abs(x - y) <= scale * 0.5000001 for x, y in zip(xs, back))
        good &= abs(both - sum(x * y for x, y in zip(back, fine))) < 1e-9 and abs(one - sum(x * y for x, y in zip(back, ys))) < 1e-9
    check(f"real numbers as {name} are off by half a step at most", good, got, why)
got, why = run("use packed\nprint(quantize(i4, [0.0, 0.0]), quantize(i4, []))\nprint(quantize(i4, [1.0, 1.0 / 0.0]))")
check("zeros and nothing can be quantized, infinity not", got == ["[0.0, 0.0] []"] and "only finite" in why, got, why)

# ---- laws are tried on all of them, and never on one that does not exist
got, why = run("type Twin:\n    a: i2\n    b: u4\nconcept Even[T, +]:\n    (a: T) + (b: T) -> T\n    for all a, b in T: a + b == b + a\n(a: Twin) + (b: Twin) = Twin(bitxor(a.a, b.a), bitxor(a.b, b.b))\nclaim Even[Twin, +]\nprint(1)")
check("laws can be tried on small numbers", got == ["1"], got, why)
r = sh(LILY, "test", write("type Twin:\n    a: i2\n    b: u4\nconcept Even[T, +]:\n    (a: T) + (b: T) -> T\n    for all a, b in T: a + b == b + a\n(a: Twin) + (b: Twin) = Twin(bitxor(a.a, b.a), bitxor(a.b, b.b))\nclaim Even[Twin, +]"))
check("and hold", r.returncode == 0, r.stdout + r.stderr)

r = sh(LILY, "core", write("print([1.5, 2.5] * 2.0, sum([1, 2]))"))
check("a program without them has none of them in its Core", r.returncode == 0 and "Fixed" not in r.stdout and "i4" not in r.stdout)

# ---- C has no such numbers, so they stay inside
for source in (
    'f(x: i4) -> i32 = foreign("c")\nprint(f(1))',
    'f(x: i32) -> u2 = foreign("c")\nprint(f(1))',
    'f(x: Array[i2]) -> i32 = foreign("c")\nprint(f([1]))',
    'type P:\n    a: i32\n    b: u4\nf(x: P) -> i32 = foreign("c")\nprint(f(P(1, 2)))',
):
    got, why = run(source)
    check(f"refused: {source.split(chr(10))[-2]}", "fewer than 8 bits; use i8 or u8" in why, why)
if shutil.which("gcc"):
    path = write(
        r"""#include "lily.h"
#include <stdio.h>
int main(void) {
    Lily *l = lily_open("public one(x: i4) -> Int = Int(x)\npublic many(xs: Array[u2]) -> Int = length(xs)\npublic give() -> i2 = 1\npublic fine(x: i8) -> Int = Int(x)", "x");
    signed char raw[2] = {1, 2};
    LilyValue a = {.i = 1}, b = {.list = {raw, 2}}, r;
    printf("%d%d%d%d\n", lily_call(l, "one", &a, 1, &r), lily_call(l, "many", &b, 1, &r), lily_call(l, "give", NULL, 0, &r), lily_call(l, "fine", &a, 1, &r));
    return 0;
}""",
        "small.c",
    )
    r = sh("gcc", "-Imodules/interpreter", path, "liblily.a", "-o", f"{tmp}/small", "-lm", "-ldl")
    r = r if r.returncode else sh(f"{tmp}/small")
    check("and C cannot hand one over", r.stdout == "1110\n", r.stdout + r.stderr[:300])
else:
    print("skip handing small numbers over from C, because there is no gcc here")

if __name__ == "__main__":
    finish()
