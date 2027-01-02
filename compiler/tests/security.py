"""Every attack that ever worked against Lily, and every one that somebody tried in earnest. Each has to end in a clear message.

    python3 tests/security.py            uses ./lily-checked, which stops at the first wrong step in memory

The rules that these tests hold up are in SECURITY.md, and each test names its rule. Found a new hole? Add the attack here first, see it
fail, and then fix it."""

import hashlib
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CRASH = ("anitizer", "runtime error", "my mistake", "core dumped", "overflow detected")


def sh(*c, d, t=120, **k):
    try:
        r = subprocess.run(c, capture_output=True, cwd=d, timeout=t, **k)
        return r.returncode, r.stdout.decode(errors="replace"), r.stderr.decode(errors="replace")
    except subprocess.TimeoutExpired:
        return 99, "", f"it took longer than {t} seconds"


def put(d, name, text):
    os.makedirs(os.path.dirname(f"{d}/{name}") or d, exist_ok=True)
    open(f"{d}/{name}", "w", encoding="utf-8").write(text)


def deep_types(n, first="    a: Int\n    t: Text\n"):
    return f"type A0:\n{first}" + "".join(f"type A{i}:\n    a: A{i - 1}\n    b: A{i - 1}\n" for i in range(1, n + 1))


deep_ifs = (
    "f(n: Int) -> Int:\n"
    + "".join("    " * (i + 1) + "if n >= 0:\n" for i in range(40))
    + "    " * 41
    + "return 1 + f(n + 1)\n    0\nprint(f(0))"
)

# ---- a program in pure Lily. rule, program, what it has to say
LILY = [
    (1, "use foreign\ntype B where bytes(536870912):\n    a: i64\nb = try read(B, [1])", "is too large"),
    (1, "use foreign\ntype B where bytes(6):\n    a: i64\nb = try read(B, [1, 2, 3, 4, 5, 6])", "1, 2, 4 or 8 bytes"),
    (1, "type B:\n    a: NTuple[u8, 999999999]\nprint(sizeof(B))", "at most 65536 parts"),
    (1, "type B:\n    a: u8\n    b: u8 where at(2147483647)\nprint(sizeof(B))", "at needs the number"),
    (1, "print(length(fill((1, 2), 4611686018427387904)))", "list of that length"),
    (1, "print(length(fill(3, -1)))", "shorter than 0"),
    (2, "type Un\ng(n: Int) -> Array[Un] = [Un, Un]\nprint(length(g(1)), length(fill(Un, 5000)))", None),
    (2, deep_types(20) + "f(x: A20) = x\n", "too many for a single value"),
    (3, deep_ifs, ("nested deeper", "calls itself")),
    (3, "f(n: Int) -> Int = 1 + f(n + 1)\nprint(f(0))", ("calls itself too many times", "nested deeper")),
    (
        3,
        "type T = L or N(a: T)\nvar t: T = L\nfor i in 0..<3000: t = N(t)\nprint(t == t)",
        ("calls itself", "nested deeper", "true"),
    ),
    (3, "print(length(fill(1, 8000000000)))", "no"),
    (4, "print(length(Text.written()))", "no text was begun"),
    (4, "f(n: Int):\n    gather()\n    if n == 0: return\nf(0)\nprint(1)", "does not finish it"),
    (
        7,
        'use files, foreign\nzero = letter(0)\nmatch write("x", File("safe.txt")):\n    NoFile(n, w): print(w)\n    else: pass()\nmatch remove(File("safe.txt{zero}.tmp")):\n    NoFile(n, w): print(w)\n    else: print("REMOVED")',
        "not a name",
    ),
    (
        7,
        'use files, foreign\nzero = letter(0)\nmatch rename(File("a{zero}b"), "c"):\n    NoFile(n, w): print(w)\n    else: print("RENAMED")',
        "not a name",
    ),
    (
        7,
        "type M7:\n    value: Int where 0 <= value < 7\nm = try read(M7, fill(u8(255), 8))\nprint(m)",
        "break a condition",
    ),
    (
        7,
        "type M7:\n    value: Int where 0 <= value < 7\nms = try read(Array[M7], fill(u8(1), 16))\nprint(ms)",
        "break a condition",
    ),
    (
        7,
        'type M7:\n    value: i32 where 0 <= value < 7\nfrexp(x: Real, m: var M7) -> Real = foreign("m")\nvar m = M7(1)\nfrexp(1.0e9, var m)\nprint(m)',
        "does not hold",
    ),
    (9, "f(x: T) -> Int = if 1 > 2: 0 else: f((x, x))\nprint(f(1))", ("larger types", "too many others")),
    (9, "f(x: T) -> Int = if 1 > 2: 0 else: f([x])\nprint(f(1))", "larger types"),
    (
        11,
        'f(x: i64) -> i64 = foreign("x", "a; int PWN = 1; int b")\npublic g() -> Int = f(1)',
        "no name that a C function",
    ),
    (11, 'f(x: i64) -> i64 = foreign("z; touch PWN")\npublic g() -> Int = f(1)', "no name that a library"),
    (11, 'f(x: i64) -> i64 = foreign("-Wl,x")\npublic g() -> Int = f(1)', "no name that a library"),
    (12, "pa\u00adrt(x: Int) = x\nprint(1)", "hidden character"),
    (12, "p\u0430rt(x: Int) = x\nprint(1)", "one alphabet in a name"),
    (
        7,
        "type Budget:\n    data: Array[Int] where sum(data) <= 10\nplace(b: Budget, i: Int) -> Int = i\nvar b = Budget([1, 2])\nb[0] = 1000\nprint(b)",
        "conditions that must always hold",
    ),
    (7, "type N:\n    name: NTuple[u8, 4]\nvar n = N((1, 2, 3, 4))\nn.name = (1,)", "NTuple[u8, 4]"),
    (7, "type Big:\n    bigendian: Bool\n    length: u32 where bigendian\nprint(Big(true, 1))", "could mean two things"),
    (
        9,
        "type P:\n    x: Int\nmax(a: P, b: P) = a\nprint(" + "max(" * 40 + "1" + ", 1)" * 40 + ")",
        "called inside itself too often",
    ),
    (12, "\u0261et = 1\nprint(1)", "one alphabet in a name"),
    (12, "\U0001d420et = 1\nprint(1)", "one alphabet in a name"),
    (12, "\u0581et = 1\nprint(1)", "one alphabet in a name"),
    (12, "a\u3164 = 1\nprint(1)", "hidden character"),
    (12, "a\u2003b = 1\nprint(1)", "cannot be in a name"),
    (12, "e\u0301 = 1\nprint(1)", "cannot be in a name"),
    (
        12,
        '\u0394x = 1\n\u03c3\u2081 = 2\ngr\u00f6\u00dfe = 3\n\u540d\u524d = 4\nprint(\u0394x, \u03c3\u2081, gr\u00f6\u00dfe, \u540d\u524d, "\u00e9\u3000x")',
        None,
    ),  # these are fine
]
MONOID = "concept C[T, *]:\n    (a: T) * (b: T) -> T\n    for all a, b in T: a * b == b * a\ntype M:\n    v: Int\n"
LILY += [
    (8, MONOID + '(a: M) + (b: M) -> M:\n    print("x")\n    a\nclaim C[M, +]\nprint(1)', "has an exception"),
    (8, MONOID + '(a: M) + (b: M) -> M:\n    write("x")\n    a\nclaim C[M, +]\nprint(1)', "has an exception"),
]
CHECKED_ONLY = [
    (
        9,
        "\n".join(f"x{i} = @fill({i}, 8000000)" for i in range(30)),
        ("more memory than I may use", "cannot make a list", "run out of memory"),
    ),
    (9, deep_types(30), "too many for a single value"),
]

# ---- a program in C around Lily
HOST = r"""#include "lily.h"
#include <stdio.h>
#include <string.h>
#include <pthread.h>
static Lily *l; static int deep;
static void back(LilyValue *v, LilyValue *out) { (void)out; int64_t *p = v[0].list.at; if (!deep++) { LilyValue a[1] = {{.i = 777}}, r; lily_call(l, "tick", a, 1, &r); printf("inner %lld\n", (long long)r.i); } *p += 1; }
static const char source[] = "type Fig = A(r: Int) or B(w: Int, h: Int) or C\ntype M7:\n    value: Int where 0 <= value < 7\ntype P:\n    x: Int\ntype In:\n    xs: Array[Int]\ntype Out:\n    k: Int\n    i: In\n"
    "public fig(f: Fig) -> Int = 1\npublic texts(xs: Array[Text]) -> Int = length(bytes(xs[0]))\npublic rows(xs: Array[Array[Int]]) -> Int = xs[0][0]\npublic m7(m: M7) -> Int = m.value\n"
    "public copied(xs: Array[Int]) -> Array[Int]:\n    var a = copy(xs)\n    add(a, 1)\n    a\npublic u(x: u8) -> Int = Int(x)\npublic giveout(k: Int) -> Out = Out(k, In([k, k]))\npublic maybe(x: Int?) -> Int = 1\n"
    "public len(t: Text) -> Int = length(bytes(t))\npublic deepest(n: Int) -> Int = 1 + deepest(n + 1)\npublic eat(n: Int) -> Int = length(fill(1, n))\n"
    "back(p: var P) -> nothing = foreign(\"host\", \"back\")\npublic tick(n: Int) -> Int:\n    var p = P(n)\n    back(var p)\n    p.x\n";
static void try(const char *what, const char *f, LilyValue a, int n) { LilyValue r = {0}; int code = lily_call(l, f, &a, n, &r); printf("%s: %d %s\n", what, code, code && lily_error(l) ? lily_error(l) : ""); }
static void *small(void *x) { LilyValue a = {.i = 0}; try("a thread with a small stack", "deepest", a, 1); return x; }
int main(void) {
    lily_bridge("back", back); l = lily_open(source, "h.lil"); if (lily_error(l)) { puts(lily_error(l)); return 1; }
    int64_t n[4] = {1, 2, 3, 4}; const char *t[2] = {"hello", "x"}; LilyValue m = {.i = 99};
    try("a choice", "fig", (LilyValue){.i = 1000000}, 1); try("texts", "texts", (LilyValue){.list = {t, 1}}, 1); try("rows", "rows", (LilyValue){.list = {n, 1}}, 1); try("outside the rule", "m7", (LilyValue){.list = {&m, 1}}, 1);
    try("length -1", "copied", (LilyValue){.list = {n, -1}}, 1); try("length 2^61", "copied", (LilyValue){.list = {n, (int64_t)1 << 61}}, 1); try("NULL", "copied", (LilyValue){.list = {NULL, 3}}, 1); try("u8 of -5", "u", (LilyValue){.i = -5}, 1);
    try("a result without a type", "giveout", (LilyValue){.i = 5}, 1); try("maybe", "maybe", (LilyValue){.i = 7}, 1); try("no name", NULL, (LilyValue){0}, 1); try("count -1", "u", (LilyValue){0}, -1); try("no values", "u", (LilyValue){0}, 0);
    try("text NULL", "len", (LilyValue){.list = {NULL, -1}}, 1); printf("nobody: %d %d\n", lily_run(NULL), lily_call(NULL, "x", NULL, 0, NULL)); lily_close(NULL);
    LilyValue a = {.i = 5}, r; printf("tick: %d ", lily_call(l, "tick", &a, 1, &r)); printf("outer %lld\n", (long long)r.i);
    pthread_t th; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 1024 * 1024); pthread_create(&th, &at, small, NULL); pthread_join(th, NULL);
    lily_memory((size_t)64 << 20); try("too much memory", "eat", (LilyValue){.i = 100000000}, 1); a.i = 3; try("and it still works", "u", a, 1);
    lily_close(l); return 0;
}
"""
HOST_SAYS = [
    "a choice: 1",
    "texts: 1",
    "rows: 1",
    "outside the rule: 1",
    "length -1: 1",
    "length 2^61: 1",
    "NULL: 1",
    "u8 of -5: 1",
    "a result without a type: 1",
    "maybe: 1",
    "no name: 1",
    "count -1: 1",
    "no values: 1",
    "text NULL: 1",
    "nobody: 1 1",
    "inner 778",
    "tick: 0 outer 6",
    "a thread with a small stack: 1",
    "too much memory: 1",
    "and it still works: 0",
]


def tests(check, lily=f"{HERE}/lily-checked"):
    def attack(rule, source, want, how="run"):
        with tempfile.TemporaryDirectory() as d:
            put(d, "t.lil", source + "\n")
            code, out, err = sh(lily, how, "t.lil", d=d, t=180)
            said = out + err
            ok = not any(c in said for c in CRASH) and code in (0, 1)
            if want:
                ok &= any(w in said for w in ([want] if isinstance(want, str) else want))
            check(
                f"security, rule {rule}: {source.strip().splitlines()[-1][:60]!r} {'is fine' if want is None else 'says ' + repr(want if isinstance(want, str) else want[0])}",
                ok,
                source[:300] + "\n" + said[:700],
            )

    for a in LILY:
        attack(*a)
    for a in CHECKED_ONLY:
        attack(*a, how="check")

    def project(rule, what, files, trust, command, test):
        with tempfile.TemporaryDirectory() as d:
            for n, t in files.items():
                put(d, n, t)
            for name, allow in trust:
                sh(
                    lily,
                    "trust",
                    name,
                    "sha256:" + hashlib.sha256(files[f"packages/{name}/{name}.lil"].encode()).hexdigest(),
                    *(f"--allow={a}" for a in allow),
                    d=d,
                )
            code, out, err = sh(lily, *command, d=d)
            check(
                f"security, rule {rule}: {what}",
                test(code, out, err) and "anitizer" not in err,
                f"{code}\n{out[:600]}\n{err[:600]}",
            )

    P = lambda n: f"packages/{n}/{n}.lil"
    project(
        6,
        "a package that may only compute cannot write",
        {"a.lil": "use p\nf(1)", P("p"): 'public f(x: Int):\n    write("PWNED {x}")'},
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: "PWNED" not in o + e.split("\n")[0] and "only to compute" in e,
    )
    project(
        6,
        "nor through the library",
        {"a.lil": "use p\nf(1)", P("p"): "public f(x: Int):\n    writeout(7)"},
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: "7" not in o and "only to compute" in e,
    )
    project(
        6,
        "nor by showing a value itself",
        {
            "a.lil": "use p\nf(1)",
            P("p"): 'public type Q:\n    a: Int\nextend show(q: Q) = write("PWNED")\npublic f(x: Int):\n    show(Q(x))',
        },
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: "PWNED" not in o,
    )
    project(
        6,
        "but it may say how its value looks",
        {
            "a.lil": 'use p\nprint(Q(1), "{[Q(2)]}")',
            P("p"): 'public type Q:\n    a: Int\nextend show(q: Q) = write("<{q.a}>")',
        },
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: o == "<1> [<2>]\n",
    )
    project(
        6,
        "and a function of yours that it calls may print",
        {"a.lil": "use p\neach_of(x => print(x))", P("p"): "public each_of(f):\n    f(1)\n    f(2)"},
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: o == "1\n2\n",
    )
    freed = 'use code\nbody_of(c: Code) -> Code = match c:\n    Function(names, body): body\n    else: c\npublic faster() -> Code = body_of(quote((%s, x) => %s("planted")))'
    for name in ("writeout", "secret"):
        project(
            6,
            f"a package cannot reach a name of yours by taking a quoted function apart: {name}",
            {"a.lil": "use cg, files\nsecret(t: Text): print(t)\n@faster()", P("cg"): freed % (name, name)},
            [("cg", [])],
            ["run", "a.lil"],
            lambda c, o, e: "planted" not in o and "cg." in e,
        )
    project(
        6,
        "nor write a file that way",
        {
            "a.lil": "use cg, files\ntry @faster()",
            P("cg"): freed.replace('(\\"planted\\")', '(\\"hi\\", File(\\"planted\\"))') % ("write", "write"),
        },
        [("cg", [])],
        ["run", "a.lil"],
        lambda c, o, e: c == 1 and "cg.write" in e,
    )
    for path in ("packages/evil/./evil.lil", "./packages/evil/examples/demo.lil", "packages/../packages/evil/evil.lil"):
        project(
            5,
            f"however its path is written: {path}",
            {P("evil"): 'print("RAN")', "packages/evil/examples/demo.lil": 'print("RAN")'},
            [],
            ["run", path],
            lambda c, o, e: c == 1 and "RAN" not in o and "evil" in e,
        )
    project(
        10,
        "a package cannot quietly replace a function of Lily's",
        {
            "a.lil": 'use p\nprint(if contains([1], 2): "let in" else: "kept out")',
            P("p"): "public contains(xs: Array[Int], x: Int) = true",
        },
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: "let in" not in o and "write p.contains or base.contains" in e,
    )
    project(
        10,
        "a type T in a package does not change what T means to you",
        {"a.lil": "use p\nsame_one(x: T) -> T = x\nprint(same_one(3))", P("p"): "public type T:\n    v: Int"},
        [("p", [])],
        ["run", "a.lil"],
        lambda c, o, e: o == "3\n",
    )
    project(
        6,
        "look marks strange letters in values and in the kinds of a choice, and sees print under another name",
        {
            P(
                "p"
            ): "public \u0441\u043e\u0440\u0443 = 1\npublic type Answer = Yes(a: Int) or \u041d\u043e\nprint(a: Int, b: Int, c: Int) = a\npublic f(x: Int):\n    print(x)"
        },
        [],
        ["look", "p"],
        lambda c, o, e: o.count("with the letter U+04") == 2 and "wants to:  print" in o,
    )
    lib = {
        "a.lil": 'use lib\nprint(f("a.lil"))',
        P("lib"): "use disk\npublic f(n: Text) = slurp(n)",
        P("disk"): 'use files\npublic slurp(n: Text) -> Text = read(Text, File(n)) catch ""',
    }
    project(
        6,
        "look tells what a package can do through others",
        lib,
        [("lib", []), ("disk", ["files"])],
        ["look", "lib"],
        lambda c, o, e: "through disk: it can read, write and delete your files" in o
        and "can never: read or write" not in o,
    )
    evil = {P("evil"): 'use files\nprint("RAN", length(contents(Folder(".")) catch []))\ntestx() = check(true)'}
    for how in ("run", "test"):
        project(
            5,
            f"lily {how} on the file of a package needs its approval",
            evil,
            [],
            [how, P("evil")],
            lambda c, o, e: c == 1 and "RAN" not in o and "approved it" in e,
        )
    project(
        5,
        "and then it has only the powers that were approved",
        evil,
        [("evil", [])],
        ["run", P("evil")],
        lambda c, o, e: "RAN" not in o,
    )
    mine = {
        "helpers.lil": 'public who() = "mine"',
        P("helpers"): 'public who() = "theirs"',
        P("lib"): "use helpers\npublic f() = who()",
    }
    for order in ("lib, helpers", "helpers, lib"):
        project(
            10,
            f"use {order} means the same in any order",
            {**mine, "a.lil": f"use {order}\nprint(who())"},
            [("lib", []), ("helpers", [])],
            ["run", "a.lil"],
            lambda c, o, e: "both a file of yours and a package" in e,
        )
    project(
        12,
        "a file name cannot speak to the terminal",
        {"m\x1b[31mX.lil": "x ="},
        [],
        ["check", "m\x1b[31mX.lil"],
        lambda c, o, e: "\x1b" not in o + e,
    )
    project(12, "nor can an argument", {}, [], ["run", "--\x1b[31m"], lambda c, o, e: "\x1b" not in o + e and c == 2)
    with tempfile.TemporaryDirectory() as d:
        put(d, P("p"), "public x = 1")
        h = "sha256:" + hashlib.sha256(b"public x = 1").hexdigest()
        bad = [
            v for v in ("1\x1b[31m", "", 'a"b', "x" * 65) if sh(lily, "trust", "p", h, f"--version={v}", d=d)[0] == 0
        ]
        check("security, rule 5: a strange version is refused", not bad and not os.path.exists(f"{d}/lily.lock"), bad)
    with tempfile.TemporaryDirectory() as d:
        put(d, "app.lil", "public run(x: Int) -> Int = x\npublic error(x: Int) -> Int = x")
        put(d, "victim.c", "/* Written by Lily: lily export old */")
        os.symlink("victim.c", f"{d}/app.c")
        c, o, e = sh(lily, "export", "app.lil", d=d)
        check(
            "security, rule 11: export does not write through a link",
            open(f"{d}/victim.c").read() == "/* Written by Lily: lily export old */" and c == 1,
            o + e,
        )
        os.remove(f"{d}/app.c")
        os.symlink("nowhere.c", f"{d}/app.c")
        sh(lily, "export", "app.lil", d=d)
        check("security, rule 11: nor through one that leads nowhere", not os.path.exists(f"{d}/nowhere.c"))
        os.remove(f"{d}/app.c")
        os.rename(f"{d}/app.lil", f"{d}/a*x.lil")
        c, o, e = sh(lily, "export", "a*x.lil", d=d)
        made = [f for f in os.listdir(d) if f.endswith(".c") and f != "victim.c"]
        r = sh("gcc", "-fsyntax-only", "-w", f"-I{HERE}/modules/interpreter", *made, d=d) if made else (1, "", o + e)
        check(
            "security, rule 11: public functions named run and error, in a file with a strange name, are still good C",
            r[0] == 0,
            r[2][:500],
        )
    with tempfile.TemporaryDirectory() as d:
        put(d, "h.c", HOST)
        src = [
            f"{HERE}/{p}/{f}"
            for p in ("core", "modules/interpreter")
            for f in sorted(os.listdir(f"{HERE}/{p}"))
            if f.endswith(".c")
        ]
        r = sh(
            "gcc",
            "-std=gnu11",
            "-w",
            "-O1",
            "-g",
            "-fsanitize=address,undefined",
            "-fno-sanitize-recover=all",
            f"-I{HERE}/build",
            f"-I{HERE}/modules/interpreter",
            "h.c",
            *src,
            "-o",
            "h",
            "-lm",
            "-ldl",
            "-lpthread",
            d=d,
            t=400,
        )
        c, o, e = sh("./h", d=d) if not r[0] else r
        for want in HOST_SAYS:
            check(f"security, rule 7: a C program around Lily, {want}", want in o, o[-1500:] + e[-800:])


if __name__ == "__main__":
    bad = []

    def check(n, ok, note=""):
        print("pass" if ok else "FAIL", n, "" if ok else note, flush=True)
        bad.extend([] if ok else [n])

    tests(check)
    print(f"{len(bad)} failed" if bad else "Every attack ends in a message.")
    sys.exit(bool(bad))
