# The prover

Most of Lily is tested. A function marked `proven` is different: for every input that meets its requirements, it must end, never overflow, never read outside a list, and keep its promises. This program checks that.

```
proven clamp(x: i32, low: i32, high: i32) -> (out: i32)
    where low <= high                       # what it needs
    where low <= out <= high:               # what it promises
    if x < low: low
    else if x > high: high
    else: x
```

It reads what the compiler wrote, not the source, so a mistake in the compiler is caught as well. From this folder:

    ../compiler/lily core ../examples/pump.lil | python3 lily_prove.py

It needs Python 3.9 or later and `pip install z3-solver`.

| File | Content |
|---|---|
| `lily_prove.py` | the prover: turns Core into questions for Z3 |
| `lily_parse.py` | a parser for Lily. It is also the reference that the parser in C is compared with, in `compiler/tests/parity.py`, so a change of the grammar goes into both |
| `test_prover.py` | right and wrong programs, and Core altered by hand |

**What it covers:** whole numbers of fixed sizes, yes-or-no values, lists and loops. Real numbers are treated as exact, and only in functions that admit it with `where arithmetic.exact`. "I could not decide" counts as no.

**What it trusts:** Z3, itself, and whoever turns Core into a running program. Do not rely on it for systems where lives depend on the result.
