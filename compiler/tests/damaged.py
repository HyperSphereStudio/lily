"""Damaged and absurd input must never crash the compiler."""

import glob
import random
import re

from common import CHECKED, QUICK, check, finish, sh, tmp, write

R = random.Random(12)
sources = [open(f).read() for f in sorted(glob.glob("../examples/*.lil") + glob.glob("tests/grammar/*.lil"))]
crashes = []
n = 3000 if not QUICK else 200
accepted = 0
for i in range(n):
    s = R.choice(sources[:7] * 3 + sources)
    for _ in range(R.randint(1, 3)):
        a, b = sorted((R.randrange(len(s) + 1), R.randrange(len(s) + 1)))
        k = R.random()
        w = re.findall(r"\w+|[^\w\s]", s) or ["x"]
        if k < 0.4:
            a = R.randrange(len(s) + 1)
            s = s[:a] + " " + R.choice(w) + " " + s[a:]
        elif k < 0.6:
            s = s[:a] + s[a + R.randint(1, 5) :]
        elif k < 0.8:
            m = list(re.finditer(r"\w+|[^\w\s]", s))
            x = R.choice(m) if m else None
            s = s[: x.start()] + R.choice(w) + s[x.end() :] if x else s
        else:
            s = s[:a] + s[a : a + 60] + s[a:]
    r = sh(CHECKED, "core", write(s))
    accepted += r.returncode == 0
    if r.returncode not in (0, 1) or "Sanitizer" in r.stderr or "runtime error" in r.stderr or "Core error" in r.stderr:
        crashes.append((s, r.stderr[:900]))
check(
    f"{n} damaged programs never crash it or fool it", not crashes, f"{accepted} still valid, {len(crashes)} problems"
)
[print(s[-700:], "\n", e) for s, e in crashes[:2]]
for name, s in [
    ("deep brackets", "(" * 100000),
    ("deep blocks", "".join(" " * i + "if a:\n" for i in range(3000))),
    ("long chain", "x = " + "+".join(["1"] * 100000)),
    ("many minus signs", "x = " + "-" * 50000 + "1"),
    ("zero byte", "x = 1\0"),
    ("not text", "x = \xff\xfe"),
]:
    p = f"{tmp}/t.lil"
    open(p, "wb").write(s.encode("latin1"))
    r = sh(CHECKED, "check", p)
    check(f"survives {name}", r.returncode == 1 and "Sanitizer" not in r.stderr, r.stderr.split("\n")[0][-70:])

if __name__ == "__main__":
    finish()
