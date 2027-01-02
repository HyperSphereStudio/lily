"""Contexts: a part of a program can run in another one, a program can open as many as it likes, and none of them gets in the way of
another."""

import os
import random
import shutil
import sys

from common import CHECKED, LILY, check, finish, sh, tmp, write

NAMES = ["here", "gpu", "msp430", "avr", "linux-x86", "linux-s390x", "windows"]
code = lambda name: name.replace("-", "_")  # in a program a - would mean minus


def runs(name, program, want, *more):
    r = sh(CHECKED, "run", write(program), *more)
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def stops(name, program, *said):
    r = sh(CHECKED, "run", write(program))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout + r.stderr)


# ---- going there
runs(
    "a part of a program runs in another context",
    """twice(x: Int) = 2 * x
about() = "{context.name} {sizeof(Int)} {sizeof(context.Pointer)}"
n = 21
print(in context gpu: twice(n), about(), in context gpu: about(), in context msp430: about())
in context gpu:
    there = about()
    print(there, in context here: about())
""",
    "42 here 8 8 gpu 4 8 msp430 4 2\ngpu 4 8 here 8 8\n",
)
runs(
    "values of every kind can go there and back",
    """type Spot:
    x: Int
    y: Real
type Found = Near or Far(by: Int)
f(k: Int) -> Found = if k > 2: Far(k) else: Near
each(x: T) = in context gpu: x
var spots = [Spot(1, 0.5)]
add(spots, in context gpu: Spot(spots[0].x + 1, 0.25))
print(spots, each("héllo"), each([1, 4]), each((1, true)), each(f(3)), each(f(1)), each(dict(["a"], [7])))
print(for i in 1..3: in context msp430: i * i)
depth(n: Int) -> Int = if n < 1: sizeof(context.Pointer) else: in context gpu: depth(n - 1)
print(depth(40))
""",
    "[Spot(x: 1, y: 0.5), Spot(x: 2, y: 0.25)] héllo [1, 4] (1, true) Far(by: 3) Near {a: 7}\n[1, 4, 9]\n8\n",
)
stops(
    "a number that is too long for the other context stops the program where it crosses",
    "var n = 3000000000\nprint(n)\nin context gpu: print(n)\n",
    ":3:",
    "3000000000 does not fit in i32 in that context",
)
stops("so does one written out", "in context gpu: print(3000000000)\n", "does not fit")
stops("what is changed there is a copy, and Lily says so", "var n = 1\nin context gpu: n += 1\n", "'n' is a copy in this context")
stops("a mistake there is shown at its line", "x = 1\nprint(in context gpu: nosuch(x))\n", ":2:", "'nosuch'", "in context gpu: nosuch(x)")
stops("an unknown context is named", "in context nowhere7: 1\n", "don't know a context named 'nowhere7'")

# what runs in a context must be what runs when the whole program is there
R = random.Random(11)
parts = ["context.name", "sizeof(context.Pointer)", "sizeof(context.Clong)", "sizeof(Spot)", "0.1 + 0.2", "sin({r})", "exp({r})", "bytes(i32({n}))"]
parts += ["sum([{r}, {r}, 0.1])", "hypot({r}, {r})", '"{{{r}}}"', "{n} * 3 / 7", "Spot({n}, {r})", "sort([{n}, {n}, 3])"]
pick = [p.replace("{n}", str(R.randint(-999, 999))).replace("{r}", str(round(R.uniform(-3, 3), 3))) for p in parts * 3]
pick = [p.replace("{{", "{").replace("}}", "}") for p in pick]
head = "type Spot:\n    x: Int\n    y: Real\n" + "".join(f"f{i}() = {p}\n" for i, p in enumerate(pick))
for name in NAMES:
    inside = sh(CHECKED, "run", write(head + "".join(f"in context {code(name)}: print(f{i}())\n" for i in range(len(pick)))))
    whole = sh(CHECKED, "run", write(head + "".join(f"print(f{i}())\n" for i in range(len(pick)))), f"--for={name}")
    same = inside.stdout == whole.stdout and len(whole.stdout.splitlines()) == len(pick)
    check(f"in context {name} gives what the whole program gives there", same, (inside.stdout + inside.stderr + whole.stderr)[:600])

# ---- which definition exists where
WHERE = """speed(x: Int) where context.name == "gpu" = "fast {x}"
speed(x: Int) where sizeof(context.Pointer) == 2, x > 0 = "tiny {x}"
speed(x: Int) where x > 0 = "plain {x}"
half(x: T) where context.system == "bare" = "bare"
half(x: T) = "computer"
print(speed(1), in context gpu: speed(1), in context msp430: speed(1))
print(half(1), in context gpu: half(1))
"""
runs("where can ask the context, and each context has its own choice", WHERE, "plain 1 fast 1 tiny 1\ncomputer bare\n")
runs("also if the whole program is there", WHERE.replace("in context gpu: ", ""), "fast 1 fast 1 tiny 1\nbare bare\n", "--for=gpu")
stops("other conditions beside it still count", WHERE + "in context msp430: print(speed(-1))\n", "x > 0")
stops("what only another context has is not here", 'g(x: Int) where context.name == "gpu" = 1\nprint(g(1))\n', "named 'g'")
runs("only the branch for this context has to fit it", """use os
f() -> Int = if context.system == "bare": 1 else: processors() * 0 + 2
print(f(), in context gpu: f())
""", "2 1\n")

# ---- words that belong to contexts, and nothing else
for what, program, said in [
    ("context alone", "print(context)\n", "ask it something"),
    ("context as a name", "context = 3\n", "ask it something"),
    ("context as a parameter", "f(context: Int) = 1\n", "ask it something"),
    ("no name", "in context: 1\n", "say which context"),
    ("a fact nobody knows", "print(context.nosuch)\n", "nothing public named 'nosuch'"),
]:
    stops(f"{what} gets an answer that helps", program, said)
runs("on and in keep their other meanings", "on = 4\nfor i in 1..1: print(on, i)\n", "4 1\n")

# ---- a context of one's own is a module
CHIP = """# a chip of mine
context mychip on chip:
    about = "a chip of mine"
    extend type Pointer = u32
    public lanes = 4 * 2
    open spare = 3
    secret = 7
    public type Lane:
        number: Int
    public type Row = Array[Real]
    extend tan(x: Real) -> Real = 42
    extend sqrt(x: Real) -> Real = sqrt(x) + 1000
    public wide(x: Int) -> Int = x * lanes
    public bytes2() -> Int = sizeof(Pointer)
"""
mine = write(CHIP, "mychip.lil")
slope = "slope(x: Real) = tan(x) + sqrt(4.0)\n"
runs(
    "what it replaces is replaced only there",
    slope + "print(slope(0.0), in context mychip: slope(0.0), in context gpu: slope(0.0), slope(0.0))\n",
    "2.0 1044.0 2.0 2.0\n",
)
HAS = "print(wide(3), lanes, Lane(1), bytes2(), context.lanes, context.wide(3), context.Lane(2), context.about)\n"
runs("a program for it says use, and has its names", "use mychip\n" + slope + "print(slope(0.0))\n" + HAS, "1044.0\n24 8 Lane(number: 1) 4 8 24 Lane(number: 2) a chip of mine\n", f"--for={mine}")
runs(
    "context. reaches what is public in it, without use",
    """f() -> Int where context.name == "mychip" = context.wide(2) + context.lanes + context.spare
f() -> Int = 0
g() -> Int = if context.name == "mychip": context.lanes else: 1
row(xs: context.Row) where context.name == "mychip" = length(xs)
print(in context mychip: f(), f(), in context mychip: g(), g(), in context mychip: row([1.0, 2.0]))
""",
    "27 0 8 1 2\n",
)
stops("what it keeps to itself stays there", "print(in context mychip: context.secret)\n", "nothing public named 'secret'")
stops("a type is no value", "print(context.Pointer)\n", "context.Pointer is a type", "sizeof(context.Pointer)")
runs("a module's own name comes first", "wide(x: Int) = 1\nprint(wide(3))\n", "1\n", f"--for={mine}")
r = sh(CHECKED, "run", write("print(wide(3))\n"), f"--for={mine}")
check("its names are there only for who says use, or context.", r.returncode == 1 and "'wide'" in r.stderr, r.stdout + r.stderr)
r = sh(CHECKED, "run", write("use files\nprint(1)\n"), "--for=gpu")
check("a module that needs a system says so where there is none", r.returncode == 1 and "the context 'gpu' does not load the library 'files'" in r.stderr and "linux, macos and windows load it" in r.stderr, r.stderr)
stops("and a module cannot be used where its context is not", "use gpu\n", "only for contexts that stand on gpu")
for name, lines, said in [
    ("closed", "context closed on chip:\n    extend reverse(xs: Array[T]) = xs\n", "reverse"),
    ("bare", "context bare:\n    type Int = i32\n", "no line says what Real is"),
    ("odd", "context odd on system:\n    extend type Pointer = u8\n", "Pointer can only be one of u16 u32 u64"),
    ("wordy", "context wordy on chip:\n    extend type Pointer = Text\n", "type Pointer = i32"),
    ("typed", "context typed on chip:\n    extend alignment = \"four\"\n", "a plain value: a Int"),
    ("busy", "context busy on chip:\n    print(1)\n", "only defines things"),
    ("loop1", "context loop1 on loop2\n", "in a circle"),
    ("fixed", "context fixed on chip:\n    extend type Int = i64\n", "chip says what Int is, and for good"),
    ("again", "context again on chip:\n    type Int = i64\n", "chip says already what Int is, and for good"),
    ("silent", "context silent on avr:\n    memory = 8192\n", "write: extend memory"),
    ("first", "context first on chip:\n    extend memory = 8192\n", "none says what memory is"),
    ("nothere", "context other on chip\n", "does not say what the context nothere is"),
    ("lost", "context lost on nochip\n", "no context named 'nochip'"),
    ("old", "context old:\n    use chip\n", "context old on chip"),
    ("user", "context user on mychip:\n    public lanes = 3\n", "mychip says already what lanes is"),
]:
    write("context loop2 on loop1\n", "loop2.lil")
    write(lines, name + ".lil")
    stops(f"a context with a mistake: {name}", f"print(in context {name}: length(reverse([1])))\n", said)
runs("typed values count too, and so does a whole context by itself", "print(in context whole: sizeof(Int), in context whole: context.about)\n" , "4 a context\n") if write(
    "context whole:\n    public use base\n    type Int = i32\n    type Real = f64\n    type Pointer = u32\n    type Clong = i32\n    system: Text = \"bare\"\n    alignment: Int = 4\n    highfirst = true\n", "whole.lil") else None

# ---- the context is the only one that knows which libraries there are
write("context empty:\n    type Int = i32\n    type Real = f32\n", "empty.lil")
runs("without any library, what is made of the language alone still runs", "f(n: Int) -> Int:\n    var k = 0\n    while k * k < n: k += 1\n    return k\nprint(in context empty: f(50))\n", "8\n")
for what, line in [("print", "print(1)"), ("length", "length([1])"), ("a range", "(1..3)[0]"), ("a function of base", "reverse([1])"), ("a question about a type", "sizeof(Int)")]:
    stops(f"and nothing is there by itself: {what}", f"in context empty:\n    {line}\n", ":2:", "context 'empty'", "public use base")
write("context lab on here:\n    public use statistics\n", "lab.lil")
runs("what a context gives to everyone needs no use", "print(in context lab: mean([1.0, 2.0]))\n", "1.5\n")
stops("and elsewhere it does", "print(in context lab: mean([1.0, 2.0]), mean([1.0]))\n", "'mean'")
write("context few on empty:\n    public use base\n    use fitting\n", "few.lil")
r = sh(CHECKED, "run", write("use linear\nprint(1)\n"), f"--for={tmp}/few.lil")
check("a library that no line loads is not there", r.returncode == 1 and "'few' does not load the library 'linear'" in r.stderr, r.stdout + r.stderr)
r = sh(CHECKED, "run", write("use fitting\nprint(1)\n"), f"--for={tmp}/few.lil")
check("nor does one come along unseen", r.returncode == 1 and "'fitting' is made with 'linear', and the context 'few' does not load that" in r.stderr, r.stdout + r.stderr)
stops("only a context gives one to everyone", "public use files\n", "only a context gives a library to everyone")
for name, line, said in [("nolib", "use nolibrary", "no library named 'nolibrary'"), ("shy", "use base", "public use base")]:
    write(f"context {name} on chip:\n    {line}\n", name + ".lil")
    stops(f"a context with a mistake: {name}", f"print(in context {name}: 1)\n", said)

# ---- settings reach all that is lowered for a block, and nothing that was lowered for another place
write("context strict on here:\n    extend promotion = false\n", "strict.lil")
runs("a setting holds in its block only", "mixed(n: Int, x: Real) = n * x\nprint(mixed(2, 0.5), in context strict: Real(3) * 1.5, mixed(3, 0.5))\n", "1.0 4.5 1.5\n")
stops("and in what the block calls", "mixed(n: Int, x: Real) = n * x\nprint(mixed(2, 0.5))\nprint(in context strict: mixed(2, 0.5))\n", ":1:", "mixes Int and Real")
stops("7 / 2 is refused there, and never something else", "print(in context strict: 7 / 2)\n", "div(7, 2)", "Real(7) / Real(2)")
runs("what is there by name stays", "print(in context strict: div(7, 2))\n", "3\n")

# ---- each fills in more of the one below, and nothing has to be complete before it is needed
write("context part:\n    public use base\n    type Int = i32\n    type Real = f32\n", "part.lil")
runs("a context that leaves things open can run what does not need them", "f(x: Int) = 2 * x\nprint(in context part: f(4), in context part: 0.5 + 1.0)\n", "8 1.5\n")
for what, line, said in [
    ("an address", "sizeof(context.Pointer)", "what Pointer is in the context 'part'"),
    ("the system", "context.system", "what system is"),
    ("the order of bytes", "bytes(i32(1))", "what highfirst is"),
    ("where fields lie", "sizeof(Spot)", "what alignment is"),
]:
    stops(f"and says what is missing where it is needed: {what}", f"type Spot:\n    x: i32\n    y: i16\nprint(in context part: {line})\n", said, "A line in it can")
write("context tiny on mychip:\n    about = \"smaller\"\n    extend spare = context.memory\n    extend type Pointer = u16\n    extend tan(x: Real) -> Real = 7\n".replace("context.memory", "9"), "tiny.lil")
runs(
    "a context can stand on one of yours",
    "print(in context tiny: context.spare, in context mychip: context.spare, in context tiny: sizeof(context.Pointer), in context tiny: tan(0.0), in context mychip: tan(0.0), in context tiny: context.lanes, in context tiny: context.about)\n",
    "9 3 2 7.0 42.0 8 smaller\n",
)
runs(
    "a context can be written in the program itself, as a type can",
    """context small on chip:
    open memory = 64
    public lanes = 2
    extend tan(x: Real) -> Real = 1.5
context smaller on small:
    extend memory = 32
print(in context small: tan(0.0) * Real(context.lanes), tan(0.0), in context smaller: context.memory, in context small: context.memory)
""",
    "3.0 0.0 32 64\n",
)
stops("a mistake in it is shown there", "x = 1\ncontext small on chip:\n    type Int = i64\nprint(in context small: x)\n", ":3:", "for good")

# ---- type Meters = Real, in every module
runs(
    "a type can have another name",
    """type Meters = Real
type Count = i32
type Row = Array[Meters]
type Spot:
    x: Meters
    n: Count
type Place = Spot
type Maybe = Place?
type Two[T] = (T, T)
far(p: Place) -> Meters = p.x + Meters(1)
twice(t: Two[Int]) = t.first + t.second
sum2(r: Row) = sum(r)
p = Place(2.5, 3)
m: Maybe = p
print(far(p), sum2([1.0, 2.0]), twice((3, 4)), sizeof(Count), Count(7), read(Meters, "1.5"), p, m)
had = match m:
    Spot(x, n): x
    none: 0.0
print(had)
""",
    "3.5 3.0 7 4 7 1.5 Spot(x: 2.5, n: 3) Spot(x: 2.5, n: 3)\n2.5\n",
)
stops("but not for itself", "type A = B\ntype B = A\nf(x: A) = 1\n", "only another name for itself")
stops("Int is for a context to say", "type Int = i32\n", "already a type named 'Int'")
stops("a type left open is written out", "type Two[T] = (T, T)\nf(x: Two[T]) = 1\nprint(f((1, 2)))\n", "write out")
stops("nor for a function yet", "type Test = Int -> Bool\nf(x: Test) = 1\n", "cannot have another name yet")
stops("a name for nothing", "type A = Nosuch\n", "'Nosuch'")

# ---- opened by a program
runs(
    "a program opens contexts, and each is a compiler of its own",
    r"""use contexts
code = try source("double(x: Int) -> Int = 2 * x\nprint(context.name, sizeof(Int))")
cpu = try newcontext(code)
gpu = try newcontext(code, "gpu")
chip = try newcontext(code, "msp430")
print(trim(try run(cpu)), trim(try run(gpu)), trim(try run(chip)), try ask(cpu, "double(21)"))
try add(gpu, "shade(x: Real) = 0.5 * x")
print(try ask(gpu, "shade(3)"))
told(x) = match x:
    Mistake(why): "mistake"
    Stopped(why): "stopped"
    else: "fine"
print(told(ask(cpu, "shade(3)")), told(ask(gpu, "double(2000000000)")), told(ask(cpu, "double(2000000000)")))
try add(cpu, "shade(x: Real) = 2.0 * x")
print(try ask(gpu, "shade(3)"), try ask(cpu, "shade(3)"))
print(told(add(gpu, "shade(x: Real) = 0.5 * y")))
print(try ask(gpu, "shade(5)"))
close(gpu)
print(told(ask(gpu, "1")), try ask(chip, "double(4)"))
""",
    "here 8 gpu 4 msp430 4 42\n1.5\nmistake stopped fine\n1.5 6.0\nmistake\n2.5\nmistake 8\n",
)
runs(
    "one that was opened can open more",
    r"""use contexts
inner = try source("use contexts\ns = try source(\"print(in context msp430: context.name)\")\nc = try newcontext(s, \"gpu\")\nprint(trim(try run(c)))")
print(trim(try run(try newcontext(inner))))
""",
    "msp430\n",
)

runs(
    "or contexts that it has made itself",
    r"""use contexts
code = try source("print(context.name, context.memory, sizeof(Int))")
for room in [64, 4096]:
    c = try newcontext(code, "context board{room} on chip:\n    open memory = {room}\n")
    print(trim(try run(c)))
if try newcontext(code, "context board on nowhere:\n    open memory = 1\n", var c): print("fine")
else: print("a mistake")
""",
    "board64 64 4\nboard4096 4096 4\na mistake\n",
)

# ---- memory
if os.name != "nt":
    ASK = "import resource, subprocess, sys; subprocess.run(sys.argv[1:], capture_output=True, check=True); print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)"

    def most(n):
        p = write(f'use contexts\ncode = try source("f(x: Int) = x + 1\\nprint(f(1))")\ncs = for i in 1..{n}: try newcontext(code, if i % 2 == 0: "gpu" else: "here")\nfor c in cs: print(try run(c))\n')
        r = sh(sys.executable, "-c", ASK, LILY, "run", p)
        return int(r.stdout or 0)

    one, forty = most(1), most(40)
    each = (forty - one) / 39 / 1024
    check("forty contexts that are open at once share what was read", one and each < 1, f"{one // 1024} MB for one, and {each:.2f} MB for each more")

# ---- from C
if os.path.exists("liblily.a") and shutil.which("gcc"):
    path = write(
        r"""#include "lily.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    const char *names[3] = {NULL, "gpu", "context made on msp430:\n    about = \"made by C\"\n"}, *text = "public room() -> Int = sizeof(Int)\npublic twice(x: Int) -> Int = 2 * x";
    Lily *l[3];
    for (int i = 0; i < 3; i++) l[i] = lily_open_in(names[i], text, "t.lil");
    LilyValue big = {.i = 2000000000}, r = {0};
    for (int i = 0; i < 3; i++) {
        int bad = lily_call(l[i], "room", NULL, 0, &r);
        printf("%d %d ", bad, (int)r.i);
        printf("%d, ", lily_call(l[i], "twice", &big, 1, &r));
    }
    Lily *none = lily_open_in("toaster", text, "t.lil");
    printf("%d %d\n", lily_usable(none), strstr(lily_error(none), "toaster") != NULL);
    for (int i = 0; i < 3; i++) lily_close(l[i]);
    lily_close(none);
    return 0;
}""",
        "contexts.c",
    )
    r = sh("gcc", "-Imodules/interpreter", path, "liblily.a", "-o", f"{tmp}/contexts", "-lm", "-ldl")
    r = r if r.returncode else sh(f"{tmp}/contexts")
    check("C can have several open at once", r.stdout == "0 8 0, 0 4 1, 0 4 1, 0 1\n", r.stdout + r.stderr[:300])
else:
    print("skip contexts from C, because there is no gcc or no liblily.a here")

# ---- how much room there is
room = lambda text: "in context avr:\n    " + text.replace("\n", "\n    ") + "\n"
stops("a list cannot grow where no memory is handed out", room("var xs = [1, 2]\nadd(xs, 3)\nprint(xs)"), ":3:", "cannot get longer in the context 'avr'", "growing = false")
stops("not in the library either", room("print(filter(n => n > 1, [1, 2, 3]))"), "cannot get longer in the context 'avr'", "filter")
stops("lists that are too long are refused before anything runs", 'print("before")\n' + room("xs = fill(1, 600)\nprint(length(xs))"), "take 2400 bytes", "has room for 2048")
stops("also if only all calls together are too much", "deep(n: Int) -> Int = sum(fill(n, 300))\nmid(n: Int) -> Int:\n    xs = fill(n, 300)\n    sum(xs) + deep(n)\n" + room("print(mid(1))"), "take 2400 bytes")
stops("what is only known later stops at its line", "n = 7 * length([1, 2, 3]) * 100\n" + room("print(1)\nxs = fill(1, n)\nprint(length(xs))"), ":4:", "no room left", "has 2048")
stops("texts that never change have a limit too", room('print("' + "x" * 33000 + '")'), "never change", "has room for 32768")
runs(
    "what fits is fine: both ways of an if, and every pass of a loop",
    "k = 3\n" + room("""var all = 0
for i in 0..<9:
    xs = fill(i8(i), 200)
    all += Int(xs[0]) + length(if k > i: fill(1, 300) else: fill(1, 301))
ys = for i in 0..<20: i * i
var zs = fill(0, 150)
zs[3] = ys[4]
print(all, sum(zs))"""),
    "2742 16\n",
)
write("context mega on avr:\n    extend memory = 8192\n    extend growing = true\n", "mega.lil")
runs("a chip of your own says what it has", "in context mega:\n    var xs = fill(1, 1000)\n    add(xs, context.memory)\n    print(length(xs), xs[last])\n", "1001 8192\n")
runs("and a computer says nothing", "print(context.memory, context.growing, in context gpu: context.growing)\n", "0 true false\n")

if __name__ == "__main__":
    finish()
