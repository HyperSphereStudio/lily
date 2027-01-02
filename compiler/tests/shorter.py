"""The short form: lily shorter writes a program in it, lily longer writes it as before, and both mean the same. Every program there is goes
there and back here."""

import glob, os, re
from concurrent.futures import ThreadPoolExecutor

from common import CHECKED, LILY, check, finish, sh, write

here = os.path.dirname(os.path.abspath(__file__))
LONG = """# Totals
use statistics

xs = [3, 1, 2, 4]  # some
var total = 0
for x in xs:
    # each
    if x > 1 and not (x == 3):
        total += x * 2 - -1
        continue
    else if x == 3: total -= 1
    else:
        total = total^2
    # after
m = [1 -2; 3 4]

public half(x: Real, ret: Int) -> Real where x > 0:
    return x / 2

bump(k: var Int):
    while k < 3: k += 1
type P:
    age: Int
    name: Text
ps = [P(1, "a"), P(2, "{length(xs)}")]
chosen(p: P) -> Text? =
    match p.age:
        1: "one"
        2 where length(p.name) == 1:
            p.name
        else: none
n = try read(Int, "4") catch 0
bump(var total)
print(map(.age, ps), fold(+, xs, 0), xs[1..<3], m', n, total, sqrt.([4, 9]), 0..n by 2, half(3.0, 2), chosen(ps[1]) catch "-")
"""
SHORT = """# Totals
use statistics

xs=[3,1,2,4] # some
var total=0
for x in xs{
 # each
 if x>1&!(x==3){total+=x*2- -1;cnt}el if x==3:total-=1
 el{total=total^2}
 # after
}
m=[1 -2;3 4]

pub half(x:Real,`ret:Int)->Real whr x>0{ret x/2}

bump(k:var Int){whl k<3:k+=1}
typ P{age:Int;name:Text}
ps=[P(1,"a"),P(2,"{length(xs)}")]
chosen(p:P)->Text?={mat p.age{1:"one";2 whr length(p.name)==1{p.name}el:none}}
n=try read(Int,"4")cch 0
bump(var total)
print(map(.age,ps),fold(+,xs,0),xs[1..<3],m',n,total,sqrt.([4,9]),0..n by 2,half(3.0,2),chosen(ps[1])cch "-")
"""


def other(command, source, name, lily=CHECKED):
    r = sh(lily, command, write(source, name))
    return r.stdout if r.returncode == 0 else r.stdout + r.stderr


brief = other("shorter", LONG, "a.lil")
check("the short form is this", brief == SHORT, brief)
back = other("longer", SHORT, "a2.lils")
check("and back it is the same, to the letter", back == LONG, back)
a, b = (sh(CHECKED, "run", write(s, n)) for s, n in ((LONG, "a.lil"), (SHORT, "a.lils")))
check("both run, and say the same", a.returncode == b.returncode == 0 and a.stdout == b.stdout != "", a.stderr + b.stderr)
check("what is short already stays", other("shorter", SHORT, "a.lils") == SHORT and other("longer", LONG, "a.lil") == LONG)
doc = open(here + "/../../docs/short-form.md", encoding="utf8").read()
long, short = re.search(r"This program\n\n```\n(.*?)```", doc, re.S)[1], re.search(r"in the short form:\n\n``` text\n(.*?)```", doc, re.S)[1]
check("the example in the docs", other("shorter", long, "doc.lil") == short and other("longer", short, "doc.lils") == long, other("shorter", long, "doc.lil"))
words = dict(re.findall(r"`(\w+)` `([^`]+)`", re.search(r"\| \| \| \| \|.*?\n\n", doc, re.S)[0].replace("\\|", "|")))
table = dict(re.findall(r'{"(\w+)", "([^"]+)"}', open(here + "/../core/lex.c").read()))
check("the words in the docs", words == table, set(words.items()) ^ set(table.items()))
write("pub double(x)=2*x\n", "brieftools.lils")
r = sh(CHECKED, "run", write("use brieftools\nprint(double(4))\n", "uses.lil"))
check("a file in the short form can be used", r.stdout == "8\n", r.stdout + r.stderr)
for source, want in [
    ("x = 1 + 2;print(x)", "3\n"),
    ("if true { print(1); print(2) }\nprint(3)", "1\n2\n3\n"),
    ("f(x){\n  if x>1{ret 1}\n  el{ret 2}\n}\nprint(f(1),f(2));", "2 1\n"),
    ("var x=1\nx+={2}\nprint(x)", "3\n"),
    ("`typ=1\nprint(`typ)", "1\n"),
    ("xs=[1,2,\n 3]\nprint(xs\n |>length)", "3\n"),
]:
    r = sh(CHECKED, "run", write(source + "\n", "one.lils"))
    check(f"read: {source!r}", r.returncode == 0 and r.stdout == want, r.stdout + r.stderr)
for source, line, want in [
    ("x=1\nreturn 2", 2, "'ret'"),
    ("if true:\n print(1)", 2, "{ ... }"),
    ("if true{\nprint(1)", 1, "still open"),
    ("x=1}", 1, "nothing to close"),
    ("x=", 2, "missing"),
    ("`=2", 1, "a name goes after"),
    ("`return=2", 1, "cannot be a name"),
    ("if true{}", 1, "empty"),
]:
    r = sh(CHECKED, "run", write(source + "\n", "one.lils"))
    check(f"refused: {source!r}", r.returncode == 1 and f".lils:{line}:" in r.stderr and want in r.stderr, r.stdout + r.stderr)
for source in ("x = 1; y = 2", "if true {print(1)}", "ret = 1\nprint(ret)", "a = true & false"):
    r = sh(CHECKED, "run", write(source + "\n", "usual.lil"))
    check(f"the usual form is as it was: {source!r}", (r.returncode == 0) == source.startswith("ret"), r.stdout + r.stderr)


def tree(path):
    r = sh(LILY, "tree", path)
    return r.stdout if r.returncode == 0 else None


def both_ways(path):
    source, name = open(path, encoding="utf8").read(), os.path.basename(path)[:-4]
    want = tree(path)
    if want is None:
        return name, True, "it has a mistake on purpose"
    short = other("shorter", source, f"t_{name}.lil", LILY)
    at = write(short, f"s_{name}.lils")
    if tree(at) != want:
        return name, False, sh(LILY, "tree", at).stderr or "another tree"
    full = other("longer", short, f"s_{name}.lils", LILY)
    if tree(write(full, f"f_{name}.lil")) != want:
        return name, False, full[:500]
    remarks = lambda t: sorted(x.strip() for x in re.findall(r"(?m)(?:^|\s)#[^\"\n]*$", t))
    return name, other("shorter", full, f"f_{name}.lil", LILY) == short and remarks(source) == remarks(full), "the second time is not as the first, or a remark is gone"


files = [f for d in ("grammar/*", "../library/*", "../contexts/*", "../command/*", "../../examples/*") for f in sorted(glob.glob(f"{here}/{d}.lil"))]
with ThreadPoolExecutor(8) as pool:
    for name, good, said in pool.map(both_ways, files):
        check(f"there and back: {name}", good, said)
finish()
