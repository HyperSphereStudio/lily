"""The conversation: what is typed or pasted, and every key."""

import os
import re
import subprocess
import tempfile

from common import CHECKED, check, finish, sh, write

SAY = r"""name = "Zoë"
greet(who: Text) = "hello, {who}"
var t = greet(name) + "!"
t += " again"
print(t, length(name), letters(name), slice(name, 1, 3))
print(split("a,b,,c", ","), length(split("a,b,,c", ",")), lines("x\ny\n"), trim("  hi \n"), replace("aXbX", "X", "--"))
print(find("héllo", "l"), find("abc", "z"), contains("abc", "bc"), startswith("abc", "ab"), endswith("abc", "abc"), repeat("ab", 3))
type P:
    name: Text
    n: Int
ps = [P("a{1 + 1}", 1)]
add(ps, P(t, 2))
ps[0].name = "changed {ps[1].n}"
print(ps, read(Int, "-42"), read(Int, "4x"), ps[0].name == "changed 2")
pad(x: Int) -> Text = if x < 10: " {x}" else: "{x}"
print(for i in 9..10: [pad(i), "{[i, i]}"])
table = for i in 0..<3: "row {i}"
f(i: Int) = table[i]
print(f(2), "a" == "b", length(""), bytes("é"), "list: {join(["a", "b"], ", ")}.")
k = x => "{x}{name}"
said = match "b{1}":
    "b1": "yes"
    else: "no"
print(k(1), said)
var all_of_it = ""
for i in 1..5: all_of_it = all_of_it + "{i}"
print(all_of_it, join(for i in 1..3: "{i}", "-"))
""".replace("all_of_it", "so_far")
TOLD = "hello, Zoë! again 3 [Z, o, ë] oë\n[a, b, , c] 4 [x, y] hi a--b--\n2 none true true true ababab\n[P(name: changed 2, n: 1), P(name: hello, Zoë! again, n: 2)] -42 none true\n[[ 9, [9, 9]], [10, [10, 10]]]\nrow 2 false 0 [195, 169] list: a, b.\n1Zoë yes\n12345 1-2-3\n"
r = sh(CHECKED, "run", write(SAY))
check("text can be built, kept and taken apart", r.stdout == TOLD and not r.stderr, r.stdout + r.stderr[:500])
c = sh(CHECKED, "core", write(SAY))
r = sh(CHECKED, "run", write(c.stdout))
check("and its Core runs the same", r.stdout == TOLD, r.stderr[:400])
import talk


def chat(*typed, **k):
    return talk.talk(list(typed), CHECKED, 30, **k)


def after(out, what):
    return out.split(what, 1)[1] if what in out else "(never said)"


pipe = lambda s: subprocess.run([CHECKED], input=s, capture_output=True, text=True, timeout=100)
for what, typed, want in [
    ("a value is shown", "2 + 2\n", "4\n"),
    ("names are remembered", "x = 20\nx * 2 + 2\n", "42\n"),
    ("a pasted program runs", "area(w, h) = w * h\nprint(area(3, 4))\nfor i in 1..2: print(i)\n", "12\n1\n2\n"),
    (
        "a mistake keeps what was there",
        "x = 1\nfoo(x)\nx\n",
        "I don't know a function named 'foo' that takes these values\n    foo(x)\n    ^\n",
    ),
    (
        "matrices and tuples are kept",
        "m = [1 2; 3 4]\na = zeros(i8, 1, 2)\ne = zeros(0, 2)\nt = (1,)\nn: NTuple[u8, 4] = (1, 2, 3, 4)\nm\na\nsize(e)\nt\nn\n",
        "[1 2\n 3 4]\n[0 0]\n(0, 2)\n(1,)\n(1, 2, 3, 4)\n",
    ),
    (
        "text, types and lists are kept",
        'type P:\n    a: Text\nvar ps = [P("é\\n")]\nadd(ps, P("b"))\nlength(ps[0].a)\nps[1]\n',
        "2\nP(a: b)\n",
    ),
]:
    r = pipe(typed)
    check(f"lily alone: {what}", r.stdout == want and not r.stderr, r.stdout[-300:] + r.stderr[:300])
out = chat(
    "x = 1\n",
    "foo(x)\n",
    "x = 2\n",
    "x\n",
    "var n = x\n",
    "n += 5\n",
    "n\n",
    "f(a) = a * x\n",
    "f(10)\n",
    "x = 3\n",
    "f(10)\n",
    "f(a) =\n",
    "    a\n",
    "\n",
    "f(10)\n",
    "d = y => y * 2\n",
    "d(4)\n",
    "div(1, 0) * x\n",
    "[x][7]\n",
    "use linear\n",
    "m = [2.0 1.0; 1.0 3.0]\n",
    "solve(m, [3.0, 5.0])\n",
    "z = find(k => k == 9, [1])\n",
    "z\n",
    "type T = Leaf or Node(l: T, v: Int)\n",
    "t = Node(Node(Leaf, 1), 2)\n",
    "t\n",
    "names\n",
    "forget\n",
    "x\n",
    "bye\n",
)
lines_ = [l for l in out.split("\n") if not l.startswith(("> ", ". "))]
want = [
    "I don't know a function named 'foo'",
    "2",
    "7",
    "20",
    "30",
    "10",
    "8",
    "always divides by zero",
    "outside the list",
    "[0.8, 1.4]",
    "none",
    "Node(l: Node(l: Leaf, v: 1), v: 2)",
    "m: Array[Real, 2]",
    "A clean page.",
    "I don't know 'x' here",
    "Bye for now.",
]
at = 0
for l in lines_:
    at += at < len(want) and want[at] in l
check(
    "a conversation in a terminal goes as it should",
    at == len(want) and "Sanitizer" not in out,
    f"missing {want[at:at + 1]} in\n{out[-1500:]}" if at < len(want) else "",
)
seen = talk.screen(
    chat(
        "x = 20\r",
        "x * 2\r",
        "\x1b[A\x1b[D3\r",
        "zz\x15\x1b[H5\x1b[F+8\r",
        "abc\x03",
        "\x1b[200~g(w) = w + 1\nprint(g(1))\n\x1b[201~",
        "while true: pass()\r",
        "\x03",
        '"' + "y" * 90 + '"\r',
        "\x1b[A\x1b[H\x1b[Csize(\x1b[F)\r",
        "1+1\x1b[D\x7f-\r",
        "\x04",
        term="xterm",
    )
)
for what, want in [
    ("up brings back a line, and it can be edited", "> x * 32\n640"),
    ("Ctrl+U, Home and End", "> 5+8\n13"),
    ("pasted lines run together", "> g(w) = w + 1\nprint(g(1))\n\n2"),
    ("Ctrl+C stops a loop, not the conversation", 'because you pressed Ctrl+C\n> "yyy'),
    ("a long line takes several rows", "y" * 77 + "\n" + "y" * 13 + '"\n' + "y" * 80 + "\n" + "y" * 10),
    ("Back takes a letter", "> 1-1\n0"),
]:
    check(f"keys: {what}", want in seen, "" if want in seen else seen)
with tempfile.TemporaryDirectory() as d:
    open(f"{d}/terminal.lil", "w").write("public iskeyboard() = stolen")
    r = subprocess.run([os.path.abspath(CHECKED)], input="1 + 1\n", capture_output=True, text=True, cwd=d)
    check("a file that lies around cannot become a part of Lily", r.stdout == "2\n", r.stdout + r.stderr[:200])
LAWS = "concept M[T, +]:\n    (a: T) + (b: T) -> T\n\nxs: Array[Array[Int]] = [[1], [2, 3]]\n"
out = chat(
    "\x1b[200~" + LAWS + "\x1b[201~",
    "\r",
    'bad(a: T) = a + "x"\r',
    *["bad(1)\r", "ys = [xs[1], xs[0]]\r"] * 12,
    "ys\r",
    term="xterm",
)
check(
    "a dozen mistakes in general code leave the conversation whole",
    "[[2, 3], [1]]" in out and out.count("text grows only") == 12 and "Sanitizer" not in out,
    out[-900:],
)
out = chat(
    'var d = dict([("a", 1)])\r',
    'd["b"] = 2\r',
    "(x, y) = (d, 8)\r",
    "(x, y) = (y, 9)\r",
    "(y, z) = (40, 2)\r",
    "y + z\r",
    "x\r",
    "type P:\r    v: Int\r\r",
    "(a: P) < (b: P) = a.v > b.v\r\r",
    "P(2) < P(1)\r",
    "3 == 4\r",
    "set([y, y])\r",
)
check(
    "dictionaries, pairs and orders in a conversation",
    all(
        re.search(w, out)
        for w in (r"> y \+ z\n42\n", r"> x\n\{a: 1, b: 2\}", r"> P\(2\) < P\(1\)\ntrue", r"== 4\nfalse", r"\n\{40\}")
    ),
    out,
)

if __name__ == "__main__":
    finish()
