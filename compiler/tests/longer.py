"""lily longer: every step is taken, one after the other, until nothing is left to unfold. After each of them the program has to print the
same as before. And what came out can be made short again by lily shorter."""

import glob
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor

from common import CHECKED, LILY, check, finish, sh, write

DENSE = r"""use statistics
xs = [3, 1, 2, 4]
ys = [10, 20, 30, 40]
halves = [0.5, 1.5]
print(sum(xs[xs .% 2 .== 0] .^ 2))  # all of it in one line
print(xs .* ys .+ 1, sqrt.(halves))
total = sum(xs)
all = sum(halves)
n = count(xs .> 2)
any = some(x => x > 3, xs)
fine = every(x => not (x > 9), xs)
big = filter(x => x > 1, xs)
squares = for x in xs: x^2
var more: Int = 1
more += 2 * 3
more *= 1 + 1
type P:
    age: Int
    size: Real
ps = [P(4, 1.5), P(2, 2.5)]
ages = map(.age, ps)
twice(x) = 2 * x
hello(name: Text) = print("hello {name}")
hello("you")
two(t: Text) = "{repeat(t, 2) + "#"} # \{"  # a remark
print(two("a"))
positive(x: Int) -> Bool = x > 0
hasbig(us: Array[Int]) -> Bool = some(u => u > 3, us)
allbig(us: Array[Int]) -> Bool = every(u => u > 3, us)
largest(us: Array[Int]) -> Array[Int] = us[us .> mean(us)]
print(twice(2), twice(1.5), positive(3), hasbig(xs), allbig(xs), largest(xs), ages)
print(fold(+, xs, 0), accumulate(*, xs), xs |> sort |> sum, map(twice, xs))
var a = 1
var b = 2
(a, b) = (b, a)
print(a, b)
for (i, x) in enumerate(xs): print(i, x)
for (i, x) in enumerate(ys):
    if i > 1: more += x
for y in filter(y => y > 10, ys): print(y)
if some(y => y > 30, ys): print("yes")
var list = [1, 2]
list .+= 1
print(list, total, all, n, any, fine, big, squares, more, halves .- mean(halves))
"""
# ---- what has to stay as it is, because there is no longer form that is surely the same
STAYS = [
    "g = [1 2; 3 4]\nprint(g .* 2)\n",  # a grid
    "t = (1, 2)\nprint(t)\n",
    "say(n: Int) -> Int:\n    print(n)\n    n\nprint(say(1), sum([say(2)]))\n",  # the order would change
    "xs = [1]\nif length(xs) > 1 and sum(xs) > 3: print(1)\nprint(xs)\n",  # perhaps it is never worked out
    "print(\"{sum([1, 2])} xs .> 3\")\n",  # a text
]


def steps(path):
    r = sh(CHECKED, "longer", path)
    if r.returncode or r.stderr:
        return None, r.stdout + r.stderr
    found = []
    for part in re.split(r"\n\n(?=lines? \d+(?: to \d+)?: |\d+ places?, )", r.stdout)[:-1]:
        head, *rest = part.split("\n")
        m = re.match(r"lines? (\d+)(?: to (\d+))?: ", head)
        at = rest.index("  is")
        found.append((int(m[1]), int(m[2] or m[1]), [x[4:] for x in rest[:at]], [x[4:] for x in rest[at + 1 :]]))
    return found, r.stdout


def longer(source, step):
    first, last, old, new = step
    lines = source.split("\n")
    room = lines[first - 1][: len(lines[first - 1]) - len(lines[first - 1].lstrip())]
    assert [room + x if x else x for x in old] == lines[first - 1 : last], (old, lines[first - 1 : last])
    return "\n".join(lines[: first - 1] + [room + x if x else x for x in new] + lines[last:])


def outcome(source, file="t.lil"):
    r = sh(LILY, "run", write(source, file))
    return r.returncode, r.stdout, r.stderr


def unfolds(name, source, least=0):
    file = f"longer{abs(hash(name))}.lil"  # several are at work at the same time
    want, taken = outcome(source, file), 0
    while taken < 400:
        found, said = steps(write(source, file))
        if found is None:
            return name, False, said[:600], source
        if not found:
            return name, taken >= least, f"{taken} steps, and the program means the same", source
        new = longer(source, found[-1])
        got = outcome(new, file)
        if got != want:
            return name, False, f"{found[-1]}\n{got[1][-300:]}{got[2][-600:]}", source
        source, taken = new, taken + 1
    return name, False, "it never ends", source


def programs():
    for path in sorted(glob.glob("../examples/*.lil")):
        with open(path) as f:
            source = f.read()
        if outcome(source)[0] == 0:
            yield os.path.basename(path), source


only = [a for a in sys.argv[1:] if a.endswith(".lil")] if __name__ == "__main__" else []
with ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
    jobs = [pool.submit(unfolds, "a program with every short form in it", DENSE, 60)]
    jobs += [pool.submit(unfolds, n, s) for n, s in programs() if not only or n in only]
    for job in jobs:
        name, fine, said, source = job.result()
        check(name, fine, said)
        if job is jobs[0] and fine:
            left = [x for x in (".*", ".>", "|>", "sum(", "filter(", "map(", "some(", "every(", "count(", "+= ", "enumerate") if x in source]
            check("no short form is left in it", not left, f"{left}\n{source}")
            r = sh(CHECKED, "shorter", write(source))
            check("lily shorter knows the way back", r.returncode == 0 and int(re.search(r"(\d+) places", r.stdout)[1]) > 15, r.stdout[-200:] + r.stderr)
for s in STAYS:
    found, said = steps(write(s))
    check(f"leaves {s.splitlines()[-1]!r} alone", found == [], said[:300])
r = sh(CHECKED, "longer", write("xs = [1, 2]\nprint(sum(xs .* 2))\n") + ":2")
check("one line goes all the way down", r.returncode == 0 and "total = total + x * 2" in r.stdout and "4 steps" in r.stdout, r.stdout + r.stderr)
r = sh(CHECKED, "longer", write("print(1)\n") + ":7")
check("a line that is not there", r.returncode == 1 and "no line 7" in r.stderr, r.stdout + r.stderr)
r = sh(CHECKED, "longer", write("x = \n"))
check("a mistake is shown as anywhere else", r.returncode == 1 and ".lil:" in r.stderr and "missing" in r.stderr, r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
