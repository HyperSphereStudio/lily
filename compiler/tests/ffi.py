"""The testbed for calling C. It asks real C compilers, not a table that we wrote ourselves.

    python3 tests/ffi.py            everything that can run on this computer
    python3 tests/ffi.py --quick    fewer random cases
    python3 tests/ffi.py 1234       other random cases: the number is the seed. A failure prints the seed it came from

Three questions, each on every target that has a compiler and an emulator here. What is missing is named, never passed over in silence.

  1. places    Does every value arrive? Random C functions with up to 32 values, numbers and structs, are called through
               modules/interpreter/c_calls.c alone. Each gives back a number made from all it received, or one of its values.
               For a Mac and for Windows on ARM, clang writes the function by that system's rules, and it runs here in an emulator.
  2. bed       Does a whole Lily program get along with a C library? One program, the same on every target: structs by value, as a var
               and in lists, with packed, at, aligned, bytes and bigendian, and C checks every byte it gets.
               Once found while it runs (direct), and once with the bridges that `lily export` writes.
  3. refused   Does Lily say clearly what cannot be done?
"""

import os, random, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IN_C = {
    "i8": "int8_t",
    "i16": "int16_t",
    "i32": "int32_t",
    "i64": "int64_t",
    "u8": "uint8_t",
    "u16": "uint16_t",
    "u32": "uint32_t",
    "u64": "uint64_t",
    "f32": "float",
    "f64": "double",
}
SIZE = {k: int(k[1:]) // 8 for k in IN_C}
STEP, START, ALL = 0x100000001B3, 0xCBF29CE484222325, 2**64 - 1


def sh(*command, cwd=None, env=None):
    try:
        r = subprocess.run(
            [str(c) for c in command],
            capture_output=True,
            text=True,
            cwd=cwd,
            timeout=900,
            env={**os.environ, **(env or {})},
            errors="replace",
        )
    except FileNotFoundError as e:
        return subprocess.CompletedProcess(command, 127, "", str(e))
    r.stdout = r.stdout.replace("\r", "")
    return r


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    return path


# ---- random values and types, the same for both parts
def number(r, k):
    if k == "f32" or k == "f64":
        return r.choice([0.0, 1.0, -1.5, 0.25]) if r.random() < 0.2 else r.randint(-4000, 4000) / 8
    bits = 8 * SIZE[k]
    low, high = (0, 2**bits - 1) if k[0] == "u" else (-(2 ** (bits - 1)), 2 ** (bits - 1) - 1)
    return r.choice([low, high, 0, 1]) if r.random() < 0.4 else r.randint(low, high)


def bits_of(k, v):
    if k == "u32" and v == 2**32 - 1:
        return 2**33 - 1  # see C_BASE
    return (
        struct.unpack({4: "<I", 8: "<Q"}[SIZE[k]], struct.pack("<f" if k == "f32" else "<d", v))[0]
        if k[0] == "f"
        else v & (2 ** (8 * SIZE[k]) - 1)
    )


def mix(h, k, v):
    return ((h ^ bits_of(k, v)) * STEP) & ALL


def c_number(k, v):
    if k[0] == "f":
        return f"{v!r}{'f' if k == 'f32' else ''}"
    if k == "i64":
        return f"(int64_t)({v + 1}LL - 1)"
    return f"{v}ULL" if k == "u64" else f"{v}" + ("u" if k == "u32" else "")


class Struct:
    """fields: name, type (a number or a Struct), how many (None if it is no list), and the words of Lily about it"""

    def __init__(s, name, fields, words=()):
        s.name, s.fields, s.words = name, fields, words

    def packed(s):
        return next((int(re.sub(r"\D", "", w) or 1) for w in s.words if w.startswith("packed")), 0)


def parts(t, v):  # every number in a value, in order
    if isinstance(t, str):
        return [(t, v)]
    return [p for (n, k, many, w), x in zip(t.fields, v) for y in (x if many is not None else [x]) for p in parts(k, y)]


def value(r, t):
    return (
        number(r, t)
        if isinstance(t, str)
        else [value(r, k) if many is None else [value(r, k) for _ in range(many)] for n, k, many, w in t.fields]
    )


def hashed(t, v, h=START):
    for k, x in parts(t, v):
        h = mix(h, k, x)
    return h


C_BASE = (
    f"""#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#define MIX(h, b) (((h) ^ (b)) * {STEP}ULL)
static inline uint64_t of_f32(float f) {{ uint32_t u; __builtin_memcpy(&u, &f, 4); return u; }}
static inline uint64_t of_f64(double d) {{ uint64_t u; __builtin_memcpy(&u, &d, 8); return u; }}
"""
    + "".join(
        f"static inline uint64_t of_{k}({c} x) {{ return (u{'' if c[0] == 'u' else ''}int{k[1:]}_t)x; }}\n"
        for k, c in IN_C.items()
        if k[0] != "f" and k != "u32"
    )
    + """static inline uint64_t of_u32(uint32_t x) { /* RISC-V wants these with a sign, and a comparison shows whether they have it */
    return x == 0xFFFFFFFFu ? 0x1FFFFFFFFULL : x; }
"""
)


def c_type(t):
    return IN_C[t] if isinstance(t, str) else "struct " + t.name


def c_struct(s):  # as a person would write it in a header
    out = [f"struct {s.name} {{"]
    for n, k, many, words in s.fields:
        out.append(f"    {c_type(k)} {n}{'' if many is None else f'[{many}]'};")
    return (
        "\n".join(
            ([f"#pragma pack(push, {s.packed()})"] if s.packed() else [])
            + out
            + ["};"]
            + (["#pragma pack(pop)"] if s.packed() else [])
        )
        + "\n"
    )


def c_mix(t, at):
    return (
        f"h = MIX(h, of_{t}({at}));"
        if isinstance(t, str)
        else " ".join(
            c_mix(k, f"{at}.{n}" + ("" if many is None else f"[{i}]"))
            for n, k, many, w in t.fields
            for i in range(1 if many is None else many)
        )
    )


def c_value(t, v):
    return (
        c_number(t, v)
        if isinstance(t, str)
        else "{"
        + ", ".join(
            c_value(k, x) if many is None else "{" + ", ".join(c_value(k, y) for y in x) + "}"
            for (n, k, many, w), x in zip(t.fields, v)
        )
        + "}"
    )


# ======== 1. places
def small_struct(r, name, others):
    kinds = r.choice([["f32"], ["f64"], ["f32", "f64"], ["i32", "f32"], ["i64", "f64"], list(IN_C), list(IN_C)])
    fields = []
    for i in range(r.choice([1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 7])):
        fields.append(
            (
                f"f{i}",
                r.choice(others) if others and r.random() < 0.1 else r.choice(kinds),
                r.randint(1, 3) if r.random() < 0.15 else None,
                (),
            )
        )
    return Struct(name, fields, ["packed"] if r.random() < 0.15 else [])


def signature(r):
    how = r.random()
    n = r.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 16, 17, 20, 24, 31, 32])
    if how < 0.15:
        return [r.choice(["f64", "f32"]) for _ in range(n)]  # real numbers only
    if how < 0.30:
        return [r.choice([k for k in IN_C if k[0] != "f"]) for _ in range(n)]  # whole numbers only
    if how < 0.40:
        return ["i64"] * r.randint(5, 9) + [
            r.choice(["i8", "i16", "u8", "i32", "f32"]) for _ in range(r.randint(1, 9))
        ]  # small ones side by side on the stack
    return [r.choice(list(IN_C)) for _ in range(n)]


def places(seed, count):
    """the functions, and a program that calls each through c_call and compares"""
    r = random.Random(seed)
    structs = []
    funcs = []
    tests = []
    for i, (k, n) in enumerate([("f32", 4), ("f64", 3), ("f64", 4)]):
        structs.append(Struct(f"S{i}", [(f"f{j}", k, None, ()) for j in range(n)]))
    for i in range(3, 40):
        structs.append(small_struct(r, f"S{i}", [s for s in structs if len(parts(s, value(r, s))) < 5]))
    for i in range(count):
        takes = signature(r)
        dots = len(takes)
        if i % 10 == 0:  # a struct of reals that no longer fits into the registers, and then more reals
            takes = (
                [r.choice(["f64", "f32"]) for _ in range(r.randint(4, 7))]
                + [r.choice(structs[:3])]
                + [r.choice(["f64", "f32", "i32"]) for _ in range(r.randint(1, 6))]
            )
            dots = len(takes)
        elif r.random() < 0.6:
            for _ in range(r.choice([1, 1, 2, 3])):
                takes.insert(r.randint(0, len(takes)), r.choice(structs))
            takes = takes[:32]
            dots = len(takes)
            while sum(len(parts(t, value(r, t))) for t in takes) > 40 and takes:
                takes.pop()
                dots = len(takes)
        elif takes and r.random() < 0.3:
            dots = r.randint(1, len(takes))
            takes = [
                (
                    k
                    if j < dots or isinstance(k, Struct)
                    else {"i8": "i32", "i16": "i32", "u8": "u32", "u16": "u32", "f32": "f64"}.get(k, k)
                )
                for j, k in enumerate(takes)
            ]
        values = [value(r, t) for t in takes]
        echo = r.randrange(dots) if dots and r.random() < 0.4 else None
        gives = "u64" if echo is None else takes[echo]
        named = ", ".join(f"{c_type(t)} a{j}" for j, t in enumerate(takes[:dots])) or "void"
        more = "".join(f" {c_type(t)} a{j} = va_arg(l, {c_type(t)});" for j, t in enumerate(takes) if j >= dots)
        body = (f"va_list l; va_start(l, a{dots - 1});{more} va_end(l); " if dots < len(takes) else "") + (
            "return a%d;" % echo
            if echo is not None
            else f"uint64_t h = {START}ULL; " + " ".join(c_mix(t, f"a{j}") for j, t in enumerate(takes)) + " return h;"
        )
        funcs.append(f"{c_type(gives)} f{i}({named}{', ...' if dots < len(takes) else ''}) {{ {body} }}")
        h = START
        for t, v in zip(takes, values):
            h = hashed(t, v, h)
        tests.append((i, takes, values, dots, gives, h if echo is None else hashed(gives, values[echo]), echo))
    types = "".join(c_struct(s) for s in structs)

    def handed(t, v, at):
        if not isinstance(t, str):
            return f"struct_handed(&{at}, sizeof {at}, _Alignof({c_type(t)}), parts_{t.name}, {len(parts(t, value(r, t)))})"
        return f"(Handed){{.kind = HANDED_{'REAL' if t[0] == 'f' else 'WHOLE'}, .size = {SIZE[t]}, .align = {SIZE[t]}, .bits = {bits_of(t, v) if t[0] == "f" else v & ALL}ULL}}"

    def part_list(t, base="0"):
        if isinstance(t, str):
            return [f"{{{base}, {SIZE[t]}, {'true' if t[0] == 'f' else 'false'}}}"]
        return [
            p
            for n, k, many, w in t.fields
            for i in range(1 if many is None else many)
            for p in part_list(k, f"{base} + (int)offsetof({c_type(t)}, {n})" + (f" + {i} * (int)sizeof({c_type(k)})"))
        ]

    main = [
        '#include "inside.h"',
        "#include <stdio.h>",
        "#include <string.h>",
        C_BASE,
        types,
        "uint64_t c_widen(uint64_t u, int bits) { u &= ((uint64_t)1 << bits) - 1; return u >> (bits - 1) ? u | ~(uint64_t)0 << bits : u; }",
        "static Handed struct_handed(void *at, size_t size, size_t align, const CPart *part, int n) { return (Handed){.kind = HANDED_STRUCT, .size = (int)size, .align = (int)align, .at = at, .part = size <= 32 ? part : NULL, .nparts = size <= 32 ? n : 0}; }",
        "static int bad;",
    ]
    main += [f"static const CPart parts_{s.name}[] = {{{', '.join(part_list(s))}}};" for s in structs]
    for i, takes, values, dots, gives, want, echo in tests:
        b = [f"extern char f{i}[];", f"static void test{i}(void) {{"]
        b += [
            f"    struct {t.name} s{j} = {c_value(t, v)};"
            for j, (t, v) in enumerate(zip(takes, values))
            if not isinstance(t, str)
        ]
        b.append(
            f"    Handed v[] = {{{', '.join(handed(t, v, f's{j}') for j, (t, v) in enumerate(zip(takes, values))) or '{.size = 8}'}}};"
        )
        if isinstance(gives, str):
            b.append(
                f"    Handed back = {{.kind = HANDED_{'REAL' if gives[0] == 'f' else 'WHOLE'}, .size = {SIZE[gives]}}};"
            )
        else:
            b.append(
                f"    {c_type(gives)} out; memset(&out, 7, sizeof out); Handed back = struct_handed(&out, sizeof out, _Alignof({c_type(gives)}), parts_{gives.name}, {len(parts(gives, value(r, gives)))});"
            )
        said = ", ".join(
            (
                c_type(t)
                if isinstance(t, str)
                else "{" + "; ".join(k for k, _ in parts(t, v)) + ("} packed" if t.packed() else "}")
            )
            for t, v in zip(takes, values)
        )
        b.append(
            f"    const char *wrong = c_call((void *)f{i}, v, {len(takes)}, {dots}, &back); uint64_t h = {START}ULL;"
        )
        if echo is None:
            b.append("    h = back.bits;")
        elif isinstance(gives, str):
            b.append(
                f"    h = MIX(h, of_{gives}(({IN_C[gives]})back.bits));"
                if gives[0] != "f"
                else f"    h = MIX(h, back.bits & {2**(8 * SIZE[gives]) - 1}ULL);"
            )
        else:
            b.append("    " + c_mix(gives, "out"))
        b.append(
            f'    if (wrong ? !strstr(wrong, "256 bytes") : h != {want}ULL) {{ bad++; printf("function {i} ({said}), {dots} before the dots, gives {"a number from all" if echo is None else f"value {echo}"}: %s\\n", wrong ? wrong : "wrong value"); }}\n}}'
        )
        main += b
    main.append(
        "int main(void) {\n"
        + "\n".join(f"    test{i}();" for i in range(count))
        + f'\n    printf("%d of {count} wrong\\n", bad); return bad != 0;\n}}'
    )
    return C_BASE + types + "\n".join(funcs) + "\n", "\n".join(main) + "\n"


def as_linux(text, system):
    """The machine code is the same everywhere; only the words around it differ. So a function that clang wrote for a Mac or for Windows can be built here."""
    out = []
    comment = {"mac-arm": ";", "mac-intel": "##", "windows-arm": "//"}[system]
    for line in text.split("\n"):
        line = line.split(comment)[0].rstrip()
        m = re.match(r"_?(f\d+):$", line.strip())
        if m:
            out += [f".globl {m[1]}", f"{m[1]}:"]
            continue
        if not line.strip() or re.match(r"\s*\.(?!p2align)", line) or '"' in line:
            continue
        out.append(re.sub(r"\b_(mem\w+)", r"\1", line))
    return ".text\n" + "\n".join(out) + "\n.section .note.GNU-stack\n"


CALM = ["-fno-stack-protector", "-fno-vectorize", "-fno-slp-vectorize", "-fno-asynchronous-unwind-tables"]
# name, the compiler for Lily's side, the compiler for the function, more for Lily's side, how to run it
PLACES = [
    ("Intel/AMD, Linux, gcc", "gcc", ["gcc", "-O2"], [], []),
    ("Intel/AMD, Linux, gcc without optimising", "gcc", ["gcc", "-O0"], [], []),
    ("Intel/AMD, Linux, clang", "gcc", ["clang", "-O2"], [], []),
    ("Intel/AMD, Mac rules", "gcc", ["mac-intel", "x86_64-apple-macos11"], [], []),
    ("Intel/AMD, Windows", "x86_64-w64-mingw32-gcc", ["x86_64-w64-mingw32-gcc", "-O2"], [], ["wine"]),
    ("ARM 64, Linux, gcc", "aarch64-linux-gnu-gcc", ["aarch64-linux-gnu-gcc", "-O2"], ["-static"], ["qemu-aarch64"]),
    (
        "ARM 64, Linux, clang",
        "aarch64-linux-gnu-gcc",
        ["clang", "--target=aarch64-linux-gnu", "-O2"],
        ["-static"],
        ["qemu-aarch64"],
    ),
    (
        "ARM 64, Mac rules",
        "aarch64-linux-gnu-gcc",
        ["mac-arm", "arm64-apple-macos11"],
        ["-static", "-DLILY_TEST_AS_MAC"],
        ["qemu-aarch64"],
    ),
    (
        "ARM 64, Windows rules",
        "aarch64-linux-gnu-gcc",
        ["windows-arm", "aarch64-w64-mingw32"],
        ["-static", "-DLILY_TEST_AS_WINDOWS"],
        ["qemu-aarch64"],
    ),
    ("RISC-V 64, Linux, gcc", "riscv64-linux-gnu-gcc", ["riscv64-linux-gnu-gcc", "-O2"], ["-static"], ["qemu-riscv64"]),
    (
        "RISC-V 64, Linux, clang",
        "riscv64-linux-gnu-gcc",
        ["clang", "--target=riscv64-linux-gnu", "-march=rv64gc", "-mabi=lp64d", "-O2"],
        ["-static"],
        ["qemu-riscv64"],
    ),
]
if (
    shutil.which("wine") and "WINEPREFIX" not in os.environ
):  # a Windows of its own, so nothing that is installed here matters
    os.environ.update(WINEPREFIX=os.path.join(tempfile.gettempdir(), f"lily-wine-{os.getuid()}"), WINEDEBUG="-all")


def missing(*programs):
    return [p for p in programs if p and not shutil.which(p)]


def try_places(check, skip, seed, count, tool="gcc"):
    with tempfile.TemporaryDirectory() as d:
        functions, main = places(seed, count)
        write(f"{d}/f.c", functions)
        write(f"{d}/main.c", main)
        I = [f"-I{HERE}/modules/interpreter", f"-I{HERE}/build"]
        for name, cc, theirs, more, run in PLACES:
            system = theirs[0] if "-" in theirs[0] and theirs[0].split("-")[0] in ("mac", "windows") else None
            gone = missing(cc, "clang" if system else theirs[0], *run[:1])
            if gone:
                skip(f"places: {name}", gone)
                continue
            if system:
                r = sh(
                    "clang",
                    f"--target={theirs[1]}",
                    "-O1",
                    "-w",
                    "-ffreestanding",
                    "-nostdlibinc",
                    *CALM,
                    "-S",
                    "f.c",
                    "-o",
                    "f.s",
                    cwd=d,
                )
                if not r.returncode:
                    write(f"{d}/f.s", as_linux(open(f"{d}/f.s").read(), system))
                    r = sh(cc, "-c", "f.s", "-o", "f.o", cwd=d)
            else:
                r = sh(*theirs, "-w", "-ffreestanding", *(CALM[:1]), "-c", "f.c", "-o", "f.o", cwd=d)
            if not r.returncode:
                r = sh(
                    cc,
                    "-std=gnu11",
                    "-O2",
                    "-Wall",
                    *more,
                    *I,
                    "main.c",
                    f"{HERE}/modules/interpreter/c_calls.c",
                    "f.o",
                    "-o",
                    "t.exe",
                    "-lm",
                    cwd=d,
                )
            if not r.returncode:
                r = sh(*run, "./t.exe" if run != ["wine"] else "t.exe", cwd=d)
            check(
                f"places: {name}",
                r.returncode == 0 and f"0 of {count} wrong" in r.stdout,
                f"(seed {seed}) " + (r.stdout[-1500:] + r.stderr[-1200:]),
                f"{count} random functions",
            )


# ======== 2. bed
def layout_struct(r, name, others, kinds):
    """a struct with words about its layout. Places far from the start are safe on every chip, whatever it puts in front of them"""
    fields = []
    words = []
    how = r.random()
    swap = r.random() < 0.2
    for i in range(r.randint(2, 6)):
        k = r.choice(others) if others and r.random() < 0.2 else r.choice(kinds)
        w = []
        if not isinstance(k, Struct) and SIZE[k] > 1 and r.random() < 0.3:
            w.append(r.choice(["bigendian", "bigendian", "littleendian"]))
        if i and how > 0.7 and r.random() < 0.3:
            w.append(f"at({256 * i + 16 * r.randint(0, 3)})")
        fields.append((f"f{i}", k, r.randint(1, 5) if r.random() < 0.25 else None, tuple(w)))
    if how < 0.25:
        words.append(r.choice(["packed", "packed", "packed(2)", "packed(4)"]))
    if 0.2 < how < 0.35:
        words.append("aligned(16)")
    if 0.5 < how < 0.6:
        words.append(f"bytes({2048 + 64 * r.randint(0, 3)})")
    if swap:
        words.append("bigendian")
    return Struct(name, fields, words)


def wanted_at(words):
    return next((int(w[3:-1]) for w in words if w.startswith("at(")), None)


def turned(s):
    return "bigendian" in s.words or any(
        "bigendian" in w or "littleendian" in w or (isinstance(k, Struct) and turned(k)) for n, k, m, w in s.fields
    )


def whole_ok(s):  # as a whole only if it is small, as in real libraries
    return (
        not turned(s)
        and not any(w.startswith(("aligned", "bytes")) for w in s.words)
        and not any(wanted_at(w) for n, k, m, w in s.fields)
        and not any(isinstance(k, Struct) and not whole_ok(k) for n, k, m, w in s.fields)
    )


def c_layout(s):
    """the same struct, written by a person who knows C: gaps are fields that nobody uses, and the C compiler works out how long they are"""
    size = next((int(w[6:-1]) for w in s.words if w.startswith("bytes")), None)
    align = next((int(w[8:-1]) for w in s.words if w.startswith("aligned")), None)
    out = ""
    lines = []
    n_before = 0
    begin, end = (f"#pragma pack(push, {s.packed()})\n", "#pragma pack(pop)\n") if s.packed() else ("", "")

    def end_of(last):  # where the field before ends: asked of a struct that stops there
        nonlocal out, n_before
        n_before += 1
        out += f"{begin}struct {s.name}_{n_before} {{ {' '.join(lines)} }};\n{end}"
        return f"(offsetof(struct {s.name}_{n_before}, {last}) + sizeof(((struct {s.name}_{n_before} *)0)->{last}))"

    last = None
    for n, k, many, words in s.fields:
        at = wanted_at(words)
        if at is not None and last:
            lines.append(f"uint8_t before_{n}[{at} - {end_of(last)}];")
        lines.append(f"{c_type(k)} {n}{'' if many is None else f'[{many}]'};")
        last = n
    if size:
        lines.append(f"uint8_t rest[{size} - {end_of(last)}];")
    return (
        out
        + f"{begin}struct {s.name} {{ {' '.join(lines)} }}{f' __attribute__((aligned({align})))' if align else ''};\n{end}"
    )


def order_of(words, order):
    return 1 if "bigendian" in words else -1 if "littleendian" in words else order


def c_fill(t, v, at, order=0):  # every number into its place, the high byte first where that is asked for
    if isinstance(t, str):
        return f"put(&{at}, {bits_of(t, v) if t[0] == 'f' else v & (2**(8 * SIZE[t]) - 1)}ULL, {SIZE[t]}, {order});"
    order = order_of(t.words, order)
    return " ".join(
        c_fill(k, y, f"{at}.{n}" + ("" if many is None else f"[{j}]"), order_of(w, order))
        for (n, k, many, w), x in zip(t.fields, v)
        for j, y in enumerate([x] if many is None else x)
    )


def l_type(t):
    return t if isinstance(t, str) else t.name


def l_value(t, v):
    if isinstance(t, str):
        return repr(float(v)) if t[0] == "f" else str(v)
    return (
        f"{t.name}("
        + ", ".join(
            l_value(k, x) if many is None else "(" + ", ".join(l_value(k, y) for y in x) + (",)" if len(x) == 1 else ")")
            for (n, k, many, w), x in zip(t.fields, v)
        )
        + ")"
    )


def l_struct(s):
    w = lambda words: " where " + ", ".join(words) if words else ""
    return f"type {s.name}{w(s.words)}:\n" + "".join(
        f"    {n}: {l_type(k) if many is None else f'NTuple[{l_type(k)}, {many}]'}{w(words)}\n"
        for n, k, many, words in s.fields
    )


OWN_C = """
typedef struct { void *at; long tall; size_t many; signed char c; } Machine;      /* as wide as this machine has them */
long machine(Machine m, const Machine *p) { return m.tall == p->tall && m.at == p->at && m.many == 7 && p->c == -3 && m.c == -3 ? m.tall + 1 : -1; }
typedef struct { char name[16]; int32_t age; } Person;
void birthday(Person *p) { p->age++; for (char *c = p->name; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; }
const Person *oldest(const Person *p, int32_t n) { const Person *b = p; for (int32_t i = 1; i < n; i++) if (p[i].age > b->age) b = &p[i]; return b; }
const char *name_or_nothing(int32_t n) { return n ? "Zo\\xc3\\xab" : NULL; }
double dots(int32_t n, ...) { va_list l; double d = 0; va_start(l, n); for (int32_t i = 0; i < n; i++) d = d * 10 + (i % 2 ? va_arg(l, double) : va_arg(l, int)); va_end(l); return d; }
uint8_t small_u(uint8_t x) { return x + 1; }
int8_t small_i(int8_t x) { return x - 1; }
float half(float x) { return x / 2; }
"""
OWN_LILY = """
type Machine:
    at: Address
    tall: Clong
    many: Csize
    c: i8
machine(m: Machine, p: var Machine) -> Clong = foreign("LIB")
var m = Machine(nowhere, Clong(-70000), Csize(7), -3)
say("as wide as the machine has it", machine(Machine(nowhere, Clong(-70000), Csize(7), -3), var m) == Clong(-69999))
type Person:
    name: NTuple[u8, 16]
    age: i32
birthday(p: var Person) -> nothing = foreign("LIB")
oldest(ps: Array[Person], n: i32) -> Address = foreign("LIB")
var zoe = Person(withzero(NTuple[u8, 16], "zoe"), 41)
birthday(var zoe)
say("letters in a struct", untilzero(zoe.name) == "ZOE" and zoe.age == 42)
place = memory(2 * sizeof(Person))
write([zoe, Person(withzero(NTuple[u8, 16], "bo"), 50)], place)
both = try read(Array[Person], place, 2)
say("through an address", untilzero(both[1].name) == "bo" and offsetof(Person.age) == 16)
free(place)
name_or_nothing(n: i32) -> Text? = foreign("LIB")
say("a text or nothing", (name_or_nothing(1) catch "none") == "Zoë" and (name_or_nothing(0) catch "none") == "none")
dots(n: i32, a: i32, b: Real, c: i32, d: f32) -> Real = foreign("LIB", "dots", 1)
dots(n: i32, a: i32) -> Real = foreign("LIB", "dots", 1)
say("the same function with other values", dots(1, 7) == 7.0)
say("after the dots", dots(4, 1, 2.5, 3, 4.25) == 1284.25)
small_u(x: u8) -> u8 = foreign("LIB")
small_i(x: i8) -> i8 = foreign("LIB")
half(x: f32) -> f32 = foreign("LIB")
say("small numbers", small_u(254) == 255 and small_u(255) == 0 and small_i(-127) == -128 and half(0.5) == 0.25)
"""


def bed(seed, count):
    r = random.Random(seed)
    kinds = list(IN_C)
    structs = []
    c = [
        C_BASE,
        "#include <string.h>",
        "static int low_first(void) { uint16_t one = 1; return *(unsigned char *)&one; }",
        "static void put(void *at, uint64_t bits, int size, int order) { unsigned char *p = at; for (int i = 0; i < size; i++) p[order > 0 || (!order && !low_first()) ? size - 1 - i : i] = (unsigned char)(bits >> 8 * i); }",
        OWN_C,
    ]
    l = ["use foreign", 'say(what: Text, ok: Bool): print(if ok: "ok" else: "WRONG", what)']

    def both(name, takes, gives, body):
        l.append(f'{name}({takes}) -> {gives} = foreign("LIB")')
        c.append(body)

    for i in range(count):
        s = layout_struct(
            r,
            f"S{i}",
            [
                x
                for x in structs
                if len(parts(x, value(r, x))) < 6
                and not any(w.startswith(("bytes", "aligned")) for w in x.words)
                and not any(wanted_at(w) for n, k, m, w in x.fields)
            ],
            kinds,
        )
        structs.append(s)
        n = s.name
        v, w = value(r, s), value(r, s)
        T = f"struct {n}"
        c.append(c_layout(s))
        l.append(l_struct(s))
        c.append(
            f"static void first_{n}({T} *s) {{ memset(s, 0, sizeof *s); {c_fill(s, v, '(*s)')} }}\nstatic void second_{n}({T} *s) {{ memset(s, 0, sizeof *s); {c_fill(s, w, '(*s)')} }}"
        )
        l += [f"a{i} = {l_value(s, v)}", f"b{i} = {l_value(s, w)}"]
        both(
            f"same_{n}",
            "raw: Array[u8], n: i32",
            "i32",
            f"int32_t same_{n}(const void *p, int32_t n) {{ {T} s; first_{n}(&s); return n == (int32_t)sizeof s && !memcmp(p, &s, sizeof s); }}",
        )
        l.append(f'say("{n}: C has the same bytes", same_{n}(bytes(a{i}), i32(sizeof({n}))) == 1)')
        l.append(f"r{i} = try read({n}, bytes(a{i}))")
        l.append(f'say("{n}: and back", r{i} == a{i})')
        both(
            f"swap_{n}",
            f"s: var {n}",
            "i32",
            f"int32_t swap_{n}({T} *p) {{ {T} s; first_{n}(&s); int ok = !memcmp(p, &s, sizeof s) && (uintptr_t)p % _Alignof({T}) == 0; second_{n}(p); return ok; }}",
        )
        l += [
            f"var v{i} = a{i}",
            f'say("{n}: as a var, going", swap_{n}(var v{i}) == 1)',
            f'say("{n}: as a var, coming", v{i} == b{i})',
        ]
        both(
            f"list_{n}",
            f"s: var Array[{n}], n: i32",
            "i32",
            f"int32_t list_{n}({T} *p, int32_t n) {{ {T} s, t; first_{n}(&s); second_{n}(&t); int ok = n == 3 && !memcmp(p, &s, sizeof s) && !memcmp(p + 1, &t, sizeof s) && !memcmp(p + 2, &s, sizeof s); p[1] = s; p[2] = t; return ok; }}",
        )
        l += [
            f"var l{i} = [a{i}, b{i}, a{i}]",
            f'say("{n}: a list, going", list_{n}(var l{i}, 3) == 1)',
            f'say("{n}: a list, coming", l{i} == [a{i}, a{i}, b{i}])',
        ]
        if whole_ok(s):
            h = mix(hashed(s, v, mix(START, "i32", 77)), "f64", 2.5)
            both(
                f"whole_{n}",
                f"k: i32, s: {n}, x: Real",
                "u64",
                f"uint64_t whole_{n}(int32_t k, {T} s, double x) {{ uint64_t h = {START}ULL; h = MIX(h, of_i32(k)); {c_mix(s, 's')} return MIX(h, of_f64(x)); }}",
            )
            both(
                f"back_{n}",
                f"s: {n}, k: i32",
                n,
                f"{T} back_{n}({T} s, int32_t k) {{ {T} t; if (k) second_{n}(&t); else t = s; return t; }}",
            )
            l += [
                f'say("{n}: as a whole", whole_{n}(77, a{i}, 2.5) == {h})',
                f'say("{n}: given back", back_{n}(a{i}, 0) == a{i} and back_{n}(a{i}, 1) == b{i})',
            ]
    l.append(OWN_LILY)
    return "\n".join(c) + "\n", "\n".join(l) + "\n"


DIRECT_MAIN = """#include "lily.h"
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    static char text[1 << 20]; FILE *f = fopen("bed.lil", "rb"); text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f);
    Lily *l = lily_open(text, "bed.lil"); int bad = lily_error(l) || lily_run(l); if (bad) printf("%s\\n", lily_error(l)); lily_close(l); return bad;
}
"""
BRIDGE_MAIN = '#include "bed.h"\n#include <stdio.h>\nint main(void) { int bad = bed_run(); if (bad) printf("%s\\n", bed_error()); bed_close(); return bad; }\n'
M7 = ["-Os", "-mcpu=cortex-m7", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv5-d16", "--specs=rdimon.specs", "-DLILY_BARE"]


def cross(name, chip, emulator=None):
    return (name, f"{chip}-gcc", [], [emulator, "-L", f"/usr/{chip}"] if emulator else [], ".so")


# name, compiler, flags, how to run, what a library is called (empty: nothing can be loaded there)
BEDS = [
    ("Intel/AMD, Linux", "gcc", [], [], ".so"),
    (
        "Intel/AMD, Linux, with every check",
        "gcc",
        ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"],
        [],
        ".so",
    ),
    ("Intel/AMD, Windows", "x86_64-w64-mingw32-gcc", ["-D__USE_MINGW_ANSI_STDIO=1"], ["wine"], ".dll"),
    cross("ARM 64, Linux", "aarch64-linux-gnu", "qemu-aarch64"),
    cross("RISC-V 64, Linux", "riscv64-linux-gnu", "qemu-riscv64"),
]
SMALL_BEDS = [
    ("32-bit Intel, Linux", "i686-linux-gnu-gcc", ["-static"], ["qemu-i386"]),
    ("32-bit Intel, Windows", "i686-w64-mingw32-gcc", ["-D__USE_MINGW_ANSI_STDIO=1", "-static"], ["wine"]),
    ("32-bit ARM, Linux", "arm-linux-gnueabihf-gcc", ["-static"], ["qemu-arm"]),
    ("32-bit ARM chip, no operating system", "arm-none-eabi-gcc", M7, ["qemu-arm", "-cpu", "cortex-m7"]),
    ("64-bit PowerPC", "powerpc64le-linux-gnu-gcc", ["-static"], ["qemu-ppc64le"]),
    ("32-bit PowerPC, high byte first", "powerpc-linux-gnu-gcc", ["-static"], ["qemu-ppc"]),
    ("32-bit MIPS, high byte first", "mips-linux-gnu-gcc", ["-static"], ["qemu-mips"]),
    ("IBM Z, high byte first", "s390x-linux-gnu-gcc", ["-static"], ["qemu-s390x"]),
]


def sources():
    return [
        os.path.join(HERE, p, f)
        for p in ("core", "modules/interpreter")
        for f in sorted(os.listdir(f"{HERE}/{p}"))
        if f.endswith(".c")
    ]


def build_lily(cc, flags, d):
    """Lily for that chip, once. The object files are then used for both ways"""
    os.makedirs(d, exist_ok=True)
    return sh(cc, "-std=gnu11", "-O1", "-w", *flags, f"-I{HERE}/build", "-c", *sources(), cwd=d)


def try_bed(check, skip, lily, seed, count):
    with tempfile.TemporaryDirectory() as d:
        c, l = bed(seed, count)
        I = [f"-I{HERE}/modules/interpreter", "-I."]
        write(f"{d}/lib.c", c)
        write(f"{d}/direct.c", DIRECT_MAIN)
        write(f"{d}/bridge.c", BRIDGE_MAIN)
        wanted = l.count("\nsay(") - 1  # the first is what say means
        write(f"{d}/bed.lil", l.replace("LIB", "./libbed.so, bed.dll"))
        r = sh(lily, "export", "bed.lil", cwd=d)
        if r.returncode:
            check("bed: lily export", False, r.stdout + r.stderr)
            return
        good = lambda r: r.returncode == 0 and "WRONG" not in r.stdout and r.stdout.count("ok ") == wanted
        for name, cc, flags, run, *kind in BEDS + SMALL_BEDS:
            gone = missing(cc, *run[:1])
            if gone:
                skip(f"bed: {name}", gone)
                continue
            o = f"{d}/{cc}{len(flags)}"
            r = build_lily(
                cc, flags + (["-fPIC"] if kind == [".so"] else []) + ([] if kind else ["-DLILY_BRIDGES_ONLY"]), o
            )
            objects = [f"{o}/{f}" for f in sorted(os.listdir(o))]
            dl = ["-ldl"] if kind == [".so"] else []
            note = lambda r: f"(seed {seed}) " + "\n".join(
                [x for x in r.stdout.split("\n") if not x.startswith("ok ")][:6] + [r.stderr[-900:]]
            )
            if not r.returncode:
                r = sh(
                    cc,
                    "-std=gnu11",
                    "-w",
                    "-O2",
                    *flags,
                    *I,
                    "bridge.c",
                    "bed.c",
                    "lib.c",
                    *objects,
                    "-o",
                    "b.exe",
                    "-lm",
                    *dl,
                    cwd=d,
                )
            if not r.returncode:
                r = sh(*run, "b.exe" if run == ["wine"] else "./b.exe", cwd=d)
            check(f"bed: {name}, with bridges", good(r), note(r), f"{wanted} checks")
            if kind:
                for old in ("libbed.so", "bed.dll"):
                    if os.path.exists(f"{d}/{old}"):
                        os.remove(f"{d}/{old}")
                r = sh(
                    cc,
                    "-shared",
                    "-fPIC",
                    "-w",
                    "-O2",
                    *flags,
                    "lib.c",
                    "-o",
                    {".so": "libbed.so", ".dll": "bed.dll"}[kind[0]],
                    cwd=d,
                )
                if not r.returncode:
                    r = sh(cc, "-std=gnu11", "-w", *flags, *I, "direct.c", *objects, "-o", "d.exe", "-lm", *dl, cwd=d)
                if not r.returncode:
                    r = sh(*run, "d.exe" if run == ["wine"] else "./d.exe", cwd=d)
                check(f"bed: {name}, direct", good(r), note(r), f"{wanted} checks")


# ======== 3. refused
REFUSED = [
    ("type H where packed:\n    a: Text\nprint(sizeof(H))", "is Text, which has no fixed size"),
    ("type H:\n    a: u8\n    b: u32 where at(0)", "cannot be at 0, because what is before it ends at 1"),
    (
        "type H where bytes(4):\n    a: u8\n    b: u32",
        "takes 8 bytes, so it does not fit into 4; packed would leave out the gaps",
    ),
    ("type H where bytes(6):\n    a: u32", "its size has to be one too"),
    ("type H where packed(3):\n    a: u32", "power of two"),
    ('type H:\n    a: Array[u8]\nf(h: H, n: i32) -> nothing = foreign("c")\nf(H([1]), 1)', None),
    (
        'type H:\n    a: Array[u8]\n    b: i32\nf(h: H) -> nothing = foreign("c")\nf(H([1], 2))',
        "NTuple[",
    ),
    ("type H:\n    a: NTuple[u8, 4]\nprint(bytes(H((1, 2))))", "NTuple[u8, 4]"),
    ("type H:\n    a: i32\nh = try read(H, [u8(1), u8(2)])\nprint(h)", "takes 4 bytes, and these are more or fewer"),
    ("type H where a > 1:\n    a: i32", "put it on a field"),
    ("print(offsetof(3))", "offsetof(Header.length)"),
    ('f(x: Bool) -> Int = foreign("c")\nf(true)', "use i32"),
    ('f() -> Array[u8] = foreign("c")\nprint(f())', "read(Array[u8], address, n)"),
    (
        "f("
        + ", ".join(f"a{i}: i32" for i in range(33))
        + ') -> Int = foreign("c", "abs")\nprint(f('
        + ", ".join("1" * 33)
        + "))",
        "at most 32 values",
    ),
]


def try_refused(check, lily):
    with tempfile.TemporaryDirectory() as d:
        for source, want in REFUSED:
            write(f"{d}/t.lil", source + "\n")
            r = sh(lily, "run", "t.lil", cwd=d)
            if want:
                check(
                    f"refused: {want}",
                    r.returncode == 1
                    and want in r.stderr
                    and "anitizer" not in r.stderr
                    and "my mistake" not in r.stderr,
                    source + "\n" + r.stdout + r.stderr[:500],
                )


def tests(check, seed=1, quick=False, skip=None):
    skip = skip or (lambda what, gone: print("skip", what, "because there is no", " and no ".join(gone), "here"))
    lily = f"{HERE}/lily-checked"
    try_refused(check, lily)
    try_bed(check, skip, lily, seed, 12 if quick else 40)
    try_places(check, skip, seed, 150 if quick else 1500)


if __name__ == "__main__":
    bad = []

    def check(name, ok, note="", said=""):
        print("pass" if ok else "FAIL", name, said if ok else note, flush=True)
        bad.extend([] if ok else [name])

    tests(check, next((int(a) for a in sys.argv[1:] if a.isdigit()), 1), "--quick" in sys.argv)
    print(f"{len(bad)} failed: {', '.join(bad)}" if bad else "All of it works.")
    sys.exit(bool(bad))
