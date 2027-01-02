"""lily shorter: every short form it shows is put into the program it came from, and both have to print the same. Again and again,
until it knows nothing shorter, so what one answer gives is understood by the next."""

import glob
import os
import re

from common import CHECKED, LILY, check, finish, sh, write

LONG = r'''xs = [3, 1, 2, 4]
var total = 0
for x in xs:
    total += x * 2 + 1
var all = 0
for x in xs: all += x
var n = 0
for x in xs:
    if x > 1 and x < 4: n += 1
var big: Array[Int] = []
for x in xs:
    if x % 2 == 0:
        add(big, x)
var squares: Array[Int] = []
for i in 0..<5: add(squares, i^2)
squares[0] = 7
var count2 = 1
count2 = count2 + 5
for i in 0..<length(xs):
    print(xs[i])
for i in 0..<length(xs):
    print(i, xs[i] + 1)
double(x: Int) -> Int:
    return x * 2
hasbig(ys: Array[Int]) -> Bool:
    for y in ys:
        if y > 3: return true
    return false
positive(x: Int) -> Bool:
    if x > 0:
        return true
    else:
        return false
type P:
    age: Int
ps = [P(4), P(2)]
roots = for x in xs: sqrt(x)
more = for x in xs: 2 * x + 1
print(total, all, n, big, squares, count2, double(2), hasbig(xs), positive(3))
print(map(x => double(x), xs), map(p => p.age, ps), fold((a, b) => a + b, xs, 0), roots, more)
if positive(1) == true: print("yes")
twolines(t: Text) -> Text:
    return "{t}\n{t}"
print(twolines("a"))
'''
# ---- what has to stay as it is, because the short form would mean something else
STAYS = [
    "xs = [1, 2]\nvar s = 0\nfor x in xs: s += x + s\nprint(s)\n",  # each pass needs the sum so far
    "xs = [1, 2]\nfor i in 0..<length(xs): xs[i] = 5 - xs[i]\nprint(xs)\n",  # the list changes
    "xs = [1, 2]\nvar s = 0.0\nfor x in xs: s += x\nprint(s)\n",  # 3.0, and the sum would be 3
    "xs = [1, 2]\nfor i in 1..<length(xs): print(xs[i])\n",  # not from the start
    "f(x: Int) -> Int:\n    if x > 0: return 1\n    return 0\nprint(f(1))\n",
    "g(x: Int):\n    for i in 1..x: print(i)\ng(2)\n",  # as a value this would make a list
]


def tips(path):
    r = sh(CHECKED, "shorter", path)
    if r.returncode or r.stderr:
        return None, r.stdout + r.stderr
    found = []
    for part in r.stdout.split("\n\n")[:-1]:
        head, *rest = part.split("\n")
        m = re.match(r"lines? (\d+)(?: to (\d+))?: ", head)
        at = rest.index("  is")
        cut = lambda ls: [line[4:] for line in ls]
        found.append((int(m[1]), int(m[2] or m[1]), cut(rest[:at]), cut(rest[at + 1 :])))
    return found, r.stdout


def shortened(source, tip):
    """The program with that one place written shorter, or None if what is shown there is not what the file says to the letter."""
    first, last, old, new = tip
    lines = source.split("\n")
    there = lines[first - 1 : last]
    if old != [line[len(there[0]) - len(there[0].lstrip()) :] for line in there]:  # a part of a line
        if len(old) != 1 or len(new) != 1 or "\n".join(there).count(old[0]) != 1:
            return None
        return source.replace("\n".join(there), "\n".join(there).replace(old[0], new[0]))
    room = there[0][: len(there[0]) - len(there[0].lstrip())]
    return "\n".join(lines[: first - 1] + [room + line for line in new] + lines[last:])


def outcome(source):
    r = sh(LILY, "run", write(source))
    return r.returncode, r.stdout, r.stderr


def settles(name, source, least=0):
    want, steps = outcome(source), 0
    while True:
        found, said = tips(write(source))
        if found is None:
            return check(name, False, said[:400])
        for tip in found:
            new = shortened(source, tip)
            if new is None:
                continue
            got = outcome(new)
            if got != want:
                return check(name, False, f"{tip}\n{got[1][-300:]}{got[2][-300:]}")
            source, steps = new, steps + 1
            break
        else:
            break
    check(name, steps >= least, f"{steps} places, and the program means the same")
    return source


short = settles("a program with every long form in it", LONG, 17)
check("gets much shorter", short and len(short.split()) < 0.75 * len(LONG.split()), short and f"{len(LONG.split())} words, then {len(short.split())}")
for s in STAYS:
    found, said = tips(write(s))
    check(f"leaves {s.splitlines()[-2]!r} alone", found == [], said[:300])
for path in sorted(glob.glob("../examples/*.lil")):
    with open(path) as f:
        source = f.read()
    if outcome(source)[0] == 0:
        settles(os.path.basename(path), source)
r = sh(CHECKED, "shorter", write("x = \n"))
check("a mistake is shown as anywhere else", r.returncode == 1 and ".lil:" in r.stderr and "missing" in r.stderr, r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
