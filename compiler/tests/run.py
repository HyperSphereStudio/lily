"""Every check for Lily. Each file here can also be run by itself. --quick takes about a minute.

python3 tests/run.py [--quick] [--save]
"""

import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import CHECKED, QUICK, check, finish

import docs, samples, maths, small, ranges, operators, broadcast, targets, contexts, partial, storage, parallel, messages, stops, random_programs, models, proofs, conversation, definitions, system
import ffi, foreign, modules, security

modules.tests(check)
foreign.tests(check, os.path.abspath(CHECKED))
security.tests(check)
ffi.tests(lambda name, ok, note="", said="": check("calling C, " + name, ok, said if ok else note), 1, QUICK)

import damaged

finish()
