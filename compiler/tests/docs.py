"""Every example in the documents runs and gives what the document shows, and every link leads somewhere."""

import glob
import os
import re
import tempfile

from common import LILY, check, finish, sh

BLOCK = re.compile(r"^```([^\n]*)\n(.*?)^```", re.S | re.M)
LINK = re.compile(r"\]\(([^)#]+)[^)]*\)")
lily = os.path.abspath(LILY)


def blocks(document):
    """line, program, and what it should show (or None)"""
    text = open(document, encoding="utf-8").read()
    found = list(BLOCK.finditer(text))
    for i, m in enumerate(found):
        if "text" in m[1]:
            continue
        after = found[i + 1] if i + 1 < len(found) else None
        shown = after and "text" in after[1] and re.search(r"[Ii]t shows:\s*$", text[m.end() : after.start()])
        yield text[: m.start()].count("\n") + 1, m[2], after[2] if shown else None


for document in [
    *sorted(glob.glob("../docs/guide/*.md")),
    *(f"../docs/{x}.md" for x in ("cheat-sheet", "interfaces", "contexts", "library", "calling-c", "os")),
]:
    wrong = []
    for line, program, want in blocks(document):
        with tempfile.TemporaryDirectory() as folder:
            with open(f"{folder}/x.lil", "w") as f:
                f.write(program)
            r = sh(lily, "run", "x.lil", cwd=folder)
        if r.returncode or (want is not None and r.stdout != want):
            wrong.append(f"line {line}: {r.stdout}{r.stderr}")
    check(f"{document}: the examples", not wrong, "\n".join(wrong)[:2000])

for document in sorted(glob.glob("../**/*.md", recursive=True)):
    links = [x for x in LINK.findall(open(document).read()) if "://" not in x]
    missing = [x for x in links if not os.path.exists(os.path.join(os.path.dirname(document), x))]
    check(f"{document}: the links", not missing, missing or "")

if __name__ == "__main__":
    finish()
