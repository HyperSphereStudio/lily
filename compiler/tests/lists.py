"""Random programs that make, grow, keep, drop and give back lists, compared with the same program in Python.
Lists are where memory mistakes would hide, so they run in the build that checks every step in memory."""

import random, subprocess, sys, tempfile


def program(r):
    lily, py, fns = (
        ["type B:\n    xs: Array[Int]\n    n: Int"],
        ["import copy", "class B:\n    def __init__(s, xs, n): s.xs, s.n = list(xs), n"],
        [],
    )

    def num(names, d=0):
        k = r.random()
        if d > 2 or k < 0.35:
            return (str(r.randint(0, 9)),) * 2
        if k < 0.7 and names["n"]:
            v = r.choice(names["n"])
            return v, v
        if k < 0.85 and names["l"]:
            v = r.choice(names["l"])
            return f"length({v})", f"len({v})"
        if names["l"] and k < 0.93:
            v = r.choice(names["l"])
            return f"sum({v})", f"sum({v})"
        a, b = num(names, d + 1), num(names, d + 1)
        o = r.choice("+-")
        return f"({a[0]} {o} {b[0]})", f"({a[1]} {o} {b[1]})"

    def lst(names, d=0):
        k = r.random()
        short = lambda: (lambda a: (f"(({a[0]}) % 7)", f"(({a[1]}) % 7)"))(num(names, 1))
        if names["b"] and k < 0.12:
            v = r.choice(names["b"])
            return f"{v}.xs", f"list({v}.xs)"
        if fns and k < 0.35 and d < 2:
            f = r.choice(fns)
            a, b = lst(names, d + 1), num(names)
            return f"{f}({a[0]}, {b[0]})", f"{f}({a[1]}, {b[1]})"
        if names["l"] and k < 0.5:
            v = r.choice(names["l"])
            e = num({"n": names["n"] + ["x"], "l": names["l"], "b": names["b"]})
            return f"(for x in {v}: {e[0]})", f"[{e[1]} for x in {v}]"
        if names["l"] and k < 0.65:
            v = r.choice(names["l"])
            return f"filter(x => x % 2 == 0, {v})", f"[x for x in {v} if x % 2 == 0]"
        if k < 0.8:
            a, b = short(), num(names)
            return f"fill({b[0]}, {a[0]})", f"[{b[1]}] * {a[1]}"
        xs = [num(names, 1) for _ in range(r.randint(1, 4))]
        return "[" + ", ".join(x[0] for x in xs) + "]", "[" + ", ".join(x[1] for x in xs) + "]"

    def body(names, grows, depth, tab, back):
        names = {k: list(v) for k, v in names.items()}
        n = r.randint(1, 4)
        for i in range(n):
            k = r.random()
            v = f"v{count[0]}"
            count[0] += 1
            t = "    " * tab
            if k < 0.3:
                a = lst(names)
                lily.append(f"{t}{v} = {a[0]}")
                py.append(f"{t}{v} = {a[1]}")
                names["l"].append(v)
            elif k < 0.36:
                a, b = lst(names), num(names)
                w = r.choice(["", "var "])
                lily.append(f"{t}{w}{v} = B({a[0]}, {b[0]})")
                py.append(f"{t}{v} = B({a[1]}, {b[1]})")
                names["b"].append(v)
                names["vb"] = names["vb"] + [v] if w else names["vb"]
            elif k < 0.42 and names["vb"]:
                w = r.choice(names["vb"])
                a, b = lst(names), num(names)
                q = r.random()
                if q < 0.4:
                    lily.append(f"{t}{w} = B({a[0]}, {b[0]})")
                    py.append(f"{t}{w} = B({a[1]}, {b[1]})")
                elif q < 0.6:
                    lily.append(f"{t}{w}.xs = {a[0]}")
                    py.append(f"{t}{w}.xs = {a[1]}")
                else:
                    lily.append(f"{t}if length({w}.xs) > 0: {w}.xs[({b[0]}) % length({w}.xs)] = ({b[0]}) % 1000")
                    py.append(f"{t}if len({w}.xs) > 0: {w}.xs[({b[1]}) % len({w}.xs)] = ({b[1]}) % 1000")
            elif k < 0.46 and names["l"]:
                a = lst(names)
                w = r.choice(names["l"])
                lily.append(f"{t}{v} = copy({w})")
                py.append(f"{t}{v} = list({w})")
                names["l"].append(v)
            elif k < 0.5 and grows:
                g, a = r.choice(grows), lst(names)
                lily.append(f"{t}{g} = {a[0]}")
                py.append(f"{t}{g} = {a[1]}")
            elif k < 0.56:
                lily.append(f"{t}var {v}: Array[Int] = []")
                py.append(f"{t}{v} = []")
                names["l"].append(v)
                grows = grows + [v]
            elif k < 0.64 and grows:
                g, a = r.choice(grows), num(names)
                lily.append(f"{t}add({g}, ({a[0]}) % 1000)")
                py.append(f"{t}{g}.append(({a[1]}) % 1000)")
            elif k < 0.8 and depth < 2:
                m = r.randint(1, 12)
                lily.append(f"{t}for {v} in 0..<{m}:")
                py.append(f"{t}for {v} in range({m}):")
                inner = {"n": names["n"] + [v], "l": names["l"], "b": names["b"], "vb": names["vb"]}
                if r.random() < 0.5:
                    a = num(inner)
                    w = r.choice(["break", "continue"])
                    lily.append(f"{t}    if ({a[0]}) % 5 == 1: {w}")
                    py.append(f"{t}    if ({a[1]}) % 5 == 1: {w}")
                body(inner, grows, depth + 1, tab + 1, back)
            elif k < 0.9 and back:
                a, c = lst(names), num(names)
                lily.append(f"{t}if ({c[0]}) % 3 == 1: return {a[0]}")
                py.append(f"{t}if ({c[1]}) % 3 == 1: return {a[1]}")
            else:
                a = num(names)
                lily.append(f"{t}{v} = ({a[0]}) % 1000")
                py.append(f"{t}{v} = ({a[1]}) % 1000")
                names["n"].append(v)
        if grows and depth:
            g, a = r.choice(grows), num(names)
            lily.append(f"{'    ' * tab}add({g}, ({a[0]}) % 1000)")
            py.append(f"{'    ' * tab}{g}.append(({a[1]}) % 1000)")
        return names

    count = [0]
    for i in range(r.randint(1, 4)):
        f = f"f{i}"
        lily.append(f"{f}(xs: Array[Int], n: Int) -> Array[Int]:")
        py.append(f"def {f}(xs, n):")
        names = body({"n": ["n"], "l": ["xs"], "b": [], "vb": []}, [], 0, 1, True)
        a = lst(names)
        lily.append(f"    {a[0]}")
        py.append(f"    return {a[1]}")
        fns.append(f)
    for i in range(4):
        a = lst({"n": [], "l": [], "b": [], "vb": []})
        f = r.choice(fns)
        n = r.randint(0, 20)
        lily.append(f"print({f}({a[0]}, {n}))")
        py.append(f"print({f}({a[1]}, {n}))")
    return "\n".join(lily) + "\n", "\n".join(py) + "\n"


def main(lily, count=150, seed=1):
    r = random.Random(seed)
    bad = 0
    d = tempfile.mkdtemp()
    sh = lambda *a: subprocess.run(a, capture_output=True, text=True, timeout=120)
    for i in range(count):
        a, b = program(r)
        open(f"{d}/a.lil", "w").write(a)
        open(f"{d}/a.py", "w").write(b)
        p = sh("python3", "-I", f"{d}/a.py")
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
    print(main(sys.argv[1] if len(sys.argv) > 1 else "./lily", int(sys.argv[2]) if len(sys.argv) > 2 else 150))
