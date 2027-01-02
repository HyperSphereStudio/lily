"""Random programs with lists of lists, trees, and values changed deep inside, compared with the same program in Python. There, as here,
a list is shared by everybody who has it; a plain type of Lily is a value, so Python makes a new N whenever one gets another name or place."""

import random
import subprocess
import sys
import tempfile

LILY = """type N:
    g: Array[Array[Int]]
    kids: Array[N]
    n: Int
rows(x: Array[Array[Int]]) -> Array[Array[Int]] = x
pick(xs: Array[T], i: Int, other: T) -> T = if length(xs) == 0: other else: xs[i % length(xs)]
"""
PY = """import copy, sys
sys.setrecursionlimit(9000)
def D(x): return N(x.g, x.kids, x.n) if isinstance(x, N) else x
C = copy.deepcopy
class N:
    def __init__(s, g, kids, n): s.g, s.kids, s.n = g, kids, n
    def __repr__(s): return f"N(g: {s.g}, kids: {s.kids}, n: {s.n})"
    def __eq__(s, o): return repr(s) == repr(o)
def pick(xs, i, other): return D(other) if len(xs) == 0 else D(xs[i % len(xs)])
def walk(x, steps):
    for k in steps: x = getattr(x, k) if isinstance(k, str) else x[k]
    return x
def change(root, steps, new):  # the place first, then the new value, and then it goes there
    at = []
    for k in steps: at.append(k if isinstance(k, str) else k % len(walk(root, at)))
    v = D(new(D(walk(root, at))))
    if not at: return v
    x = walk(root, at[:-1])
    if isinstance(at[-1], str): setattr(x, at[-1], v)
    else: x[at[-1]] = v
    return root
def more(root, steps, new):
    at = []
    for k in steps: at.append(k if isinstance(k, str) else k % len(walk(root, at)))
    v = D(new())
    walk(root, at).append(v)
def show(*xs):
    try: s = " ".join("true" if x is True else "false" if x is False else str(x) for x in xs)
    except RecursionError: sys.exit(7)  # a list that is inside itself
    if len(s) > 20000 or "..." in s: sys.exit(7)  # a list inside itself, here too
    print(s)
"""
PART = {
    "G": [("[]", "L")],
    "N": [(".g", "G"), (".kids", "K"), (".n", "I")],
    "K": [("[]", "N")],
    "L": [("[]", "I")],
    "I": [],
}
ELEM = {"G": "L", "K": "N", "L": "I"}
NAME = {"I": "Int", "L": "Array[Int]", "G": "Array[Array[Int]]", "K": "Array[N]", "N": "N"}


def program(r):
    lily, py, count, muts, funs = [LILY], [PY], [0], [], []

    def fresh():
        count[0] += 1
        return f"v{count[0]}"

    def place(vs, want, most=5):  # a path from one of vs to something of type want, and what must hold for it to exist
        for _ in range(30):
            if not vs:
                return None
            v, t = r.choice(vs)
            a = b = v
            ga, gb, steps = [], [], []
            for _ in range(r.randint(0, most)):
                if not PART[t]:
                    break
                p, u = r.choice(PART[t])
                if p == "[]":
                    k = r.randint(0, 5)
                    steps.append(k)
                    ga.append(f"length({a}) > 0")
                    gb.append(f"len({b}) > 0")
                    a, b = f"{a}[{k} % length({a})]", f"{b}[{k} % len({b})]"
                else:
                    a, b = a + p, b + p
                    steps.append(p[1:])
                t = u
            if t == want:
                return a, steps, ga, gb, v
        return None

    def value(vs, t, d=0):
        k = r.random()
        own = [v for v, u in vs if u == t]
        if own and k < 0.35:
            v = r.choice(own)
            return v, v
        if t == "I":
            some = [v for v, u in vs if u in ELEM]
            if some and k < 0.6:
                v = r.choice(some)
                return f"length({v})", f"len({v})"
            return (str(r.randint(0, 9)),) * 2
        if k < 0.55 and d < 2:
            up = [(v, u) for v, u in vs if ELEM.get(u) == t]
            if up:
                v, _ = r.choice(up)
                o = value(vs, t, d + 1)
                i = r.randint(0, 5)
                return f"pick({v}, {i}, {o[0]})", f"pick({v}, {i}, {o[1]})"
        if k < 0.7 and d < 2:
            inside = [(v, p) for v, u in vs if u == "N" for p, w in PART["N"] if w == t]
            if inside:
                v, p = r.choice(inside)
                return v + p, v + p
        fs = [f for f, ts, u in funs if u == t]
        if fs and k < 0.8 and d < 2:
            f = r.choice(fs)
            ts = next(ts for g, ts, _ in funs if g == f)
            xs = [value(vs, w, d + 1) for w in ts]
            xs = [(x, f"D({y})") for x, y in xs]
            return f"{f}({', '.join(x[0] for x in xs)})", f"{f}({', '.join(x[1] for x in xs)})"
        if t == "N":
            g, ks, n = value(vs, "G", d + 1), value(vs, "K", d + 1) if d < 2 else ("[]", "[]"), value(vs, "I", d + 1)
            return f"N({g[0]}, {ks[0]}, {n[0]})", f"N({g[1]}, {ks[1]}, {n[1]})"
        xs = [value(vs, ELEM[t], d + 1) for _ in range(r.randint(0, 3) if d < 3 else 0)]
        if not xs:
            return f"none_{t}()", "[]"
        return ("rows([" if t == "G" else "[") + ", ".join(x[0] for x in xs) + (
            "])" if t == "G" else "]"
        ), "[" + ", ".join(f"D({x[1]})" for x in xs) + "]"

    def body(vs, ms, tab, back, depth=0):
        vs, ms = list(vs), list(ms)
        for _ in range(r.randint(2, 5)):
            t0 = "    " * tab
            k = r.random()
            t = r.choice("LGNK")

            def put(a, b, ga=(), gb=()):
                if ga:
                    lily.append(f"{t0}if {' and '.join(ga)}: {a}")
                    py.append(f"{t0}if {' and '.join(gb)}: {b}")
                else:
                    lily.append(t0 + a)
                    py.append(t0 + b)

            if k < 0.2:
                v = fresh()
                a = value(vs, t)
                if r.random() < 0.3:
                    a = f"copy({a[0]})", f"C({a[1]})"
                put(f"var {v}: {NAME[t]} = {a[0]}", f"{v} = D({a[1]})")
                vs.append((v, t))
                ms.append((v, t))
            elif k < 0.36:
                v = fresh()
                a = value(vs, t)
                if r.random() < 0.3:
                    a = f"copy({a[0]})", f"C({a[1]})"
                put(f"{v} = {a[0]}", f"{v} = D({a[1]})")
                vs.append((v, t))
            elif k < 0.56 and (p := place(vs, t if k < 0.5 else "I")) and (p[2] or (p[4], dict(vs)[p[4]]) in ms) and p[0] != p[4] * (k >= 0.5):
                a = value(vs, t if k < 0.5 else "I")
                put(f"{p[0]} = {a[0]}", f"{p[4]} = change({p[4]}, {p[1]}, lambda _: {a[1]})", p[2], p[3])
            elif k < 0.72 and (p := place(vs, t := r.choice("LGK"))):
                a = value(vs, ELEM[t])
                put(f"add({p[0]}, {a[0]})", f"more({p[4]}, {p[1]}, lambda: {a[1]})", p[2], p[3])
            elif k < 0.8 and muts:
                f, t, u = r.choice(muts)
                p = place(ms, t)
                if p:
                    a = value([x for x in vs if x[0] != p[4]], u)
                    put(f"{f}(var {p[0]}, {a[0]})", f"{p[4]} = change({p[4]}, {p[1]}, lambda x: {f}(x, D({a[1]})))", p[2], p[3])
            elif k < 0.88 and depth < 2:
                m = r.randint(1, 4)
                i = fresh()
                lily.append(f"{t0}for {i} in 0..<{m}:")
                py.append(f"{t0}for {i} in range({m}):")
                body(vs + [(i, "I")], ms, tab + 1, back, depth + 1)
            elif k < 0.93 and back:
                a = value(vs, back)
                c = value(vs, "I")
                put(f"if {c[0]} % 3 == 1: return {a[0]}", f"if {c[1]} % 3 == 1: return D({a[1]})")
            else:
                xs = [value(vs, r.choice("ILGNK")) for _ in range(2)]
                put(f"print({', '.join(x[0] for x in xs)})", f"show({', '.join(x[1] for x in xs)})")
        v = fresh()
        lily.append(f"{'    ' * tab}{v} = 0")
        py.append(f"{'    ' * tab}{v} = 0")
        return vs

    for t in "LGK":
        lily.append(f"none_{t}() -> {NAME[t]}:\n    var x: {NAME[t]} = []\n    x")
    for i in range(r.randint(1, 3)):
        t, u = r.choice("LGNK"), r.choice("ILGN")
        f = f"m{i}"
        lily.append(f"{f}(a: var {NAME[t]}, b: {NAME[u]}):")
        py.append(f"def {f}(a, b):")
        body([("a", t), ("b", u)], [("a", t)], 1, None)
        py.append("    return a")
        muts.append((f, t, u))
    for i in range(r.randint(1, 3)):
        ts, u = [r.choice("ILGNK") for _ in range(2)], r.choice("LGNK")
        f = f"f{i}"
        lily.append(f"{f}(a: {NAME[ts[0]]}, b: {NAME[ts[1]]}) -> {NAME[u]}:")
        py.append(f"def {f}(a, b):")
        vs = body([("a", ts[0]), ("b", ts[1])], [], 1, u)
        a = value(vs, u)
        lily.append(f"    {a[0]}")
        py.append(f"    return D({a[1]})")
        funs.append((f, ts, u))
    vs = body([], [], 0, None)
    vs = body(vs, [], 0, None)
    for v, _ in vs[-6:]:
        lily.append(f"print({v}, {v} == {v})")
        py.append(f"show({v}, {v} == {v})")
    return "\n".join(lily) + "\n", "\n".join(py) + "\n"


def main(lily, count=150, seed=1):
    r = random.Random(seed)
    bad = done = 0
    d = tempfile.mkdtemp()
    quick = {"capture_output": True, "text": True, "timeout": 60}
    sh = lambda *a: subprocess.run(a, **quick)
    while done < count:
        a, b = program(r)
        open(f"{d}/a.lil", "w").write(a)
        open(f"{d}/a.py", "w").write(b)
        try:
            p = subprocess.run(["python3", "-I", f"{d}/a.py"], capture_output=True, text=True, timeout=5)
        except subprocess.TimeoutExpired:
            continue
        if p.returncode == 7:
            continue  # it grew too large to be of use
        done += 1
        q = sh(lily, "run", f"{d}/a.lil")
        got = [q.stdout if not q.returncode else q.stderr]
        t = sh(lily, "core", f"{d}/a.lil")
        open(f"{d}/c.lil", "w").write(t.stdout)
        got.append(sh(lily, "run", f"{d}/c.lil").stdout)
        if p.returncode or any(g != p.stdout for g in got):
            bad += 1
            if bad == 1:
                print(
                    a,
                    p.stderr[-300:],
                    "PYTHON",
                    p.stdout[:600],
                    *["GOT " + g[:600] for g in got if g != p.stdout],
                    sep="\n",
                )
    return bad, count


if __name__ == "__main__":
    print(
        main(
            sys.argv[1] if len(sys.argv) > 1 else "./lily",
            int(sys.argv[2]) if len(sys.argv) > 2 else 150,
            int(sys.argv[3]) if len(sys.argv) > 3 else 1,
        )
    )
