"""Lily acts as if it were on another machine: sizes as the C compilers for it have them, numbers as wide as there, and no more
memory for many machines than for one."""

import concurrent.futures
import glob
import os
import random
import re
import shutil
import sys

from common import CHECKED, LILY, check, finish, sh, tmp, write

# ---- layouts, judged by compilers. clang knows the smallest chips without needing anything else installed
JUDGES = {
    "linux": ["clang", "--target=x86_64-linux-gnu"],
    "linux-x86": ["clang", "--target=i686-linux-gnu"],
    "linux-s390x": ["clang", "--target=s390x-linux-gnu"],
    "macos": ["clang", "--target=arm64-apple-macos13"],
    "windows": ["clang", "--target=x86_64-w64-mingw32"],
    "gpu": ["clang", "--target=nvptx64-nvidia-cuda"],
    "cortex-m": ["clang", "--target=thumbv7em-none-eabi"],
    "msp430": ["clang", "--target=msp430"],
    "avr": ["clang", "--target=avr"],
}
AND_ON_ARM = {"linux": ["clang", "--target=aarch64-linux-gnu"]}  # nothing there differs
C = {
    "i4": "signed _BitInt(4)",
    "u2": "unsigned _BitInt(2)",
    "u8": "unsigned char",
    "i16": "__INT16_TYPE__",
    "i32": "__INT32_TYPE__",
    "i64": "__INT64_TYPE__",
    "f32": "float",
    "f64": "double",
    "Clong": "long",
    "Address": "void *",
}
R = random.Random(7)
shapes = [[R.choice(list(C)) for _ in range(R.randint(1, 7))] for _ in range(40)]


def judged(name):
    use = [[t for t in s if name != "avr" or t != "f64"] or ["u8"] for s in shapes]  # there a double in C has 4 bytes
    program = "use foreign\ntype Clong where bytes(clong):\n    value: i64\n"
    program += "".join(f"type S{i}:\n" + "".join(f"    f{k}: {t}\n" for k, t in enumerate(s)) for i, s in enumerate(use))
    program += "".join(f"print(sizeof(S{i}), alignof(S{i}))\n" for i in range(len(use)))
    r = sh(CHECKED, "run", write(program, f"{name}.lil"), f"--for={name}")
    sizes = [line.split() for line in r.stdout.splitlines()]
    if len(sizes) != len(use):
        return name, False, r.stderr[:400]
    c = ""
    for i, s in enumerate(use):
        c += f"struct S{i} {{ {' '.join(f'{C[t]} f{k};' for k, t in enumerate(s))} }};\n"
        c += f'_Static_assert(sizeof(struct S{i}) == {sizes[i][0]} && _Alignof(struct S{i}) == {sizes[i][1]}, "{s}");\n'
    if name in ("msp430", "avr"):  # clang has no _BitInt there, and a byte is what one takes
        c = re.sub(r"signed _BitInt\(\d\)", "signed char", c)
    path = write(c, f"{name}.c")
    said = [sh(*j, "-std=c11", "-fsyntax-only", path) for j in (JUDGES[name], AND_ON_ARM.get(name)) if j]
    return name, not any(r.returncode for r in said), "".join(r.stderr for r in said)[:400]


if shutil.which("clang"):
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name, good, why in pool.map(judged, JUDGES):
            check(f"structs for {name} lie as its C compiler has them", good, why)
else:
    print("skip the layouts of other machines, because there is no clang here")
names = re.findall(r"^  (\S+)", sh(LILY, "check", write("x = 1"), "--for=toaster").stderr, re.M)
check("every machine has a judge", sorted(names) == sorted(JUDGES), names)

# ---- numbers
source = write("""print(sizeof(Int), sizeof(Real), 0.1 + 0.2, read(Real, "0.1"), bytes(i32(258)), sum([1.5, 2.5]), sin(1.0), hypot(3.0, 4.0))
print(sort([3, 1, 2]))
twice(n: Int) = n * 2
print(twice(2000000000))
""")
for name, want, stops in (
    ("here", "8 8 0.30000000000000004 0.1 [2, 1, 0, 0] 4.0 0.8414709848078965 5.0", False),
    ("windows", "8 8 0.30000000000000004 0.1 [2, 1, 0, 0] 4.0 0.8414709848078965 5.0", False),
    ("linux-s390x", "8 8 0.30000000000000004 0.1 [0, 0, 1, 2] 4.0 0.8414709848078965 5.0", False),
    ("gpu", "4 4 0.3 0.1 [2, 1, 0, 0] 4.0 0.84147096 5.0", True),
    ("msp430", "4 4 0.3 0.1 [2, 1, 0, 0] 4.0 0.84147096 5.0", True),
):
    r = sh(CHECKED, "run", source, f"--for={name}")
    lines = r.stdout.splitlines() + [""] * 3
    check(
        f"numbers are as wide as on {name}",
        lines[0] == want
        and lines[1].endswith("[1, 2, 3]")
        and ("does not fit in" in r.stderr if stops else lines[2] == "4000000000"),
        r.stdout + r.stderr,
    )

# ---- several at once
every = ",".join(JUDGES)
bad = write("x = 3000000000\nprint(x)", "bad.lil")
r = sh(CHECKED, "check", bad, "--for=linux,gpu,windows,avr")
check(
    "only the machines where something does not fit are named",
    r.returncode == 1 and re.findall(r"^for (\S+):", r.stderr, re.M) == ["gpu", "avr"] and "does not fit in" in r.stderr,
    r.stderr,
)
r = sh(CHECKED, "check", write("use foreign\nlibrary c:\n    abs(x: i32) -> i32\nprint(c.abs(-5))"), f"--for={every}")
check("a program that calls C can be checked for every machine", r.returncode == 0, r.stderr)
r = sh(CHECKED, "run", write("use foreign\nlibrary c:\n    abs(x: i32) -> i32\nprint(c.abs(-5))"), "--for=gpu")
check("but not run as if on another", r.returncode == 1 and "only acts as if" in r.stderr, r.stdout + r.stderr)
needs_system = {"menu.lil", "asking.lil"}  # they ask for the time or the keyboard
wrong = {}


small = ["gpu", "avr", "msp430"]  # lists cannot grow there, and two of them have little memory, so they may refuse an example for that
large = ",".join(m for m in JUDGES if m not in small)
REFUSALS = "cannot get longer in the context", "has room for", "only acts as if"


def everywhere(f):
    r = sh(CHECKED, "check", f, f"--for={large}")
    for m in small if r.returncode == 0 else []:
        q = sh(CHECKED, "check", f, f"--for={m}")
        if q.returncode and not any(s in q.stderr for s in REFUSALS):
            return f, q
        fits[m] = fits.get(m, 0) + (q.returncode == 0)
    return f, r


fits = {}


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    for f, r in pool.map(everywhere, sorted(glob.glob("../examples/*.lil"))):
        if r.returncode and os.path.basename(f) not in needs_system:
            wrong[os.path.basename(f)] = r.stderr[:300]
check("the examples fit every machine, or are refused for its memory", not wrong and min(fits.values()) > 5, wrong or fits)

ASK = "import resource, subprocess, sys; subprocess.run(sys.argv[1:], capture_output=True); print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)"
if os.name != "nt":
    def most(machines):  # only where the program fits: one that is refused is given up early and says nothing
        check(f"science.lil fits {machines}", sh(LILY, "check", "../examples/science.lil", f"--for={machines}").returncode == 0)
        return int(sh(sys.executable, "-c", ASK, LILY, "check", "../examples/science.lil", f"--for={machines}").stdout)

    two, all_ = most("linux,cortex-m"), most(large)
    check("seven machines take hardly more memory than two", all_ < two * 1.15, f"{two // 1024} MB and {all_ // 1024} MB")

if __name__ == "__main__":
    finish()
