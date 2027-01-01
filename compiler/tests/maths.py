"""Lily's own sin, exp and the others: the same bits from every compiler and chip here, and as close as a number can be.

    python3 tests/maths.py --save       writes the saved marks again, after a change that is meant to change a digit
"""

import concurrent.futures
import ctypes
import math
import multiprocessing
import os
import random
import re
import shutil
import sys

from common import LILY, QUICK, check, finish, sh, tmp, write

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CODE = f"{HERE}/modules/interpreter"
MARKS = f"{HERE}/tests/maths.marks"
ONE = re.search(r"MATHS_ONE\(X\)(.*?)\n#", open(f"{CODE}/maths.h").read(), re.S)[1]
ONE = re.findall(r"X\((\w+)\)", ONE)
TWO = ["atan2", "hypot", "pow"]

# one number for everything that a function gives on many values: of every size, near the easy ones, and the odd ones
HARNESS = r"""#include "maths.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint64_t seed;
static uint64_t next(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed * 0x2545F4914F6CDD1Du; }
#define SIZE(F, W, name, digits, odd) \
    static F name##_value(int i) { \
        static const F some[] = {0, 1, 2, 3, 0.5, 10, 100, 0.25, 1.5, 27, 170, 1e-20, 1e20}; \
        uint64_t r = next(), s = next(); F f; W w = (W)r; \
        if (i < 26) return i < 13 ? some[i] : -some[i - 13]; \
        if (i % 4 == 0) { memcpy(&f, &w, sizeof f); return f; }                    /* any bits at all */ \
        f = (F)(int64_t)(r >> 40) / (F)16777216;                                   /* 0 to 1 */ \
        if (i % 4 == 1) f = some[s % 9] + f / (F)(1 << (s >> 32) % 24); \
        if (i % 4 == 2) f = f * 30; \
        if (i % 4 == 3) f = f * 700; \
        return s >> 63 ? -f : f; } \
    static void name##_mark(uint64_t *mark, F f) { \
        W w = odd; if (f == f) memcpy(&w, &f, sizeof w); \
        *mark = (*mark ^ w) * 0x100000001B3u; *mark ^= *mark >> 29; }
SIZE(double, uint64_t, real, 53, 0x7FF8000000000000u)
SIZE(float, uint32_t, single, 24, 0x7FC00000u)
#define TRY1(name) { uint64_t m = 1, n = 1; seed = 88172645463325252u; for (int i = 0; i < 200000; i++) real_mark(&m, real_##name(real_value(i))); \
    for (int i = 0; i < 200000; i++) single_mark(&n, single_##name(single_value(i))); \
    printf("%s %016llx %016llx\n", #name, (unsigned long long)m, (unsigned long long)n); }
#define TRY2(name) { uint64_t m = 1, n = 1; seed = 88172645463325252u; \
    for (int i = 0; i < 200000; i++) { double a = real_value(i % 677), b = real_value(i / 7); real_mark(&m, real_##name(a, b)); } \
    for (int i = 0; i < 200000; i++) { float a = single_value(i % 677), b = single_value(i / 7); single_mark(&n, single_##name(a, b)); } \
    printf("%s %016llx %016llx\n", #name, (unsigned long long)m, (unsigned long long)n); }
int main(void) { MATHS_ONE(TRY1) MATHS_TWO(TRY2) return 0; }
"""
# name, compiler, and what runs the program. Joining a * b + c into one step is allowed by gnu11, so that is what has to be resisted
PLACES = [
    ("gcc, nothing improved", ["gcc", "-std=c11", "-O0"], []),
    ("gcc, everything improved, for this chip", ["gcc", "-std=gnu11", "-O3", "-march=native"], []),
    ("clang, for this chip", ["clang", "-std=gnu11", "-O3", "-march=native"], []),
    ("32-bit Intel", ["i686-linux-gnu-gcc", "-std=gnu11", "-O2", "-static"], []),
    ("ARM 64", ["aarch64-linux-gnu-gcc", "-std=gnu11", "-O3", "-static"], ["qemu-aarch64"]),
    ("IBM Z, high byte first", ["s390x-linux-gnu-gcc", "-std=gnu11", "-O2", "-static"], ["qemu-s390x"]),
    ("Windows", ["x86_64-w64-mingw32-gcc", "-std=gnu11", "-O2", "-static"], ["wine"]),
]
with open(f"{tmp}/marks.c", "w") as f:
    f.write(HARNESS)


def marks(place):
    name, compiler, run = place
    gone = [x for x in [compiler[0], *run] if not shutil.which(x)]
    if gone:
        return None, f"there is no {' and no '.join(gone)} here"
    out = f"{tmp}/marks-{compiler[0]}{compiler[2]}.exe"
    r = sh(*compiler, "-w", f"-I{CODE}", f"{tmp}/marks.c", f"{CODE}/maths.c", "-o", out, "-lm")
    r = r if r.returncode else sh(*run, out)
    return r.stdout.replace("\r", ""), r.stderr[:500]


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    got = list(pool.map(marks, PLACES))
if "--save" in sys.argv and got[0][0]:
    with open(MARKS, "w", newline="\n") as f:
        f.write(got[0][0])
saved = open(MARKS).read() if os.path.exists(MARKS) else ""
for (name, *_), (said, why) in zip(PLACES, got):
    if said is None:
        print("skip mathematics,", name, "because", why)
        continue
    other = [a.split()[0] for a, b in zip(saved.splitlines(), said.splitlines()) if a != b]
    check(f"mathematics gives the same bits: {name}", saved and said == saved, other and f"but not {other} {why}" or why)


# ---- and they are right. A number can be at most half a step away from the true value; a little more is allowed
def compare(job):
    import mpmath as M

    size, name, n = job
    M.mp.prec = 300
    lib = ctypes.CDLL(f"{tmp}/maths.so")
    real = size == "real"
    T = ctypes.c_double if real else ctypes.c_float
    bits, least, most = (53, -1074, 1024) if real else (24, -149, 128)
    f = getattr(lib, f"{size}_{name}")
    f.restype, f.argtypes = T, [T] * (2 if name in TWO else 1)
    true = {
        "cbrt": lambda x: M.sign(x) * M.cbrt(abs(x)),
        "lgamma": lambda x: M.log(abs(M.gamma(x))),
        "pow": M.power,
    }.get(name) or getattr(M, name)
    R = random.Random(size + name)
    worst = 0, None, None
    for _ in range(n):
        x = []
        for _ in f.argtypes:
            k = R.random()
            reach = {"asin": 1, "acos": 1, "erf": 6, "pow": 20, "gamma": 30}.get(name, 80)
            v = R.uniform(-reach, reach) if k < 0.5 else R.uniform(-2, 2)
            v = R.choice([-2, -1, 0, 1, 2, 3]) + R.choice([-1, 1]) * 2.0 ** R.uniform(-30, -3) if k > 0.8 else v
            v = T(abs(v) if name in ("log", "pow") else v).value
            x.append(v)
        g = f(*x)
        try:
            w = true(*map(M.mpf, x))
        except (ValueError, ZeroDivisionError):
            continue
        if isinstance(w, M.mpc) or not M.isfinite(w) or not w or abs(w) >= M.mpf(2) ** (most - 1):
            continue
        step = M.mpf(2) ** max(int(M.floor(M.log(abs(w), 2))) - bits + 1, least)
        off = float(abs(M.mpf(g) - w) / step) if math.isfinite(g) else math.inf
        worst = max(worst, (off, x, g), key=lambda a: a[0])
    return size, name, worst


if __name__ != "__mp_main__":
    try:
        import mpmath
    except ImportError:
        print("skip comparing the mathematics with many digits, which needs mpmath")
    else:
        r = sh("gcc", "-std=c11", "-O2", "-fPIC", "-shared", f"{CODE}/maths.c", "-o", f"{tmp}/maths.so", "-lm")
        jobs = [(s, f, 200 if QUICK else 2000) for s in ("real", "single") for f in ONE + TWO]
        with concurrent.futures.ProcessPoolExecutor(6, multiprocessing.get_context("fork")) as pool:
            done = list(pool.map(compare, jobs))
        far = [d for d in done if d[2][0] > 0.65]
        w = max(done, key=lambda d: d[2][0])
        check("mathematics is right to the last digit", not far, far or f"at most {w[2][0]:.3f} of a step off, in {w[1]}")


# ---- numbers with a fixed dot, for chips that have only whole ones. One step is 1/65536
STEP = 1 / 65536
R = random.Random(3)
near = lambda a, b: [round(R.uniform(a, b) * 65536) / 65536 for _ in range(60 if QUICK else 300)]
SMALL = {
    "sin": (near(-30, 30) + near(-32000, 32000), math.sin),
    "cos": (near(-30, 30) + near(-32000, 32000), math.cos),
    "atan": (near(-4, 4) + near(-30000, 30000), math.atan),
    "asin": (near(-0.99, 0.99), math.asin),
    "acos": (near(-0.99, 0.99), math.acos),
    "sqrt": (near(0, 2) + near(0, 32767), math.sqrt),
    "log": (near(0.001, 2) + near(1, 32767), math.log),
    "exp": (near(-11, 10.39), math.exp),
}
roomy = write("context roomy on msp430:\n    extend memory = 0\n", "roomy.lil")  # the lists of these tests are longer than that chip has room for
for name, (xs, true) in SMALL.items():
    raw = [round(x * 65536) for x in xs]                 # whole numbers, because a Real on the chip has fewer digits
    program = f"for x in {raw}: print({name}(Fixed(i32(x))).raw)\n"
    said = {m: sh(LILY, "run", write(program), f"--for={m}") for m in ("here", roomy)}
    got = [int(x) * STEP for x in said["here"].stdout.split()]
    far = max((abs(g - true(x)) / max(STEP, abs(true(x)) * 2e-7), x, g) for g, x in zip(got, xs)) if got else None
    good = len(got) == len(xs) and far[0] <= 2.5
    check(f"{name} with a fixed dot is right to two steps", good, said["here"].stderr[:300] or f"at most {far[0]:.2f}, at {far[1]}")
    check(f"and {name} has the same bits on a 16-bit chip", got and said["here"].stdout == said[roomy].stdout, said[roomy].stderr[:300])

if __name__ == "__main__":
    finish()
