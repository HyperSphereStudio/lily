"""The parser in C must agree with the grammar, ../grammar/Lily.g4, of which ANTLR makes a second one: the same tree, or both find a mistake.
On which line is up to them, as a mistake can often be seen in several places.

python3 tests/parity.py "./lily-checked tree" 4000
"""

import glob, os, random, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.join(here, "../..")
sys.path.insert(0, os.path.join(root, "grammar"))
sys.dont_write_bytecode = True
import lily_parse as R

KINDS = set(
    "library context program block use type concept claim define declare assign expr return break continue while named arrow lambda binary compare not unary call each index field splice_field maybe operator for quantity num str name const row_field compile_time splice tuple list grid if match with in_context parallel trusted quote try".split()
) | {"for each", "for all"}


def dump(x, pair=False):
    if x is None:
        return "~"
    if isinstance(x, str):
        return f"'{x}'"
    if isinstance(x, list):
        return "[" + " ".join(dump(y) for y in x) + "]"
    if not pair and isinstance(x[0], str) and x[0] in KINDS:
        if x[0] == "with":
            return "(with [" + " ".join(dump(y, True) for y in x[1]) + "] " + dump(x[2]) + ")"
        return "(" + " ".join([x[0]] + [dump(y) for y in x[1:]]) + ")"
    return "(" + " ".join(dump(y) for y in x) + ")"


def reference(src):
    try:
        return dump(R.parse(src))
    except R.LilyError:
        return "ERR"


files = sorted(glob.glob(here + "/grammar/*.lil") + glob.glob(root + "/examples/*.lil"))
r = random.Random(5)
sources = [open(f).read() for f in files]
whole = len(sources)
bits = [
    "(",
    ")",
    "[",
    "]",
    "{",
    "}",
    ":",
    "=",
    "\n",
    "\n    ",
    "  ",
    ",",
    ".",
    "->",
    "=>",
    "if ",
    "else",
    " where ",
    "for all ",
    "any ",
    "with ",
    "in context gpu: ",
    "context",
    "[",
    "1..",
    "catch return ",
    "trusted ",
    "var ",
    "proven ",
    "$",
    "@",
    "?",
    "..<",
    ".+",
    ".<",
    ".(",
    ".%",
    "-",
    '"',
    "1",
    "x",
    ";",
    " ",
    " -",
    "; ",
    ";;; ",
    "'",
    " \\ ",
    ".= ",
    "[1 2; 3 4]",
    "match ",
    "try ",
    "try:",
    " catch ",
    "finally:",
]
for _ in range(int(sys.argv[2]) if len(sys.argv) > 2 else 6000):
    s = r.choice(sources[:whole])
    if len(s) > 700:
        i = s.rfind("\n", 0, r.randrange(len(s))) + 1
        s = s[i : i + 500]
    for _ in range(r.randint(1, 4)):
        i = r.randrange(len(s) + 1)
        k = r.random()
        s = (
            s[:i] + r.choice(bits) + s[i:]
            if k < 0.5
            else (
                s[:i] + s[i + r.randint(1, 6) :] if k < 0.8 else "\n".join(l for l in s.split("\n") if r.random() > 0.1)
            )
        )
    sources.append(s)
with tempfile.TemporaryDirectory() as d:
    names = []
    for i, s in enumerate(sources):
        names.append(f"{d}/{i}.lil")
        open(names[-1], "w", newline="").write(s)
    out = []
    for i in range(0, len(names), 500):
        p = subprocess.run(sys.argv[1].split() + names[i : i + 500], capture_output=True, text=True)
        out += p.stdout.splitlines()
        assert p.returncode == 0 and not p.stderr, p.stderr[:3000]
same = errors = 0
bad = []
for s, got in zip(sources, out):
    want = reference(s)
    errors += want.startswith("ERR")
    if want == (got[:3] if got.startswith("ERR") else got):
        same += 1
    else:
        bad.append((s, want, got))
print(f"parity: {same} of {len(sources)} sources agree ({whole} whole files, {errors} with errors)")
for s, w, g in bad[:4]:
    print("---", repr(s[:300]), "\n want", w[:300], "\n got ", g[:300])
sys.exit(bool(bad))
