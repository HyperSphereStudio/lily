"""Lily calls C, C calls Lily, and files: with memory checks, in every context this machine has a compiler for."""

import glob
import hashlib
import os
import shutil
import subprocess
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CORE = glob.glob(f"{HERE}/core/*.c")
RUN = CORE + glob.glob(f"{HERE}/modules/interpreter/*.c")
CALLS = r"""use foreign, os
library m:
    cos(x: Real) -> Real
    cosf(x: f32) -> f32
    frexp(x: Real, e: var i32) -> Real
library c:
    strlen(t: Text) -> u64
    labs(x: i64) -> i64
    abs(x: i32) -> i32
    toupper(x: i32) -> i32
    snprintf(to: var Array[u8], n: u64, format: Text, ..., a: i32, b: Real, c: Text, d: Real, e: i32, f: i32, g: i32, h: Real, i: Real, j: Real, k: Real, l: Real) -> i32
    fopen(name: Text, mode: Text) -> Address
print(m.cos(1.0) == cos(1.0), c.strlen("héllo"), m.cosf(1.0), c.labs(-5), c.abs(-7), c.toupper(97))
var e: i32 = 0
m = m.frexp(10.0, var e)
print(m, e)
var line = fill(u8(0), 200)
n = c.snprintf(var line, 200, "%d %.2f %s %.1e %d %d %d %g %g %g %g %g", -42, 3.14159, "words", 12345.678, 1, 2, 3, 0.5, 1.5, 2.5, 3.5, 4.5)
print(n, Text.words(slice(line, 0, Int(n))))
print(setting("LILY_HAS_NO_SUCH"), exists(nowhere), read(Text, wide("é漢😀")), read(i16, [u8(254), u8(255)]))
a = memory(16)
write(bytes("abcdefgh"), a)
print(try read(Array[u8], after(a, 2), 3))
free(a)
none_such = c.fopen("/no/such/file", "r")
print(exists(none_such), lasterror(), whynot())
"""
SAID = f"true 6 {0.5403023} 5 7 65\n0.625 4\n48 -42 3.14 words 1.2e+04 1 2 3 0.5 1.5 2.5 3.5 4.5\nnone false é漢😀 -2\n[99, 100, 101]\nfalse 2 No such file or directory\n"
FILES = r"""use files
print(exists(File("a.txt")), contents(Folder(".")))
try write("one\ntwo\n", File("a.txt"))
try add(File("a.txt"), "three é\n")
print(length(lines(try read(Text, File("a.txt")))), exists(File("a.txt")))
try write("", File("empty"))
print(length(try read(Array[u8], File("empty"))))
try make(Folder("box"))
try rename(File("a.txt"), "box/b.txt")
print(contents(Folder("box")), contents(Folder(".")))
try remove(File("box/b.txt"))
try remove(Folder("box"))
print(read(Text, File("box/b.txt")))
print(remove(File("zork")), read(Text, File("bad\{0\}name")) catch "no")
big = for i in 0..<50000: u8(i % 251)
try write(big, File("big"))
print(try read(Array[u8], File("big")) == big, contents(Folder("nowhere")))
warn("to the side")
"""
LISTS = r"""library m:
    cos(x: Real) -> Real
library m:
    cos(x: Real) -> Real
    pow(x: Real, y: Real) -> Real
library c:
    abs(x: i32) -> i32
    snprintf(to: var Array[u8], room: u64, format: Text, ...) -> i32
type Cents:
    n: Int
extend convert(as: Type[i32], x: Cents) = i32(x.n)
find_it() -> Text:
    print("looking")
    "no_such_library, {"c"}"
library mine(find_it()):
    labs(x: i64) -> i64
library unused(find_it()):
    nobody_calls_this(x: i32) -> i32
print("start")
print(m.cos(0), m.pow(1, 7))
print(c.abs(Cents(-3)))
var line = fill(u8(0), 20)
n = c.snprintf(var line, length(line), "%d / %.2f", i32(7), 2.5)
print(Text.words(slice(line, 0, Int(n))))
print(mine.labs(-7))
print(mine.labs(-3))
"""
LILY = r"""use helper
type Point:
    x: Real
    y: Real
type Line:
    from: Point
    to: Point
    color: i16
type Lost:
    why: Text
library sensor(where_sensor()):
    read_sensor(channel: i32, scale: f32) -> f32
where_sensor() -> Text = "nobody asks this when a C compiler has put it in"
library sensor:
    sensor_say(text: Text, times: var i32)
cosine(x: Real) -> Real = foreign("m", "cos")
public area(w: Real, h: Real) -> Real = twice(w * h) / 2.0
public swapped(l: Line) -> Line = Line(l.to, l.from, -l.color)
public shift(p: var Point, by: Real): p.x += by
public greet(name: Text) -> Text = "hello, {name}"
public smooth(xs: var Array[Real]):
    for i in 1..<length(xs): xs[i] = (xs[i] + xs[i - 1]) / 2.0
public squares(n: Int) -> Array[i32] = for i in 1..n: i32(i * i)
public root(x: Real) -> Real or Lost:
    if x < 0.0: return Lost("no root below zero")
    sqrt(x)
public turn(double: Real) -> Real = cosine(double)
public measured(raw: Int) -> Int:
    if try hot(raw, var t) and t != 7: t else: -1
hot(raw: Int) -> Int or Lost: if raw > 100: Lost("too hot") else: raw * 2
public odd(n: Int) -> Bool = n % 2 == 1
public bump(n: var u8): n += 1
public average(n: Int) -> Real:
    var total = 0.0
    for _ in 1..n: total += Real(sensor.read_sensor(3, 0.5))
    var said: i32 = 1
    sensor.sensor_say("{total}", var said)
    total / Real(n) + Real(said)
public names(n: Int) -> Array[Text] = ["no type in C"]
print("run", area(2.0, 3.0))
"""
USE = r"""#include "shapes.h"
#include <stdio.h>
#include <string.h>
float read_sensor(int32_t c, float s) { static int n; return s * (float)(c + n++); }
void sensor_say(const char *t, int32_t *n) { printf("sensor %s\n", t); *n += 9; }
int main(void) {
    printf("%g %g\n", shapes_area(3, 4), shapes_turn(0)); shapes_Line l = {{1, 2}, {3, 4}, 5}; l = shapes_swapped(l); printf("%g %g %g %g %d\n", l.from.x, l.from.y, l.to.x, l.to.y, l.color);
    shapes_shift(&l.from, 10); printf("%g %s\n", l.from.x, shapes_greet("Zoe \"x\"?")); double xs[4] = {1, 2, 3, 4}; shapes_smooth(xs, 4); printf("%g %g\n", xs[1], xs[3]);
    int64_t n; const int32_t *q = shapes_squares(5, &n); printf("%d %d\n", (int)n, (int)q[4]); double r = shapes_root(-1); printf("%g [%s]\n", r, shapes_error()); r = shapes_root(9); printf("%g %s\n", r, shapes_error() ? "?" : "fine");
    uint8_t u = 254; shapes_bump(&u); printf("%d %d\n", u, shapes_odd(3)); shapes_bump(&u); printf("%d [%s]\n", u, shapes_error()); printf("%.4f\n", shapes_average(4)); printf("%d %d\n", (int)shapes_measured(20), (int)shapes_measured(200)); printf("%d\n", shapes_run()); fflush(stdout); shapes_close(); printf("%g\n", shapes_area(1, 1)); shapes_close(); return 0;
}
"""
USED = '12 1\n3 4 1 2 -5\n13 hello, Zoe "x"?\n1.5 3.125\n5 25\n0 [Lost("no root below zero")]\n3 fine\n255 1\n255 [shapes.lil:32: \'n + 1\' does not fit in u8]\nsensor 9.0\n12.2500\n40 -1\nrun 6.0\n0\n1\n'


def tests(check, lily):
    def sh(d, *a, **k):
        return subprocess.run(list(a), capture_output=True, text=True, cwd=d, timeout=600, **k)

    def put(d, name, text):
        os.makedirs(os.path.dirname(f"{d}/{name}") or d, exist_ok=True)
        open(f"{d}/{name}", "w").write(text)

    with tempfile.TemporaryDirectory() as d:
        put(d, "t.lil", CALLS)
        r = sh(d, lily, "run", "t.lil")
        check(
            "Lily calls C: numbers, texts, lists, what comes back, and the ... of C",
            r.stdout == SAID and not r.stderr,
            r.stdout + r.stderr[:500],
        )
        r = sh(d, lily, "core", "t.lil")
        check(
            "Core shows where such a function comes from", '= foreign("c", "snprintf", 3)' in r.stdout, r.stderr[:300]
        )
        for what, source, want in [
            ("a Bool", 'a(x: Bool) -> Int = foreign("c")', "I can't hand over 'x'"),
            ("no result", 'a(x: Int) = foreign("c")', "say what 'a' gives back"),
            (
                "a type with a Text in it",
                'type B:\n    w: Int\n    h: Text\nq(b: B) -> nothing = foreign("c")\nq(B(1, "a"))',
                "I can't hand over 'b'",
            ),
            (
                "proven code",
                'proven q(b: Int) -> (out: Int) = foreign("c")\nprint(q(1))',
                "proven code can't call other libraries",
            ),
            (
                "a name that is not there",
                'zork_q() -> Int = foreign("c")\nprint(zork_q())',
                "has nothing called 'zork_q'",
            ),
            (
                "a library that is not there",
                'f() -> Int = foreign("no_such_lib")\nprint(f())',
                "I can't find the library 'no_such_lib'",
            ),
            (
                "a second signature",
                "library m:\n    cos(x: Real) -> Real\nlibrary m:\n    cos(x: f32) -> f32\nprint(m.cos(1))",
                "m.cos has another signature on line 2",
            ),
            (
                "a number that does not fit",
                "library c:\n    abs(x: i32) -> i32\nprint(c.abs(5000000000))",
                "does not fit in i32",
            ),
            (
                "a Real where C wants a whole number",
                "library c:\n    abs(x: i32) -> i32\nx = 2.5\nprint(c.abs(x))",
                "say how to get there",
            ),
            (
                "what is not in the list",
                "library m:\n    cos(x: Real) -> Real\nprint(m.sin(1))",
                "'sin' is not in the list of library m",
            ),
            (
                "one value too many",
                "library m:\n    cos(x: Real) -> Real\nprint(m.cos(1, 2))",
                "m.cos takes 1 value, and here are 2",
            ),
            (
                "a library that needs itself to be found",
                'library z(place()):\n    f(n: i32) -> i32\nplace() -> Text = if z.f(1) > 2: "z" else: "y"\nprint(z.f(1))',
                "this needs the library 'z' itself",
            ),
            (
                "a place that is no text",
                "library z(3 + 4):\n    f(n: i32) -> i32\nprint(z.f(1))",
                "is Int, but Text is needed",
            ),
            ("an empty place", 'library z("" + ""):\n    f(n: i32) -> i32\nprint(z.f(1))', "it gave an empty text"),
            (
                "a place where nothing is",
                'library z("/no/" + "such.so"):\n    f(n: i32) -> i32\nprint(z.f(1))',
                "I can't find the library '/no/such.so'",
            ),
            ("a part of Lily itself", "use main", "a part of Lily itself"),
        ]:
            put(d, "t.lil", source)
            r = sh(d, lily, "run", "t.lil")
            check(
                f"foreign: {what} is refused kindly",
                r.returncode == 1 and want in r.stderr and "Sanitizer" not in r.stderr,
                r.stderr[:300],
            )
        put(d, "t.lil", LISTS)
        r = sh(d, lily, "run", "t.lil")
        check(
            "library: lists that go on, values that are converted, and a place that the program finds",
            r.stdout == "start\n1.0 1.0\n3\n7 / 2.50\nlooking\n7\n3\n" and not r.stderr,
            r.stdout + r.stderr[:500],
        )
    with tempfile.TemporaryDirectory() as d:
        put(d, "t.lil", FILES)
        r = sh(d, lily, "run", "t.lil")
        want = "false [t.lil]\n3 true\n0\n[b.txt] [box, empty, t.lil]\nNoFile(name: box/b.txt, why: No such file or directory)\n"
        check(
            "files are written, read, renamed, listed and removed",
            r.stdout.startswith(want) and "true NoFile(name: nowhere" in r.stdout and r.stderr == "to the side\n",
            r.stdout + r.stderr[:400],
        )
    for power, source in (
        ("files", 'use files\npublic f(x: Int) -> Int:\n    if exists(File("a")): 1 else: x'),
        ("foreign", 'labs(x: Int) -> Int = foreign("c")\npublic f(x: Int) -> Int = labs(x)'),
        ("foreign", "library c:\n    labs(x: i64) -> i64\npublic f(x: Int) -> Int = c.labs(x)"),
        ("foreign", "use foreign\npublic f(x: Int) -> Int = if exists(nowhere): 0 else: x"),
    ):
        with tempfile.TemporaryDirectory() as d:
            put(d, "packages/lib/lib.lil", source)
            put(d, "a.lil", "use lib\nprint(f(1))")
            h = "sha256:" + hashlib.sha256(source.encode()).hexdigest()
            look = sh(d, lily, "look", "lib").stdout
            sh(d, lily, "trust", "lib", h)
            no = sh(d, lily, "run", "a.lil")
            sh(d, lily, "trust", "lib", h, "--allow=" + power)
            yes = sh(d, lily, "run", "a.lil")
            check(
                f"packages: {power} only for those who may",
                f"--allow={power}" in look
                and "--allow=" + power in no.stderr
                and not no.stdout
                and yes.stdout == "1\n",
                look + no.stderr + yes.stdout + yes.stderr[:300],
            )
    with tempfile.TemporaryDirectory() as d:
        put(d, "shapes.lil", LILY)
        helper = "public twice(x: Real) = 2.0 * x\n"
        put(d, "packages/helper/helper.lil", helper)
        sh(d, lily, "trust", "helper", "sha256:" + hashlib.sha256(helper.encode()).hexdigest())
        put(d, "use.c", USE)
        r = sh(d, lily, "export", "shapes.lil")
        check(
            "lily export writes a header and a C file",
            "12 functions that C can call" in r.stdout and "names is not among them" in r.stdout,
            r.stdout + r.stderr[:500],
        )
        put(d, "other.lil", "public f(x: Int) = x")
        put(d, "other.c", "int mine;")
        r = sh(d, lily, "export", "other.lil")
        check(
            "and never replaces a file of yours",
            r.returncode == 1
            and open(f"{d}/other.c").read() == "int mine;"
            and "file other.c here that I didn't write" in r.stderr,
            r.stderr[:300],
        )
        shutil.rmtree(f"{d}/packages")
        os.remove(f"{d}/shapes.lil")
        os.remove(f"{d}/lily.lock")  # everything travels inside
        W = [
            "-std=gnu11",
            "-Wno-misleading-indentation",
            "-w",
            f"-I{HERE}/modules/interpreter",
            f"-I{HERE}/build",
            "-I.",
            "use.c",
            "shapes.c",
            *RUN,
        ]
        for where, cc, run in [
            (
                "with everything found while it runs",
                ["gcc", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"],
                [],
            ),
            ("with bridges only, made by clang", ["clang", "-O1", "-DLILY_BRIDGES_ONLY"], []),
            ("on a 64-bit ARM", ["aarch64-linux-gnu-gcc", "-O1", "-static", "-DLILY_BRIDGES_ONLY"], ["qemu-aarch64"]),
            (
                "on a 32-bit chip without an operating system",
                [
                    "arm-none-eabi-gcc",
                    "-Os",
                    "-mcpu=cortex-m7",
                    "-mthumb",
                    "-mfloat-abi=hard",
                    "-mfpu=fpv5-d16",
                    "--specs=rdimon.specs",
                    "-DLILY_BARE",
                    "-DLILY_BRIDGES_ONLY",
                ],
                ["qemu-arm", "-cpu", "cortex-m7"],
            ),
        ]:
            if not shutil.which(cc[0]) or (run and not shutil.which(run[0])):
                print("skip C calls Lily", where)
                continue
            r = sh(d, *cc, *W, "-o", "use", "-lm")
            out = sh(d, *run, "./use") if not r.returncode else r
            check(f"C calls Lily, {where}", out.stdout == USED and not out.stderr, out.stdout[-900:] + out.stderr[:900])
        if shutil.which("clang"):
            for chip in ("msp430", "avr", "riscv32", "armv7m-none-eabi", "i686", "riscv64", "powerpc", "mips"):
                put(
                    d,
                    "small.lil",
                    'type Port:\n    at: u64\nset_pin(p: Port, pin: u8, on: i8) -> nothing = foreign("board")\nsend(raw: Array[u8], n: u16) -> u16 = foreign("board")\npublic blink(pin: u8) -> i16:\n    set_pin(Port(0x25), pin, 1)\n    i16(send([u8(1)], 1))\n',
                )
                sh(d, lily, "export", "small.lil")
                r = sh(
                    d,
                    "clang",
                    f"--target={chip}",
                    *(["-mdouble=64"] if chip == "avr" else []),
                    "-std=c11",
                    "-ffreestanding",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-Wno-avr-rtlib-linking-quirks",
                    "-c",
                    f"-I{HERE}/modules/interpreter",
                    "-I.",
                    "small.c",
                    "-o",
                    "small.o",
                )
                check(f"bridges compile for {chip}", not r.returncode, r.stderr[:300])


if __name__ == "__main__":
    tests(lambda n, ok, note="": print("pass" if ok else "FAIL", n, "" if ok else note), f"{HERE}/lily-checked")
