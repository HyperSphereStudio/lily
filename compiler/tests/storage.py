"""How things lie in lists: numbers, and what is made of nothing but numbers, take their true size there. Random programs write and read
every kind of place, and Python says what has to come out. Then the memory is measured."""

import random
import resource
import subprocess

from common import CHECKED, LILY, check, finish, sh, write

R = random.Random(12)
WHOLE = {"i2": 2, "i4": 4, "i8": 8, "i16": 16, "i32": 32, "i64": 64, "u2": 2, "u4": 4, "u8": 8, "u16": 16, "u32": 32, "u64": 64}


def number(t):
    low, high = (-(1 << WHOLE[t] - 1), (1 << WHOLE[t] - 1) - 1) if t[0] == "i" else (0, (1 << WHOLE[t]) - 1)
    return R.choice([low, high, 0, 1, R.randint(low, high)])


class Kind:  # a type, how to write one of its values, and how Lily prints it
    def __init__(s, name, make, parts=None):
        s.name, s.make, s.parts = name, make, parts


def plain(t):
    if t == "Bool":
        return Kind(t, lambda: (lambda b: (b, b))(R.choice(["true", "false"])))
    if t in ("f32", "f64"):
        return Kind(t, lambda: (lambda x: (f"{t}({x})", str(x)))(R.randint(-4000, 4000) / 8))
    return Kind(t, lambda: (lambda n: (f"{t}({n})", str(n)))(number(t)))


def struct(i, kinds):
    def make():
        v = [k.make() for k in kinds]
        return f"S{i}({', '.join(a for a, _ in v)})", [b for _, b in v]

    return Kind(f"S{i}", make, kinds)


def shown(k, v):
    if k.parts is None:
        return v
    return f"{k.name}({', '.join(f'p{i}: {shown(p, x)}' for i, (p, x) in enumerate(zip(k.parts, v)))})"


for turn in range(6):
    kinds = [plain(t) for t in [*WHOLE, "Bool", "f32", "f64"]]
    kinds.append(Kind("Text", lambda: (lambda s: (f'"{s}"', s))(R.choice(["", "a", "häß", "long enough to see"]))))
    lines, body, want = [], [], []
    for i in range(7):
        parts = [R.choice(kinds) for _ in range(R.randint(1, 6))]
        kinds.append(struct(i, parts))
        lines += [f"type S{i}:"] + [f"    p{j}: {p.name}" for j, p in enumerate(parts)]
        lines += [f"swap{i}(x: var S{i}, y: S{i}):", "    x = y"]
    for n, k in enumerate(kinds):
        have = [k.make() for _ in range(R.randint(1, 5))]
        body.append(f"var xs{n}: Array[{k.name}] = [{', '.join(a for a, _ in have)}]")
        have = [b for _, b in have]
        for _ in range(8):
            a, b = k.make()
            at = R.randrange(len(have))
            what = R.randrange(4)
            if what == 0:
                body.append(f"xs{n}[{at}] = {a}")
                have[at] = b
            elif what == 1:
                body.append(f"add(xs{n}, {a})")
                have.append(b)
            elif what == 2 and k.parts:
                body.append(f"swap{k.name[1:]}(var xs{n}[{at}], {a})")
                have[at] = b
            elif k.parts:  # one part, perhaps of a part
                path, t, where = f"xs{n}[{at}]", k, have
                have[at] = b
                body.append(f"{path} = {a}")
                where, j = have, at
                while t.parts:
                    where, j = where[j], R.randrange(len(t.parts))
                    path, t = f"{path}.p{j}", t.parts[j]
                a, b = t.make()
                body.append(f"{path} = {a}")
                where[j] = b
        body.append(f"print(length(xs{n}))\nfor x in xs{n}: print(x)")
        want += [str(len(have))] + [shown(k, v) for v in have]
    path = write("\n".join(lines + body) + "\n")
    r = sh(CHECKED, "run", path)
    got = r.stdout.split("\n")[:-1]
    wrong = next((f"{a} and not {b}" for a, b in zip(got, want) if a != b), "")
    check(f"every kind of list holds what was put into it, {turn + 1}", got == want and not r.stderr, wrong + r.stderr[:500])

r = sh(CHECKED, "run", write("""type Near
type Far:
    by: i16
xs: Array[Near or Far] = [Near, Far(-3), Near]
var maybe: Array[i8?] = [i8(5), none]
add(maybe, -128)
maybe[1] = 7
maybe[0] = none
f: Array[Int -> Int] = [x => x + 1, x => x * 10]
print(xs, maybe, for g in f: g(4))
print(bytes([i32(1), i32(-1)]), "b" < "ba", "ä" > "z")
"""))
check("choices, functions and bytes", r.stdout == "[Near, Far(by: -3), Near] [none, 7, -128] [5, 40]\n[1, 0, 0, 0, 255, 255, 255, 255] true true\n", r.stdout + r.stderr)


def most(source):  # the memory of the whole program, in MB
    path = write(source)
    r = subprocess.run(["python3", "-c", "import resource, subprocess, sys; subprocess.run(sys.argv[1:], check=True); print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss // 1024)", LILY, "run", path], capture_output=True, text=True, timeout=300)
    return int(r.stdout.split()[-1]) if r.returncode == 0 else 10**6


empty = most("print(1)\n")
for t, bytes_each in ("i8", 1), ("Bool", 1), ("f32", 4), ("i64", 8):
    v = "true" if t == "Bool" else f"{t}(1)"
    took = most(f"xs = fill({v}, 40000000)\nprint(length(xs))\n") - empty
    check(f"40 million {t} take {40 * bytes_each} MB and hardly more", took < 40 * bytes_each * 1.1 + 12, f"{took} MB")

if __name__ == "__main__":
    finish()
