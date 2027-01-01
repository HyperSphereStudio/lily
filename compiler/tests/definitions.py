"""The definitions of each operating system: the real headers must agree with them, and other languages must be able to use them."""

import importlib.util
import os
import re
import shutil
import sys

from common import LILY, check, finish, sh, tmp

OUT = "build/bindings"
shutil.rmtree(OUT, ignore_errors=True)
r = sh(LILY, "run", "tools/bindings.lil")
check("bindings are written for every system", r.returncode == 0 and len(os.listdir(OUT)) == 25, r.stdout + r.stderr)

# what the comments in the definitions say: the name that C has for it
HEADERS = {
    "posix": "fcntl.h poll.h sys/ioctl.h termios.h time.h unistd.h",
    "linux": "dirent.h sys/ioctl.h termios.h time.h unistd.h",
    "windows": "windows.h",
}
SAME = {
    "STDIN": "STDIN_FILENO",
    "STDOUT": "STDOUT_FILENO",
    "STDERR": "STDERR_FILENO",
    "DIRENT_NAME": "offsetof(struct dirent, d_name)",
    "TERMIOS_SIZE": "sizeof(struct termios)",
    "INVALID_HANDLE": "(uint64_t)INVALID_HANDLE_VALUE",
    "STD_INPUT_HANDLE": "(int)STD_INPUT_HANDLE",
    "STD_OUTPUT_HANDLE": "(int)STD_OUTPUT_HANDLE",
}


def questions(name):
    """C that compiles only if each number and each size is what the headers of the system say."""
    lines = open(f"library/{name}.lil").read().split("\n")
    yield "#define _GNU_SOURCE\n#include <stddef.h>\n#include <stdint.h>"
    for h in HEADERS[name].split():
        yield f"#include <{h}>"
    for line in lines:
        m = re.match(r"public (\w+) = (-?\w+)(?:\s+# (_\w+)?)?", line)
        if m:
            theirs = SAME.get(m[1]) or m[3] or m[1]
            yield f'_Static_assert({theirs} == {m[2]}{"u" if len(m[2]) == 18 else ""}, "{m[1]}");'
    for line in lines:
        m = re.match(r"public type (\w+):\s+# ((?:struct )?\w+)", line)
        if m:
            size = sh(LILY, "run", write_size(name, m[1])).stdout.strip()
            yield f'_Static_assert(sizeof({m[2]}) == {size}, "{m[1]}");'


def write_size(name, struct):
    path = f"{tmp}/size.lil"
    with open(path, "w") as f:
        f.write(f"use {name}\nprint(sizeof({struct}))\n")
    return path


for name, compiler in [
    ("posix", "gcc"),
    ("linux", "gcc"),
    ("linux", "aarch64-linux-gnu-gcc"),
    ("windows", "x86_64-w64-mingw32-gcc"),
]:
    if not shutil.which(compiler):
        print("skip", name, "because there is no", compiler)
        continue
    with open(f"{tmp}/ask.c", "w") as f:
        f.write("\n".join(questions(name)) + "\n")
    r = sh(compiler, "-std=gnu11", "-fsyntax-only", f"{tmp}/ask.c")
    check(
        f"{name}: the numbers and sizes are those of the real headers, says {compiler}",
        r.returncode == 0,
        r.stderr[:1500],
    )

systems = ("libc", "posix", "linux", "macos", "windows")
for name in systems:
    with open(f"{tmp}/t.c", "w") as f:
        f.write(f'#include "{name}defs.h"\nint main(void) {{ return 0; }}\n')
    r = sh("gcc", "-std=c11", "-Wall", "-Werror", "-fno-builtin", f"-I{OUT}", "-fsyntax-only", f"{tmp}/t.c")
    check(f"{name} in C compiles", r.returncode == 0, r.stderr[:900])
    if shutil.which("rustc"):
        r = sh(
            "rustc", "--crate-type", "lib", "--emit=metadata", "--edition", "2021", f"{OUT}/{name}.rs", "-o", f"{tmp}/x"
        )
        check(f"{name} in Rust compiles", r.returncode == 0, r.stderr[:900])
if shutil.which("mcs"):  # Mono is older than the type CLong
    with open(f"{tmp}/clong.cs", "w") as f:
        f.write("namespace System.Runtime.InteropServices { public struct CLong { public System.IntPtr Value; } }")
    files = [f"{OUT}/{name}.cs" for name in systems]
    r = sh("mcs", "-target:library", f"-out:{tmp}/x.dll", f"{tmp}/clong.cs", *files)
    check("all of them in C# compile", r.returncode == 0, (r.stdout + r.stderr)[:900])
if sys.platform == "linux":

    def python(name):
        spec = importlib.util.spec_from_file_location("bound_" + name, f"{OUT}/{name}.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    import ctypes

    posix, linux, _ = python("posix"), python("linux"), python("libc")
    t = posix.TimeSpec()
    good = posix.clock_gettime(linux.CLOCK_MONOTONIC, ctypes.byref(t)) == 0 and t.seconds > 0
    check("Python calls the system with them", good and posix.getpid() == os.getpid())

WRONG = [
    ("public X = 1\n    y: i32\n", "belongs to nothing"),
    ("public type A where packed:\n    y: i32\n", "only a plain struct"),
    ("public type A:\n    y: bool\n", "I don't know how 'bool' goes to another language"),
    ("f(x) = 3\n", "is neither a number"),
]
for source, want in WRONG:
    path = f"{tmp}/wrong.lil"
    with open(path, "w") as f:
        quoted = source.replace("\n", "\\n")
        f.write(f'use bindings\nprint(definitions("x", "{quoted}"))\n')
    r = sh(LILY, "run", path)
    if want:
        check(f"explains {source.splitlines()[-1].strip()!r}", want in r.stdout, r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
