"""Random programs full of try, catch and finally, checked against the same programs written with Python exceptions.
Both the output and the trail of an unhandled failure must match exactly."""

import contextlib, io, os, random, subprocess, sys, tempfile

from common import functions

HEAD = ["type A:", "    x: Int", "type N = C or D(y: Int)", "type B"]
PY = """
class A:
    def __init__(s, x): s.x = x
    def __str__(s): return f"A(x: {s.x})"
class B:
    def __str__(s): return "B"
class C:
    def __str__(s): return "C"
class D:
    def __init__(s, y): s.y = y
    def __str__(s): return f"D(y: {s.y})"
class Failed(Exception): pass
class Fail:
    def __init__(s, v): s.v = v
trail = []
def bad(v, at): trail[:] = [f"failed in {at}"]; return Fail(v)
def again(v, at): trail.append(f"passed on by {at}"); return Fail(v)
def go(r, at):
    if isinstance(r, Fail): trail.append(f"passed on by {at}"); raise Failed(r.v)
    return r
def fn(f):
    def g(p):
        try: return f(p)
        except Failed as e: return Fail(e.args[0])
    return g
"""
KINDS = {"A": ("A",), "B": ("B",), "N": ("C", "D")}


class Gen:
    def __init__(s, r):
        s.r = r
        s.lily = list(HEAD)
        s.py = [PY]
        s.fns = []
        s.n = 0

    def new(s, k="v"):
        s.n += 1
        return f"{k}{s.n}"

    def line(s, d, lily, py):
        s.lily.append("    " * d + lily)
        s.py.append("    " * s.pd + py)

    def both(s, d, t):
        s.line(d, t, t)

    def num(s):
        r = s.r
        v = r.choice(s.vars + ["p"])
        k = r.randint(1, 9)
        return r.choice([str(k), v, f"({v} * {k} + {r.choice(s.vars + ['p'])}) % 23", f"({v} + {k}) % 11"])

    def block(s, d, depth, loop, fin, n=None):
        for _ in range(n or s.r.randint(1, 3)):
            s.stmt(d, depth, loop, fin)

    def at(s):
        return f"{s.name}, line {len(s.lily) + 1}"

    def fail(s):  # a value that is a failure, as (lily, python)
        k = s.r.choice([x for x in s.fails for x in KINDS[x]])
        v = s.num()
        return (f"{k}({v})", f"{k}({v})") if k in "AD" else (k, k + "()")

    def call(s):
        f, fails = s.r.choice(s.fns)
        a = s.num()
        return f"{f}({a})", fails

    def leave(s, d, loop, fin):
        """something that leaves early, always under a condition"""
        s.line(d, f"if {s.cond()}:", f"if {s.cond_same}:")
        s.pd += 1
        r = s.r.random()
        if loop and r < 0.5:
            s.both(d + 1, s.r.choice(["break", "continue"]))
        elif fin:
            s.both(d + 1, f"print({s.num()})")
        elif r < 0.75 or not s.fails:
            v = s.num()
            s.both(d + 1, f"return {v}")
        else:
            at = s.at()
            a, b = s.fail()
            at = f"{s.name}, line {len(s.lily) + 1}"
            s.line(d + 1, f"return {a}", f"return bad({b}, '{at}')")
        s.pd -= 1

    def cond(s):
        s.cond_same = f"({s.num()}) % {s.r.randint(2, 4)} {s.r.choice(['==', '!='])} {s.r.randint(0, 1)}"
        return s.cond_same

    def allowed(s, fails, fin):
        return not fin and set(fails) <= set(s.fails)

    def stmt(s, d, depth, loop, fin):
        r = s.r.random()
        v = s.r.choice(s.vars)
        if depth == 0 or r < 0.12:
            s.both(d, f"print({s.num()}, {s.num()})")
            return
        if r < 0.24:
            s.both(d, f"{v} = {s.num()}")
            return
        if r < 0.42:
            s.leave(d, loop, fin)
            return
        if r < 0.52:
            i = s.new("i")
            k = s.r.randint(1, 4)
            s.line(d, f"for {i} in 0..<{k}:", f"for {i} in range({k}):")
            s.pd += 1
            s.block(d + 1, depth - 1, True, fin)
            s.pd -= 1
            return
        if s.fns and r < 0.62:
            c, fails = s.call()
            if s.allowed(fails, fin):
                at = s.at()
                s.line(d, f"{v} = try {c}", f"{v} = go({c}, '{at}')")
                return
        if s.fns and r < 0.7:  # value catch other
            c, fails = s.call()
            at = s.at()
            o = s.num()
            s.line(d, f"{v} = {c} catch {o}", "try:")
            s.py.append("    " * (s.pd + 1) + f"{v} = go({c}, '{at}')")
            s.py.append("    " * s.pd + "except Failed:")
            s.py.append("    " * (s.pd + 1) + f"{v} = {o}")
            return
        if s.fns and r < 0.8:  # if try f(x, var y) and ...: else:
            c, fails = s.call()
            x, ok = s.new("y"), s.new("ok")
            more = s.r.random() < 0.5
            s.py += [
                "    " * s.pd + "try:",
                "    " * (s.pd + 1) + f"{x} = go({c}, '')",
                "    " * (s.pd + 1) + f"{ok} = True",
                "    " * s.pd + "except Failed:",
                "    " * (s.pd + 1) + f"{ok} = False",
            ]
            test = f"{x} % 2 == {s.r.randint(0, 1)}"
            s.line(
                d,
                f"if try {c[:-1]}, var {x})" + (f" and {test}:" if more else ":"),
                f"if {ok}" + (f" and {test}:" if more else ":"),
            )
            s.pd += 1
            s.both(d + 1, f"print({x})")
            s.block(d + 1, depth - 1, loop, fin)
            s.pd -= 1
            if s.r.random() < 0.6:
                s.both(d, "else:")
                s.pd += 1
                s.block(d + 1, depth - 1, loop, fin)
                s.pd -= 1
            return
        if s.fns:
            s.attempt(d, depth, loop, fin)
        else:
            s.both(d, f"print({s.num()})")

    def attempt(s, d, depth, loop, fin):
        c, fails = s.call()
        arms = []
        rest = list(fails)
        s.r.shuffle(rest)
        for k in list(rest):
            q = s.r.random()
            if q < 0.55:
                arms.append(k)
                rest.remove(k)
            elif k == "N" and q < 0.75:
                arms += ["C", "D"]
                rest.remove(k)
        if rest and (s.r.random() < 0.5 or not s.allowed(rest, fin)):
            arms.append("e")
            rest = []
        last = s.r.random() < 0.5 or not arms
        s.line(d, "try:", "try:")
        base = s.pd
        if last:
            s.pd += 1
            s.py.append("    " * s.pd + "try:")
        s.pd += 1
        s.block(d + 1, depth - 1, loop, fin, 1)
        c2 = c
        at = s.at()
        v = s.r.choice(s.vars)
        s.line(d + 1, f"{v} = {c2}", f"{v} = go({c2}, '{at}')")
        s.block(d + 1, depth - 1, loop, fin)
        s.pd -= 1
        s.py.append("    " * s.pd + "except Failed as failed:")
        e = s.new("e")
        s.py.append("    " * (s.pd + 1) + f"{e} = failed.args[0]")
        s.pd += 1
        for n, k in enumerate(arms):
            w = "if" if n == 0 else "elif"
            if k == "e":
                s.line(d, f"catch {e}:", "if True:" if n == 0 else "else:")
            elif k in "AD":
                x = s.new("x")
                s.line(d, f"catch {k}({x}):", f"{w} isinstance({e}, {k}):")
                s.py.append("    " * (s.pd + 1) + f"{x} = {e}.{'x' if k == 'A' else 'y'}")
            elif k == "N":
                s.line(d, f"catch ({e}: N):", f"{w} isinstance({e}, (C, D)):")
            else:
                s.line(d, f"catch {k}:", f"{w} isinstance({e}, {k}):")
            s.pd += 1
            if (
                k in ("e", "N")
                and not fin
                and s.r.random() < 0.3
                and (k == "N" and "N" in s.fails or k == "e" and set(fails) <= set(s.fails))
            ):
                at = s.at()
                s.line(d + 1, f"return {e}", f"return again({e}, '{at}')")
            else:
                if k in ("e", "N"):
                    s.both(d + 1, f'print("caught", {e})')
                s.block(d + 1, depth - 1, loop, fin)
            s.pd -= 1
        if not arms:
            s.py.append("    " * s.pd + "raise")
        elif arms[-1] != "e":
            s.py.append("    " * s.pd + "else: raise")
        s.pd -= 1
        if last:
            s.pd = base
            t = s.new("t")
            s.line(d, "finally:", "finally:")
            s.pd += 1
            s.py.append("    " * s.pd + f"{t} = list(trail)")
            s.both(d + 1, f'print("last", {s.num()})')
            s.block(d + 1, max(depth - 2, 0), False, True)
            s.py.append("    " * s.pd + f"trail[:] = {t}")
        s.pd = base

    def function(s):
        s.name = s.new("run")
        s.fails = [k for k in KINDS if s.r.random() < 0.5]
        s.pd = 0
        stated = s.r.random() < 0.6 or not s.fails
        s.vars = ["a", "b"]
        say = " -> Int" + "".join(" or " + k for k in s.fails) if stated else ""
        s.line(0, f"{s.name}(p: Int){say}:", f"@fn\ndef {s.name}(p):")
        s.pd = 1
        s.line(1, "var a = p", "a = p")
        s.line(1, "var b = 1", "b = 1")
        for k in s.fails:
            at = f"{s.name}, line {len(s.lily) + 1}"
            x = k if k != "N" else s.r.choice("CD")
            arg = "(p)" if x in "AD" else ""
            s.line(1, f"if p % 7 == {s.r.randint(0, 6)}: return {x}{arg}", "")
            s.py[-1] = (
                f"    if p % 7 == {s.lily[-1].split('== ')[1].split(':')[0]}: return bad({x}{arg or '()'}, '{at}')"
            )
        s.block(1, 3, False, False, s.r.randint(2, 5))
        v = s.num()
        s.both(1, f"return {v}")
        if s.fails:
            s.fns.append((s.name, s.found(s.fails, stated)))

    def found(s, fails, stated):  # an unstated type lists only what the body does, so C alone is not N
        if stated:
            return fails
        return fails if "N" not in fails else None

    def program(s):
        for _ in range(s.r.randint(2, 5)):
            s.function()
            if s.fns and s.fns[-1][1] is None:
                s.fns.pop()  # called only where every failure is caught by name
        s.name, s.pd = "the script", 0
        s.both(0, "print(0)")
        for f, fails in s.fns:
            for p in range(0, 9, 2):
                s.line(0, f"r_{f}_{p} = {f}({p})", f"r = {f}({p}); print(r.v if isinstance(r, Fail) else r)")
                s.lily.append(f"print(r_{f}_{p})")
        if s.fns:
            f, _ = s.r.choice(s.fns)
            p = s.r.randint(0, 20)
            n = len(s.lily) + 1
            s.line(0, f"try {f}({p})", f"r = {f}({p})")
            s.py.append(
                f"if isinstance(r, Fail): raise SystemExit(f't.lil:{n}: {{r.v}}' + ''.join('\\n  ' + x for x in trail[:32]) + (f'\\n  and {{len(trail) - 32}} more steps' if len(trail) > 32 else ''))"
            )
        return "\n".join(s.lily) + "\n", "\n".join(s.py) + "\n"


def expected(py):
    out = io.StringIO()
    end = ""
    with contextlib.redirect_stdout(out):
        try:
            exec(compile(py, "model", "exec"), {"__name__": "model"})
        except SystemExit as e:
            end = str(e) + "\n"
    return out.getvalue(), end


def main(lily, safe, n, seed=3):
    r = random.Random(seed)
    wrong = []
    refused = failed = 0
    tmp = tempfile.mkdtemp()
    run = lambda *a: subprocess.run(a, capture_output=True, text=True, timeout=120, cwd=tmp)
    lily, safe = os.path.abspath(lily), os.path.abspath(safe)
    why = {}
    for i in range(n):
        a, b = Gen(r).program()
        open(f"{tmp}/t.lil", "w").write(a)
        want = expected(b)
        g = run(safe, "run", "t.lil")
        if any(
            x in g.stderr
            for x in (
                "never be reached",
                "can never run",
                "in a way this 'catch' knows",
                "needs no 'try'",
                "does not say so",
            )
        ):
            refused += 1
            m = g.stderr.split("\n")[0].split(": ", 1)[1][:50]
            why[m] = why.get(m, 0) + 1
            continue
        if (g.stdout, g.stderr) != want:
            wrong.append((a, b, want, (g.stdout, g.stderr)))
            continue
        c = run(safe, "core", "t.lil")
        open(f"{tmp}/c.lil", "w").write(c.stdout)
        c2 = run(safe, "core", "c.lil")
        g = run(safe, "run", "c.lil")
        if functions(c2.stdout) - functions(c.stdout) or g.stdout != want[0] or g.stderr != want[1]:
            wrong.append((a, b, "Core reads back", (c2.stderr, g.stderr)))
        failed += bool(want[1])
    return wrong, refused, failed, why


if __name__ == "__main__":
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    wrong, refused, failed, why = main("./lily", "./lily-checked", n, int(sys.argv[2]) if len(sys.argv) > 2 else 3)
    print(
        f"{n} programs: {len(wrong)} wrong, {refused} refused by the compiler, {failed} ended with an unhandled failure",
        why,
    )
    for a, b, w, g in sorted(wrong, key=lambda x: len(x[0]))[:1]:
        print(a, "\n--- want", w, "\n--- got", g)
    sys.exit(bool(wrong))
