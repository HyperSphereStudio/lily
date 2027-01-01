"""The prover accepts the Core that the compiler writes, refuses what is wrong, and the parser in C agrees with the grammar."""

import hashlib, os, sys

from common import CHECKED, LILY, QUICK, check, finish, sh

try:
    import antlr4, z3
except ImportError:
    print("skip the prover, which needs z3-solver and antlr4-python3-runtime")
else:
    r = sh(sys.executable, "../prover/test_prover.py", os.path.abspath(LILY))
    check("the prover", r.returncode == 0, r.stdout[-900:] + r.stderr[-900:])

grammar = open("../grammar/Lily.g4", "rb").read().replace(b"\r", b"")
made_from = open("../grammar/generated/made-from").read().strip()
check("the second parser was made from the grammar as it is now", hashlib.sha256(grammar).hexdigest() == made_from, "run make grammar")
try:
    import antlr4
except ImportError:
    print("skip comparing the parser with the grammar, which needs antlr4-python3-runtime")
else:
    r = sh(sys.executable, "tests/parity.py", CHECKED + " tree", "300" if QUICK else "4000")
    check("the parser in C agrees with the grammar", r.returncode == 0, r.stdout.strip()[-900:] + r.stderr[-300:])

if __name__ == "__main__":
    finish()
