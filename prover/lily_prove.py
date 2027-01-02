"""Prover for Core. It reads Core text and nothing else: not the source, and not the front end's data.
Whole numbers are exact, as in the machine. Floating point is treated as perfect real numbers, and only in
functions that say `where arithmetic.exact`. "Could not decide" is a refusal.

    lily core pump.lil | python3 lily_prove.py
"""

import os
import sys
import z3

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../grammar"))
from lily_parse import parse, Printer, LilyError

RANGE = {
    f"{s}{b}": ((-(1 << b - 1), (1 << b - 1) - 1) if s == "i" else (0, (1 << b) - 1))
    for s in "iu"
    for b in (8, 16, 32, 64)
}
FLOATS = ("f32", "f64")
EXACT = ("field", ("name", "arithmetic"), "exact")
TIMEOUT = 20000
text = lambda e: Printer().e(e, 0, True)


class Refused(Exception):
    pass


class Val:
    def __init__(s, ty, z, size=None, var=False):
        s.ty, s.z, s.size, s.var = ty, z, size, var


class State:
    def __init__(s, env, pc):
        s.env, s.pc = env, pc

    def fork(s, *more):
        return State(dict(s.env), s.pc + list(more))


def fits(z, t):
    return z3.And(RANGE[t][0] <= z, z <= RANGE[t][1])


def floor_div(a, b):
    return z3.If(b > 0, a / b, (-a) / (-b))


def core_type(t):
    if t[0] == "name" and (t[1] in RANGE or t[1] in FLOATS or t[1] == "Bool"):
        return t[1]
    if t[0] == "index" and t[1] == ("name", "Array") and len(t[2]) == 2:
        return ("Array", core_type(t[2][0]))
    raise Refused(f"type '{text(t)}' is not a Core type")


INFIX = {
    "add": "+",
    "sub": "-",
    "mul": "*",
    "div": "/",
    "mod": "%",
    "eq": "==",
    "ne": "!=",
    "lt": "<",
    "le": "<=",
    "gt": ">",
    "ge": ">=",
}


class Function:
    def __init__(s, d):
        _, _, head, ret, where, body = d
        s.name = head[1][1]
        s.params = []
        for p in head[2]:
            var = p[2][0] == "unary"
            t = p[2][2] if var else p[2]
            s.params.append((p[1], core_type(t), t[2][1] if t[0] == "index" else None, var))
        s.result, s.result_type, s.body = ret[1], core_type(ret[2]), body[1]
        uses = lambda e: e == ("name", s.result) or isinstance(e, (tuple, list)) and any(uses(x) for x in e)
        s.exact = EXACT in where
        where = [w for w in where if w != EXACT]
        s.promises = [w for w in where if uses(w)]
        s.needs = [w for w in where if not uses(w)]


class Prover:
    def __init__(s, fns, fn):
        s.fns, s.fn, s.n, s.count, s.said = fns, fn, 0, 0, {}

    def no(s, msg):
        raise Refused(f"{s.fn.name}: {msg}")

    def say(s, a):
        return s.said.get(a[1], a[1]) if a[0] == "name" else text(a)

    def wrap(s, a):
        t = s.say(a)
        return f"({t})" if " " in t and not t.endswith(")") else t

    def allow(s, t):
        if (t[1] if isinstance(t, tuple) else t) in FLOATS and not s.fn.exact:
            s.no(
                "uses floating point, so it must say 'where arithmetic.exact': the proof treats these numbers as perfect"
            )
        return t

    def fresh(s, name, ty):
        s.n += 1
        tag = f"{name}!{s.n}"
        el = ty[1] if isinstance(ty, tuple) else ty
        sort = z3.BoolSort() if el == "Bool" else z3.RealSort() if el in FLOATS else z3.IntSort()
        if isinstance(ty, tuple):
            a, k = z3.Array(tag, z3.IntSort(), sort), z3.Int("k")
            return a, [z3.ForAll([k], fits(a[k], el))] if el in RANGE else []
        v = z3.Const(tag, sort)
        return v, [fits(v, el)] if el in RANGE else []

    def prove(s, st, goal, msg):
        s.count += 1
        sol = z3.Solver()
        sol.set("timeout", TIMEOUT)
        sol.add(*st.pc, z3.Not(goal))
        r = sol.check()
        if r == z3.unsat:
            st.pc.append(goal)
            return
        ex = ""
        if r == z3.sat:
            m = sol.model()
            ex = ", ".join(
                f"{n} = {m.eval(v.z, model_completion=True)}"
                for n, v in st.env.items()
                if not isinstance(v.ty, tuple) and n[0] != "_"
            )
        s.no(f"cannot prove that {msg}" + (f"\n    for example when {ex}" if ex else ""))

    # --- conditions, read as plain mathematics
    def math(s, e, env):
        k = e[0]
        if k == "num":
            t = e[1].replace("_", "")
            return z3.RealVal(t) if "." in t or "e" in t and not t.startswith("0x") else z3.IntVal(int(t, 0))
        if k == "name":
            if e[1] in ("true", "false"):
                return z3.BoolVal(e[1] == "true")
            if e[1] not in env:
                s.no(f"a condition uses '{e[1]}', which is not defined here")
            return env[e[1]].z
        if k == "unary" and e[1] == "-":
            return -s.math(e[2], env)
        if k == "not":
            return z3.Not(s.math(e[1], env))
        if k == "binary" and e[1] in ("and", "or"):
            return (z3.And if e[1] == "and" else z3.Or)(s.math(e[2], env), s.math(e[3], env))
        if k == "call" and e[1] == ("name", "div") and len(e[2]) == 2:
            return floor_div(s.math(e[2][0], env), s.math(e[2][1], env))
        if k == "binary" and e[1] in "+-*/%":
            a, b = s.math(e[2], env), s.math(e[3], env)
            if e[1] in "/%":
                if z3.is_real(a) or z3.is_real(b):
                    if e[1] == "/":
                        return (z3.ToReal(a) if z3.is_int(a) else a) / b
                    s.no(f"'{text(e)}' needs whole numbers")
                q = floor_div(a, b)
                return q if e[1] == "/" else a - b * q
            return a + b if e[1] == "+" else a - b if e[1] == "-" else a * b
        if k == "compare":
            vs = [s.math(x, env) for x in e[2]]
            f = {
                "==": lambda a, b: a == b,
                "!=": lambda a, b: a != b,
                "<": lambda a, b: a < b,
                "<=": lambda a, b: a <= b,
                ">": lambda a, b: a > b,
                ">=": lambda a, b: a >= b,
            }
            return z3.And(*[f[o](a, b) for o, a, b in zip(e[1], vs, vs[1:])])
        if k == "index" and len(e[2]) == 1 and e[1][0] == "name" and e[1][1] in env:
            return env[e[1][1]].z[s.math(e[2][0], env)]
        if k == "field" and e[2] == "length" and e[1][0] == "name" and e[1][1] in env:
            return env[e[1][1]].size
        if k == "for all":
            sub, ks, rng = dict(env), [], []
            for names, over in e[1]:
                if not over or over[0] != "binary" or over[1] not in ("..<", ".."):
                    s.no(f"'{text(e)}' needs a range such as 0..<n")
                lo, hi = s.math(over[2], sub), s.math(over[3], sub)
                for n in names:
                    s.n += 1
                    v = z3.Int(f"{n[1]}!{s.n}")
                    ks.append(v)
                    sub[n[1]] = Val("Int", v)
                    rng += [lo <= v, v < hi if over[1] == "..<" else v <= hi]
            return z3.ForAll(ks, z3.Implies(z3.And(*rng), z3.And(*[s.math(b[1], sub) for b in e[2][1]])))
        s.no(f"a condition cannot use '{text(e)}'")

    # --- operands and operations
    def atom(s, a, want, st):
        if a[0] == "num" or a[0] == "unary" and a[1] == "-" and a[2][0] == "num":
            v = s.math(a, {})
            if want in RANGE and z3.is_int(v):
                s.prove(st, fits(v, want), f"'{text(a)}' fits in {want}")
                return Val(want, v)
            if want in FLOATS:
                return Val(want, z3.ToReal(v) if z3.is_int(v) else v)
            s.no(f"Core error: '{text(a)}' is not a value of type {want}")
        if a[0] != "name":
            s.no(f"Core error: '{text(a)}' is not a name or a number")
        if a[1] in ("true", "false"):
            v = Val("Bool", z3.BoolVal(a[1] == "true"))
        elif a[1] not in st.env:
            s.no(f"Core error: '{a[1]}' is not defined here")
        else:
            v = st.env[a[1]]
        if want is not None and v.ty != want:
            s.no(f"Core error: '{a[1]}' has type {v.ty}, not {want}")
        return v

    def value(s, e, want, st):
        """Runs one operation: returns its value and how to describe it."""
        if e[0] != "call":
            v = s.atom(e, want, st)
            return Val(want, v.z, v.size), s.say(e)
        f, args = e[1], e[2]
        inside = lambda: ", ".join(s.say(a) for a in args)
        if f[0] == "field" and f[1][0] == "name":
            t, op = f[1][1], f[2]
            core_type(("name", t))
            s.allow(t)
            num = t in RANGE or t in FLOATS
            result, say = t, f"{t}({inside()})"
            if op.startswith("from_") and num and len(args) == 1:
                o = op[5:]
                a = s.atom(args[0], o, st)
                s.allow(o)
                if o in FLOATS and t in RANGE or o == "Bool":
                    s.no(f"Core error: no operation '{text(f)}'")
                z = z3.ToReal(a.z) if o in RANGE and t in FLOATS else a.z
            elif (
                op in ("add", "sub", "mul", "div", "mod", "neg", "sqrt")
                and num
                and not (op == "mod" and t in FLOATS)
                and not (op == "sqrt" and t in RANGE)
            ):
                xs = [s.atom(a, t, st).z for a in args]
                if len(xs) != (1 if op in ("neg", "sqrt") else 2):
                    s.no(f"Core error: '{text(e)}' has the wrong number of values")
                say = (
                    f"-{s.wrap(args[0])}"
                    if op == "neg"
                    else f"sqrt({inside()})" if op == "sqrt" else f"{s.wrap(args[0])} {INFIX[op]} {s.wrap(args[1])}"
                )
                if op in ("div", "mod"):
                    s.prove(st, xs[1] != 0, f"'{s.say(args[1])}' is never zero in '{say}'")
                if op == "sqrt":
                    s.prove(st, xs[0] >= 0, f"'{s.say(args[0])}' is never negative in '{say}'")
                    z, _ = s.fresh("root", t)
                    st.pc += [z >= 0, z * z == xs[0]]
                elif op == "neg":
                    z = -xs[0]
                else:
                    a, b = xs
                    z = (
                        a + b
                        if op == "add"
                        else (
                            a - b
                            if op == "sub"
                            else (
                                a * b
                                if op == "mul"
                                else (
                                    a / b
                                    if t in FLOATS
                                    else floor_div(a, b) if op == "div" else a - b * floor_div(a, b)
                                )
                            )
                        )
                    )
            elif op in INFIX and (num or op in ("eq", "ne")) and len(args) == 2:
                a, b = (s.atom(x, t, st).z for x in args)
                result, say = "Bool", f"{s.wrap(args[0])} {INFIX[op]} {s.wrap(args[1])}"
                z = {
                    "eq": lambda: a == b,
                    "ne": lambda: a != b,
                    "lt": lambda: a < b,
                    "le": lambda: a <= b,
                    "gt": lambda: a > b,
                    "ge": lambda: a >= b,
                }[op]()
            elif t == "Bool" and op == "not" and len(args) == 1:
                z = z3.Not(s.atom(args[0], t, st).z)
                say = f"not {s.wrap(args[0])}"
            elif t == "Bool" and op == "and" and len(args) == 2:
                z = z3.And(*[s.atom(a, t, st).z for a in args])
                say = f"{s.wrap(args[0])} and {s.wrap(args[1])}"
            else:
                s.no(f"Core error: no operation '{text(f)}'")
            if result in RANGE:
                s.prove(st, fits(z, result), f"'{say}' fits in {result}")
        elif f == ("name", "load") and len(args) == 2:
            a, i = s.place(args, st)
            result, z, say = a.ty[1], a.z[i.z], f"{s.say(args[0])}[{s.say(args[1])}]"
        elif f == ("name", "length") and len(args) == 1 and isinstance(s.atom(args[0], None, st).ty, tuple):
            result, z, say = "i32", s.atom(args[0], None, st).size, f"{s.say(args[0])}.size"
        elif f[0] == "name" and f[1] in s.fns:
            result, z = s.call(s.fns[f[1]], args, e, st)
            say = f"{f[1]}({inside()})"
        else:
            s.no(f"calls '{text(f)}', which is not proven")
        if result != want:
            s.no(f"Core error: '{text(e)}' gives {result}, not {want}")
        return Val(result, z), say

    def place(s, args, st):
        a, i = s.atom(args[0], None, st), s.atom(args[1], "i32", st)
        if not isinstance(a.ty, tuple):
            s.no(f"Core error: '{text(args[0])}' is not an array")
        s.prove(st, z3.And(0 <= i.z, i.z < a.size), f"'{s.say(args[1])}' is inside '{s.say(args[0])}'")
        return a, i

    def call(s, g, args, e, st):
        if g.exact and not s.fn.exact:
            s.no(f"calls '{g.name}', which was proved with 'where arithmetic.exact', so it must say so too")
        if len(args) != len(g.params) or any(p[3] for p in g.params):
            s.no(f"Core error: '{text(e)}' does not fit '{g.name}'")
        env = {}
        shown = f"{g.name}({', '.join(s.say(a) for a in args)})"
        for a, (n, ty, size, _) in zip(args, g.params):
            v = env[n] = s.atom(a, ty, st)
            if size and size[0] == "name":
                if size[1] in env:
                    s.prove(st, env[size[1]].z == v.size, f"the sizes in '{shown}' agree")
                env[size[1]] = Val("i32", v.size)
            elif size:
                s.prove(st, v.size == s.math(size, {}), f"the sizes in '{shown}' agree")
        for w in g.needs:
            s.prove(st, s.math(w, env), f"'{shown}' meets the requirement '{text(w)}'")
        z, facts = s.fresh(g.result, g.result_type)
        env[g.result] = Val(g.result_type, z)
        st.pc += facts + [s.math(w, env) for w in g.promises]
        return g.result_type, z

    # --- statements: returns [(state, 'next' | 'break' | 'return', value)]
    def run(s, stmts, st):
        live, out = [st], []
        for x in stmts:
            nxt = []
            for q in live:
                for r in s.step(x, q):
                    (nxt if r[1] == "next" else out).append(r[0] if r[1] == "next" else r)
            live = nxt
        return out + [(q, "next", None) for q in live]

    def step(s, x, st):
        k = x[0]
        if k == "declare" and x[5] is not None:
            if x[2] in st.env:
                s.no(f"Core error: '{x[2]}' is defined twice")
            t = s.allow(core_type(x[3]))
            v, say = s.value(x[5], t, st)
            v.var = "var" in x[1]
            st.env[x[2]] = v
            if x[2][0] == "_":
                s.said[x[2]] = say
        elif k == "assign" and x[2] == "=" and x[3][0] == "name":
            old = s.atom(x[3], None, st)
            if not old.var:
                s.no(f"Core error: '{x[3][1]}' cannot change")
            v = s.atom(x[4], old.ty, st)
            st.env[x[3][1]] = Val(v.ty, v.z, v.size, True)
        elif k == "expr" and x[1][0] == "call" and x[1][1] == ("name", "store") and len(x[1][2]) == 3:
            name, i, v = x[1][2]
            a, i = s.place([name, i], st)
            if not a.var:
                s.no(f"Core error: '{name[1]}' cannot change")
            st.env[name[1]] = Val(a.ty, z3.Store(a.z, i.z, s.atom(v, a.ty[1], st).z), a.size, True)
        elif k == "return":
            return [(st, "return", s.atom(x[1], s.fn.result_type, st))]
        elif k == "break":
            return [(st, "break", None)]
        elif k == "expr" and x[1][0] == "if" and len(x[1][1]) == 1:
            ((c, b),) = x[1][1]
            z = s.atom(c, "Bool", st).z
            outer = set(st.env)
            out = s.run(b[1], st.fork(z)) + (
                s.run(x[1][2][1], st.fork(z3.Not(z))) if x[1][2] else [(st.fork(z3.Not(z)), "next", None)]
            )
            for q, _, _ in out:
                q.env = {n: v for n, v in q.env.items() if n in outer}
            return out
        elif k == "while" and x[1] == ("name", "true"):
            return s.loop(x, st)
        else:
            s.no(f"Core error: '{k}' is not a Core statement")
        return [(st, "next", None)]

    def loop(s, x, st):
        shrink = [w for w in x[3] if w[0] == "call" and w[1] == ("name", "shrinks")]
        keep = [w for w in x[3] if w not in shrink]
        if len(shrink) != 1:
            s.no("a loop must say what shrinks on every pass, so that it always ends")
        measure = shrink[0][2][0]
        outer = set(st.env)
        for w in keep:
            s.prove(st, s.math(w, st.env), f"'{text(w)}' holds before the first pass")
        top = st.fork()
        for n in changed(x[2]) & outer:
            v = st.env[n]
            z, facts = s.fresh(n, v.ty)
            top.env[n] = Val(v.ty, z, v.size, True)
            top.pc += facts
        top.pc += [s.math(w, top.env) for w in keep]
        m0 = s.math(measure, top.env)
        out = []
        for q, kind, v in s.run(x[2][1], top):
            q.env = {n: v for n, v in q.env.items() if n in outer}
            if kind == "next":
                for w in keep:
                    s.prove(q, s.math(w, q.env), f"'{text(w)}' holds after every pass")
                s.prove(
                    q,
                    z3.And(m0 >= 0, s.math(measure, q.env) < m0) if z3.is_int(m0) else z3.BoolVal(False),
                    f"'{text(measure)}' shrinks on every pass and never goes below zero",
                )
            else:
                out.append((q, "next" if kind == "break" else kind, v))
        return out

    def check(s):
        env, pc = {}, []
        for n, ty, size, var in s.fn.params:
            s.allow(ty)
            z, facts = s.fresh(n, ty)
            pc += facts
            v = env[n] = Val(ty, z, None, var)
            if size and size[0] == "name":
                if size[1] not in env:
                    c, facts = s.fresh(size[1], "i32")
                    pc += facts + [c >= 0]
                    env[size[1]] = Val("i32", c)
                v.size = env[size[1]].z
            elif size:
                v.size = s.math(size, {})
        s.allow(s.fn.result_type)
        st = State(env, pc)
        st.pc += [s.math(w, env) for w in s.fn.needs]
        sol = z3.Solver()
        sol.set("timeout", TIMEOUT)
        sol.add(*st.pc)
        if sol.check() == z3.unsat:
            s.no("no input can meet its requirements, so a proof would mean nothing")
        for q, kind, v in s.run(s.fn.body, st):
            if kind != "return":
                s.no("Core error: some path does not return")
            q.env = {**q.env, s.fn.result: v}
            for w in s.fn.promises:
                s.prove(q, s.math(w, q.env), f"the promise '{text(w)}' is kept")
        return s.count


def changed(b):
    out = set()

    def walk(x):
        if isinstance(x, tuple) and x:
            if x[0] == "assign":
                out.add(x[3][1])
            if x[0] == "call" and x[1] == ("name", "store"):
                out.add(x[2][0][1])
        if isinstance(x, (tuple, list)):
            [walk(y) for y in x]

    walk(b)
    return out


def calls(x, names):
    if isinstance(x, tuple) and x and x[0] == "call" and x[1][0] == "name" and x[1][1] in names:
        yield x[1][1]
    if isinstance(x, (tuple, list)):
        for y in x:
            yield from calls(y, names)


def check_core(core):
    """name -> (accepted, facts proved or reason, rests on exact arithmetic)"""
    fns = {}
    out = {}
    for d in parse(core)[1]:
        if d[0] != "define" or "proven" not in d[1]:
            continue  # ordinary code, which promises nothing
        try:
            f = Function(d)
            fns[f.name] = f
        except Refused as e:
            out[d[2][1][1]] = (False, str(e), False)

    def reach(n, seen):
        for m in calls(fns[n].body, fns):
            if m not in seen:
                seen.add(m)
                reach(m, seen)
        return seen

    for n, f in fns.items():
        try:
            if n in reach(n, set()):
                raise Refused(f"{n}: calls itself, so its stack use has no fixed limit")
            out[n] = (True, Prover(fns, f).check(), f.exact)
        except Refused as e:
            out[n] = (False, str(e), f.exact)
    for n in fns:
        bad = [m for m in reach(n, set()) if not out[m][0]] if out[n][0] else []
        if bad:
            out[n] = (False, f"{n}: relies on '{bad[0]}', which was refused", fns[n].exact)
    return out


if __name__ == "__main__":
    src = open(sys.argv[1], encoding="utf-8").read() if len(sys.argv) > 1 else sys.stdin.read()
    try:
        res = check_core(src)
    except LilyError as e:
        sys.exit(str(e))
    for n, (ok, info, exact) in res.items():
        print(
            f"proven   {n}  ({info} facts{', assuming exact arithmetic' if exact else ''})"
            if ok
            else f"REFUSED  {info}"
        )
    sys.exit(not all(r[0] for r in res.values()))
