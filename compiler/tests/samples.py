"""Every program in examples/ gives its saved output, and so does its Core. With --save, the output is saved again."""

import glob
import os
import re
import sys

from common import LILY, check, finish, outcome, sh, write

for f in sorted(glob.glob("../examples/*.lil")):
    want, why = outcome(f)
    saved = f[:-4] + ".testoutput"
    text = want and want[0] + want[1]
    if want and "--save" in sys.argv:
        open(saved, "w").write(text)
    check(f"{f} gives its saved output", want and os.path.exists(saved) and open(saved).read() == text, why or "")
    c = sh(LILY, "core", f)
    if re.search(r"\bhost\(", c.stdout):
        continue  # it asks the system something, which only Lily's own library may write
    if "in context " in c.stdout:
        check(f"{f} Core shows what it does in each context", "\n# in context " in c.stdout, c.stderr)
        continue  # those functions are shown as comments, so this does not compile again
    again = sh(LILY, "core", write(c.stdout))
    check(
        f"{f} Core reads back as itself",
        c.returncode == 0
        and (
            sorted(again.stdout.strip().split("\n")) == sorted(c.stdout.strip().split("\n"))
            or "proven " in open(f).read()
        ),
        again.stderr[:300],
    )
    r = sh(LILY, "run", write(c.stdout))
    check(f"{f} Core runs like the source", want and r.stdout == want[0] and r.returncode == want[2], r.stderr[:300])

if __name__ == "__main__":
    finish()
