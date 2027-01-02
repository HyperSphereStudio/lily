"""Random programs with numbers of every size either finish, or stop themselves for a reason."""

import random
import re

from common import QUICK, check, finish, outcome, write

R = random.Random(11)
T = ["i2", "i4", "u2", "u4", "i8", "u8", "i16", "i32", "u32", "i64", "u64", "f64", "f32"]


def lit(t):
    if t[0] == "f":
        return R.choice(["0.5", "2.0", "-1.25", "3.0", "0.1", "100.0"])
    b = int(t[1:])
    lo, hi = (-(2 ** (b - 1)), 2 ** (b - 1) - 1) if t[0] == "i" else (0, 2**b - 1)
    return str(R.choice([0, 1, min(hi, 2), min(hi, 3), min(hi, 7), hi, max(lo, -1), max(lo, -5), hi // 2, lo, R.randint(lo, hi)]))


def ex(t, vs, d):
    mine = [v for v, k in vs if k == t]
    if d == 0 or R.random() < 0.15:
        return R.choice(mine) if mine and R.random() < 0.75 else f"{t}({lit(t)})"
    k = R.random()
    if k < 0.55:
        op = R.choice("+-*/" if t[0] == "f" else "+-*/%")
        a, b = ex(t, vs, d - 1), ex(t, vs, d - 1)
        return f"div({a}, {b})" if op == "/" and t[0] != "f" else f"({a} {op} {b})"
    if k < 0.65:
        return f"{R.choice(['min', 'max'])}({ex(t, vs, d-1)}, {ex(t, vs, d-1)})"
    if k < 0.8:
        return f"(if {co(vs, d-1)}: {ex(t, vs, d-1)} else: {ex(t, vs, d-1)})"
    if k < 0.9 and t[0] != "u":
        return R.choice([f"abs({ex(t, vs, d-1)})", f"(-{ex(t, vs, d-1)})"])
    u = R.choice(T if t[0] == "f" else [x for x in T if x[0] != "f"])
    return f"{t}({ex(u, vs, d-1)})"


def co(vs, d):
    t = R.choice(T)
    a = f"{ex(t, vs, max(d, 0))} {R.choice(['<', '<=', '>', '>=', '==', '!='])} {ex(t, vs, max(d, 0))}"
    return (
        a
        if d < 1 or R.random() < 0.6
        else R.choice([f"({a}) and ({co(vs, d-1)})", f"({a}) or ({co(vs, d-1)})", f"not ({a})"])
    )


def program():
    s, fs = [], []
    for i in range(R.randint(1, 3)):
        ps = [(f"p{j}", R.choice(T)) for j in range(R.randint(1, 3))]
        r = R.choice(T)
        vs = list(ps)
        s.append(f"f{i}({', '.join(f'{n}: {t}' for n, t in ps)}) -> {r}:")
        for j in range(R.randint(1, 5)):
            t = R.choice(T)
            v = f"v{j}"
            k = R.random()
            if k < 0.5:
                s.append(f"    var {v}: {t} = {ex(t, vs, 2)}")
                vs.append((v, t))
            elif k < 0.7 and any(n[0] == "v" for n, _ in vs):
                n, t = R.choice([x for x in vs if x[0][0] == "v"])
                s += [
                    f"    for k{j} in 0..<{R.randint(1, 6)}:",
                    f"        if {co(vs, 1)}: {R.choice(['break', 'continue'])}",
                    f"        {n} = {ex(t, vs, 1)}",
                ]
            else:
                s += [f"    if {co(vs, 1)}: return {ex(r, vs, 1)}"]
        s.append("    " + ex(r, vs, 2))
        fs.append((f"f{i}", ps))
    for n, ps in fs:
        for _ in range(3):
            s.append(f"print({n}({', '.join(lit(t) for _, t in ps)}))")
    return "\n".join(s) + "\n"


n = 400 if not QUICK else 40
fine = stopped = 0
wrong = []
for i in range(n):
    s = program()
    r, why = outcome(write(s))
    if not r or (r[2] and not re.search(r"does not fit|divides by zero", r[1])):
        wrong.append((s, why or r))
    elif r[2]:
        stopped += 1
    else:
        fine += 1
check(
    f"{n} random programs run, or stop themselves for a reason",
    not wrong,
    f"{fine} finished, {stopped} stopped themselves",
)
[print(w[0], w[1]) for w in wrong[:1]]

if __name__ == "__main__":
    finish()
