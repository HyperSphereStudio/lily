"""The prover accepts the Core that the compiler writes, refuses what is wrong, and both parsers agree."""

import os, sys

from common import CHECKED, LILY, QUICK, check, finish, sh

try:
    import z3
except ImportError:
    print("skip the prover, which needs z3-solver")
else:
    r = sh(sys.executable, "../prover/test_prover.py", os.path.abspath(LILY))
    check("the prover", r.returncode == 0, r.stdout[-900:] + r.stderr[-900:])

r = sh(sys.executable, "tests/parity.py", CHECKED + " tree", "300" if QUICK else "4000")
check("both parsers agree", r.returncode == 0, r.stdout.strip()[-900:] + r.stderr[-300:])

if __name__ == "__main__":
    finish()
