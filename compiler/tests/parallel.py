"""parallel for: the passes run at the same time, and nobody can see that, except on the clock."""

import os
import random
import time

from common import CHECKED, LILY, check, finish, sh, write

CORES = len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count()
ONE = ["taskset", "-c", "0"]  # the same with one processor


def says(name, source, *said):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said) and "Sanitizer" not in r.stderr, r.stdout[:200] + r.stderr[:600])


WORK = """work(n: Int) -> Int:
    var t = 0
    for k in 0..<n % 7 * 60: t += k * n
    t
"""
# ---- the same as the loop without `parallel`, whatever it makes
R = random.Random(4)
bodies = ["work(i) + k", '"{i}: {name}"', "(i, Real(i) / 8.0)", "for j in 0..<i % 5: work(j + i)", "if i % 3 == 0: none else: i", "[name, \"{work(i)}\"]",
          "xs[i % length(xs)] * i", "add3(f(i))", "i8(i % 100)", "sum(for x in xs: x * i)", "length(parallel for j in 0..<i % 4: work(j))",
          "{\n    var t = [i]\n    for j in 0..<i % 6: add(t, work(j))\n    t\n}", "dict([(i, name)])"]
lines = []
for n, b in enumerate(bodies):
    size = R.choice([40, 1500, 1500])
    block = "\n    " + "\n    ".join(x.strip("\n") if x in "{}" else x[4:] for x in b.split("\n")[1:-1]) if b[0] == "{" else " " + b
    kind = ": Array[Int?]" if "none" in b else ""
    lines += [f"a{n}{kind} = for i in 0..<{size}:{block}", f"b{n}{kind} = parallel for i in 0..<{size}:{block}", f'print({n}, "{{a{n}}}" == "{{b{n}}}", length(b{n}))']
source = WORK + 'add3(x: Int) = x + 3\nk = 5\nname = "häß"\nvar xs = [3, 1]\nadd(xs, 4)\nf = x => x * k\n' + "\n".join(lines) + "\n"
path = write(source, "same.lil")
for how, command in ("with every processor", [CHECKED]), ("with one", [*ONE, CHECKED]):
    r = sh(*command, "run", path)
    good = r.stdout.count(" true ") == len(bodies) and not r.stderr
    check(f"a parallel loop gives what the loop gives, {how}", good, "" if good else r.stdout[:900] + r.stderr[:700])
r = sh(CHECKED, "run", write("""xs = [1.5, 2.5]
ys = [2, 4]
d = dict([("a", 1), ("b", 2)])
print(parallel for (x, y) in zip(xs, ys): x * Real(y), parallel for (key, v) in d: "{key}{v}", parallel for x in xs: x + 1.0)
print(parallel for i in 3..5: i, length(parallel for i in 3..<3: i), parallel for i in 5..<5: i, parallel for _ in 1..3: 7)
print(parallel for i in i8(126)..i8(127): i, parallel for i in u8(254)..u8(255): i)
small: Array[f32] = parallel for i in 0..<3: 0.1
print(small, in context gpu: sum(parallel for i in 0..<100: i))
half(xs: Array[T]) -> Array[T] = parallel for i in 0..<div(length(xs), 2): xs[2 * i]
print(half([1, 2, 3, 4]), half(["a", "b"]), @sum(parallel for i in 0..<50: i * i))
"""))
want = '[3.0, 10.0] [a1, b2] [2.5, 3.5]\n[3, 4, 5] 0 [] [7, 7, 7]\n[126, 127] [254, 255]\n[0.1, 0.1, 0.1] 4950\n[1, 3] [a] 40425\n'
check("everything that a loop can go through", r.stdout == want, r.stdout + r.stderr[:600])
r = sh(CHECKED, "core", path)
again = sh(CHECKED, "run", write(r.stdout, "again.lil"))
check("its Core can be read back", again.stdout.count(" true ") == len(bodies), again.stdout[:300] + again.stderr[:600])

# ---- what a pass cannot do
head = WORK + "var t = 0\nvar xs = [1]\n"
says("a pass cannot change what all of them see", head + "ys = parallel for i in 0..<9:\n    t += i\n    i\n", ":8:", "'t' belongs to all passes", "sum(parallel for")
says("not with add either", head + "ys = parallel for i in 0..<9:\n    add(xs, i)\n    i\n", "'xs' belongs to all passes")
says("nor one place of it", head + "ys = parallel for i in 0..<9:\n    xs[i] = i\n    i\n", "'xs' belongs to all passes")
says("a pass cannot print", "ys = parallel for i in 0..<9:\n    print(i)\n    i\n", ":2:", "this prints")
says("not through a function", "say(x: Int) -> Int:\n    print(x)\n    x\nys = parallel for i in 0..<9: say(i)\n", ":4:", "'say', which prints")
says("nor through a value that is a function", "say(x: Int) -> Int:\n    print(x)\n    x\napply(f: Int -> Int) = parallel for i in 0..<2: f(i)\nprint(apply(say))\n", "prints")
says("a pass cannot call C", 'library m:\n    cos(x: f64) -> f64\nys = parallel for i in 0..<9: m.cos(1.0)\n', "calls another library")
says("or go to another context", "ys = parallel for i in 0..<9: in context gpu: i\n", "goes to another context")
says("or leave", "f() -> Int:\n    ys = parallel for i in 0..<9:\n        if i > 3: return 1\n        i\n    2\nprint(f())\n", "'return' would leave")
says("or stop the loop", "ys = parallel for i in 0..<9:\n    if i > 3: break\n    i\n", "'break' has no meaning here")
says("a pass has to deal with a failure", 'ys = parallel for s in ["1", "x"]: read(Int, s)\n', "a pass can fail here")
says("the list is what it is for", "parallel for i in 0..<9: i\n", "there for the list")
says("two ranges are one too many", "ys = parallel for i in 0..<9, j in 0..<9: i\n", "goes over one thing")

# ---- the first mistake is told, whoever finds another one before it
fails = WORK + "f(i: Int) -> Array[Int]:\n    w = work(i)\n    check(i != 3777 and i < 4000)\n    [w, i]\nprint(length(parallel for i in 0..<9000: f(i)))\nprint(7)\n"
told = {sh(CHECKED, "run", write(fails)).stderr for _ in range(4)} | {sh(*ONE, CHECKED, "run", write(fails)).stderr}
check("a mistake in a pass stops the program, always with the same words", len(told) == 1 and "i != 3777 and" in told.pop())
says("so does a division by zero", "xs = [1, 2, 0, 4, 0]\nprint(parallel for x in xs: div(8, x))\n", ":2:", "'div(8, x)' divides by zero")
says("a pass that calls itself without end", "f(i: Int) -> Int = 1 + f(i + 1)\nprint(length(parallel for i in 0..<4000: if i < 3000: i else: f(i)))\n", "too many times")

# ---- and it is quicker
slow = "f(n: Int) -> Int:\n    var t = 0\n    for k in 0..<4000: t += k % (n + 1)\n    t\nprint(sum(parallel for i in 0..<1600: f(i)))\n"
path, took = write(slow), []
for command in [*ONE, LILY], [LILY]:
    began = time.time()
    r = sh(*command, "run", path)
    took.append(time.time() - began)
note = f"{took[0]:.1f} s with one processor, {took[1]:.1f} s with {CORES}"
if CORES >= 4 and os.getloadavg()[0] < CORES / 2:
    check("several processors are quicker than one", took[1] < took[0] / 1.8, note)
else:
    print("skip several processors are quicker than one: this computer has too few, or is busy;", note)

if __name__ == "__main__":
    finish()
