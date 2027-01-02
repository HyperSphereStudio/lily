"""What every test uses: the two builds of Lily, and a line for each result."""

import collections
import os
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
TESTS = os.path.dirname(os.path.abspath(__file__))
os.chdir(os.path.dirname(TESTS))
LILY = "./lily"
CHECKED = "./lily-checked"  # stops at the first wrong step in memory
QUICK = "--quick" in sys.argv
tmp = tempfile.mkdtemp()
failed = []


def check(name, good, note=""):
    print("pass" if good else "FAIL", name, note, flush=True)
    if not good:
        failed.append(name)


def sh(*command, **options):
    return subprocess.run(
        command, capture_output=True, text=True, timeout=300, **{"stdin": subprocess.DEVNULL, **options}
    )


def write(source, name="t.lil"):
    path = f"{tmp}/{name}"
    with open(path, "w") as f:
        f.write(source)
    return path


def outcome(path):
    """Runs a program with memory checks on. Gives (output, errors, code) and why that was impossible, one of them None."""
    a = sh(os.path.abspath(CHECKED), "run", os.path.basename(path), cwd=os.path.dirname(path))
    if "Sanitizer" in a.stderr or "runtime error" in a.stderr:
        return None, "sanitizer: " + a.stderr[:600]
    return (a.stdout, a.stderr, a.returncode), None


def finish():
    print(f"{len(failed)} failed: {', '.join(failed)}" if failed else "Everything passed.")
    sys.exit(bool(failed))


def functions(core):
    """The lines of its functions, in any order. What only a claim asked for is there when a program is read the first time,
    and not when its Core is read again, because Core has no claims."""
    return collections.Counter(re.sub(r"(?m)^(?:mutable )?type .*\n(?: .*\n)*", "", core + "\n").strip().split("\n"))
