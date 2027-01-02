"""The prover must accept what is right and refuse what is not. This attacks it with both.

python3 test_prover.py ../compiler/lily
"""

import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import lily_prove as P

LILY = sys.argv[1]
GRAMMAR = os.path.join(HERE, "../compiler/tests/grammar")
P.TIMEOUT = 3000
src = open(f"{GRAMMAR}/15_proven.lil").read() + "\n" + open(f"{GRAMMAR}/16_proven_real.lil").read()
ok = True


def check(name, good, note=""):
    global ok
    ok &= bool(good)
    print("pass" if good else "FAIL", name, note)


def core_of(source):
    """Core as the compiler writes it, and what the compiler says if it refuses."""
    with tempfile.TemporaryDirectory() as d:
        with open(f"{d}/t.lil", "w") as f:
            f.write(source)
        r = subprocess.run([LILY, "core", f"{d}/t.lil"], capture_output=True, text=True)
        return r.stdout, r.stderr


def refusal(source, name):
    """Who refuses it, the compiler or the prover, and why. Empty if nobody does."""
    core, why = core_of(source)
    if why:
        return why
    accepted, info, _ = P.check_core(core)[name]
    return "" if accepted else str(info)


for program in (src, open(os.path.join(HERE, "../examples/pump.lil")).read()):
    for name, (accepted, info, exact) in P.check_core(core_of(program)[0]).items():
        check(f"accepts {name}", accepted, f"{info} facts" + (", assuming exact arithmetic" if exact else ""))


def body(name):
    return next(b for b in src.split("\n\n") if f"proven {name}(" in b)


swap = lambda name, a, b: (body(name).replace(a, b), name)
sig = "proven f(x: i32) -> (y: i32)"
bad = [
    (
        "midpoint overflow, the classic binary-search bug",
        *swap("position", "low + div(high - low, 2)", "div(low + high, 2)"),
        "fits in i32",
    ),
    (
        "reads one past the end",
        *swap("sumbytes", "0..<length(xs) where sum <= 255 * i", "0..<length(xs) + 1 where sum <= 255 * i"),
        "is inside",
    ),
    ("search that never ends", *swap("position", "low = mid + 1", "low = mid"), "shrinks"),
    (
        "valve that ignores high pressure",
        *swap("valve", "if pressure >= 900: true", "if pressure > 900: true"),
        "promise",
    ),
    ("sum too large for its type", *swap("sumbytes", "u32", "u16"), "fits in u16"),
    (
        "missing case in the saturating add",
        *swap("addsaturating", "    if wide < -2_147_483_648: return -2_147_483_648\n", ""),
        "fits in i32",
    ),
    ("division by zero", f"{sig}: div(100, x)", "f", "never zero"),
    (
        "loop with no reason to end",
        f"{sig}:\n    var i: i32 = 0\n    while i < 9: i += 1\n    i",
        "f",
        "must say what shrinks",
    ),
    ("calls ordinary code", f"g(x) = x\n{sig}: g(x)", "f", "so it cannot call g, which is not"),
    ("calls itself", f"{sig}: f(x)", "f", "calls itself"),
    ("uses trusted", f'{sig}:\n    trusted "believe me": x', "f", "'trusted'"),
    ("reads a value from its surroundings", f"{sig}: gain * x", "f", "I don't know 'gain'"),
    ("leaves out a type", "proven f(x) -> (y: i32): x", "f", "needs a type"),
    ("mixes sizes silently", "proven f(x: i32, z: i64) -> (y: i64): x + z", "f", "convert one of them"),
    ("changes a fixed name", f"{sig}:\n    a: i32 = 1\n    a = 2\n    a", "f", "not marked var"),
    ("requirements nobody can meet", f"{sig} where x > 3, x < 2: 7", "f", "no input can meet"),
    (
        "ignores a requirement of what it calls",
        body("clamp") + "\nproven f(x: i32) -> (y: i32): clamp(x, 10, 5)",
        "f",
        "meets the requirement",
    ),
    (
        "rests on a refused function",
        "proven g(x: i32) -> (y: i32) where y > 0: div(100, x)\nproven f(x: i32) -> (y: i32) where y > 0: g(x)",
        "f",
        "was refused",
    ),
    (
        "floating point without saying it is treated as exact",
        "proven f(x: f32) -> (y: f32): x + 1",
        "f",
        "arithmetic.exact",
    ),
    (
        "hiding a callee's exact-arithmetic assumption",
        "proven g(x: i32) -> (y: i32) where arithmetic.exact:\n    z: f32 = f32(x) * 0.5\n    if z > 1: 1\n    else: 0\nproven f(x: i32) -> (y: i32): g(x)",
        "f",
        "must say",
    ),
    ("real division by zero", "proven f(x: f32) -> (y: f32) where arithmetic.exact: 1 / x", "f", "never zero"),
    (
        "square root of a negative number",
        "proven f(x: f32) -> (y: f32) where arithmetic.exact: sqrt(x)",
        "f",
        "never negative",
    ),
    (
        "mixes f32 and f64 silently",
        "proven f(x: f32, z: f64) -> (y: f64) where arithmetic.exact: x + z",
        "f",
        "convert one of them",
    ),
    ("filter gain without its noise requirement", *swap("gain", ", noise > 0", ", noise >= 0"), "never zero"),
    ("mix that can leave its range", *swap("mix", ", 0 <= t <= 1", ""), "promise"),
    ("some path gives no result", f"{sig}:\n    if x > 0: return 1", "f", "needs an 'else'"),
]
for title, code, fn, want in bad:
    why = refusal(code, fn)
    check(f"refuses {title}", want in why, "-> " + why.split(chr(10))[0])

# Core altered by hand, as a faulty or hostile front end might produce it
core = core_of(src)[0]
for title, a, b, want in [
    ("an operation of the wrong size", "i32.sub(high, low)", "i64.sub(high, low)", "Core error"),
    ("a value that was never made", "i32.sub(high, low)", "i32.sub(high, lost)", "not defined"),
    ("a missing return", "\n    return low\n", "\n", "does not return"),
    ("an unknown operation", "i32.sub(high, low)", "i32.guess(high, low)", "no operation"),
    ("a wrong exit check", "i32.lt(low, high)", "i32.le(low, high)", "cannot prove"),
    ("a loop without its reason to end", ", shrinks(high - low)", "", "must say what shrinks"),
]:
    assert a in core, a
    a, info, _ = P.check_core(core.replace(a, b, 1))["position"]
    check(f"refuses Core with {title}", not a and want in str(info), "-> " + str(info).split(chr(10))[0])


print("Everything passed." if ok else "FAILURES")
sys.exit(not ok)
