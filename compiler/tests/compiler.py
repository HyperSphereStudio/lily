"""The structs of the compiler in Lily: `use compiler`. All of them are there with all their fields, and a tree becomes the same program again."""

import glob, os, re

from common import CHECKED, LILY, check, finish, sh, write

here = os.path.dirname(os.path.abspath(__file__))
core = os.path.join(here, "../core")
read = lambda f: open(f, encoding="utf8").read()

# ---- is every field of the structs in C there, or left out on purpose? What is left out only matters while the compiler works
LEFT_OUT = {
    "Node": "cap depth",
    "Tok": "n level",
    "Type": "arrow layout id array_of boxed loops home stands cells shared each align tight holds rings choices next_choice",
    "Value": "",
    "Atom": "data",
    "Data": "kid cells u",
    "Param": "",
    "Step": "",
    "Instr": "in brief",
    "Block": "cap label left",
    "Function": "core arena nvalue finder answer asking waiting pass mark room voice plan",
    "Core": "capfn capstruct ly context contexts runner host user names named nnamed capnamed laws waits testing s whole lowering forget only_computes which lazily partly advice",
}
headers = re.sub(r"/\*.*?\*/", "", read(f"{core}/syntax.h") + read(f"{core}/ir.h") + read(f"{core}/compile.h"), flags=re.S)
mirror = read(f"{core}/mirror.c")
for name, left in LEFT_OUT.items():
    body = re.search(rf"typedef struct (?:{name} )?{{([^{{}}]*(?:{{[^{{}}]*}}[^{{}}]*)*)}} {name};", headers) or re.search(rf"struct {name} {{((?:[^{{}}]|{{[^{{}}]*}})*)}}", headers)
    inner = re.sub(r"{[^{}]*}", "", body[1])
    have = {m for part in inner.split(";") for m in re.findall(r"(\w+)\s*(?:\[\w*\])?\s*(?=,|$)", part.strip())}
    table = re.search(rf"{name}_fields\[\] = {{(.*?)END}}", mirror, re.S)[1]
    there = set(re.findall(r"(?:ONE|ENUM|MANY|SOME)\(\w+, (\w+)", table)) | set(re.findall(r"(?:MANY|SOME)\(\w+, \w+, (\w+)", table))
    missing = have - there - set(left.split())
    check(f"{name} has all its fields", have and not missing, f"missing in core/mirror.c: {missing}")


def runs(name, source, want, lily=CHECKED):
    r = sh(lily, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


runs("a tree", 'use compiler\nt = try parse("x = 1 + 2\\nprint(x)")\nprint(t.kind, length(t.kid[0].kid), t.kid[0].kid[1].line)\nprint(t.kid[0].kid[0])\n', "N_PROGRAM 2 2\nx = 1 + 2\n")
runs("words", 'use compiler\nfor w in try tokens("a = b + 2.5"): print(w.kind, w.text, w.col)\n', "K_NAME a 1\nK_OP = 3\nK_NAME b 5\nK_OP + 7\nK_NUM 2.5 9\nK_NL end of line 12\nK_EOF end of file 12\n")
runs(
    "everything of a kind",
    'use compiler\nt = try parse("area(r: Real) = 3 * f(r)^g(2)")\nfor n in findall(t, N_CALL)[1..]: print(n)\n',
    "f(r)\ng(2)\n",
)
runs(
    "a tree that is changed runs",
    """use compiler, contexts
t = try parse("f(x) = x + 1")
for n in findall(t, N_NUM): n.kid[0].text = "41"
print(try ask(try newcontext(try source(sourceof(t))), "f(1)"))
""",
    "42\n",
)
runs(
    "a tree that is made",
    """use compiler
word(t: Text) -> Node = Node(kind: N_STR, text: t)
name(t: Text) -> Node = Node(kind: N_NAME, kid: [word(t)])
sum = Node(kind: N_BINARY, kid: [word("+"), name("a"), name("b")])
print(Node(kind: N_BINARY, kid: [word("*"), sum, sum]))
""",
    "(a + b) * (a + b)\n",
)
r = sh(CHECKED, "run", write("""use compiler
c = try compiled("type P:\\n    x: Int\\nf(x: Int) -> Int = x + 1\\nprint(f(2), P(1))")
f = filter(f => f.name == "f", c.fn)[0]
print(f.line, length(f.param))
match f.body:
    none: print("no body")
    b: print(length(b.at) > 0)
name(t: Type?) -> Text:
    match t:
        none: "-"
        known: known.name
print(name(f.ret), length(filter(t => t.name == "P", c.structs)))
"""))
check("a program as Core", r.returncode == 0 and r.stdout == "3 1\ntrue\ni64 1\n", r.stdout + r.stderr)
runs("what is shared stays shared", """use compiler
c = try compiled("f(x: Int) = x\\ng(x: Int) = f(x)\\nprint(g(1))")
of(c: Core, n: Text) -> Function = filter(f => f.name == n, c.fn)[0]
var found = false
match of(c, "g").body:
    none: pass()
    b:
        for i in b.at:
            match i.callee:
                none: pass()
                f:
                    f.name = "renamed"
                    found = true
print(found, length(filter(f => f.name == "renamed", c.fn)))
""", "true 1\n")
runs("a mistake is a value", 'use compiler, contexts\nmatch parse("x = "):\n    Mistake(why): print(contains(why, "missing"))\n    else: print("?")\n', "true\n")

# ---- tree to text and back
files = [f for d in ("grammar/*", "../library/*", "../contexts/*", "../../examples/*") for f in sorted(glob.glob(f"{here}/{d}.lil"))]
files = [f for f in files if sh(LILY, "tree", f).returncode == 0]
names = [write(read(f), f"in{i}.lil") for i, f in enumerate(files)]
r = sh(LILY, "run", write("use compiler, files\n" + "".join(f'try write(sourceof(try parse(try read(Text, File("{n}")))), File("{n}.out"))\n' for n in names)))
check("all trees are written", r.returncode == 0, r.stdout + r.stderr)
for f, n in zip(files, names):
    again = sh(LILY, "tree", n + ".out")
    want = sh(LILY, "tree", n).stdout.splitlines()
    got = again.stdout.splitlines()
    other = next(((a, b) for a, b in zip(want, got) if a != b), None)
    check(f"tree and back: {os.path.basename(f)}", want == got, again.stderr or str(other)[:700])
finish()
