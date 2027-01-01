"""A mistake is explained, on the right line, in words that help."""

from common import CHECKED, check, finish, sh, write

bad = [
    ("x = 1\nx = 2", 2, "not marked var"),
    ("f(a: f32) = a\nf(1.5) |> print\nf(1 == 2) |> print", 3, "I know 'f', but not for (Bool)"),
    ("a: i32 = 5\nb: i64 = 6\nprint(a + b)", 3, "convert one of them"),
    ("print(y)", 1, "I don't know 'y'"),
    ("x: u8 = 300", 1, "does not fit in u8"),
    ("type P:\n    a: Real\np = P(1)\nprint(p.b)", 4, "no field named 'b'"),
    (
        "type P:\n    a: Real\nlength(p: P) = p.a\np = P(1)\nprint(p.length())",
        5,
        "nothing is called through a dot, because types hold only data; write length(p)",
    ),
    ("type P:\n    a: Real\nlength(p: P) = p.a\nprint(P(1).length)", 4, "write length(P(1))"),
    ("var xs = [1, 2]\nys = xs", 2, "one owner"),
    ("xs = [1, 2]\nxs[0] = 3", 2, "not marked var"),
    ("f(xs: var Array[Int]): xs[0] = 1\nys = [1]\nf(var ys)", 3, "not marked var"),
    ("f(a: var Array[Int], b: Array[Int]): a[0] = b[0]\nvar x = [1]\nf(var x, x)", 3, "twice"),
    ("f(x: Int) -> Int:\n    if x > 0: return 1", 2, "needs an 'else'"),
    ("f(x: Int) -> Int:\n    return 1\n    print(x)", 3, "nothing gets this far"),
    ("f(a: Int, b) = 1\nf(a, b: Int) = 2\nprint(f(1, 2))", 3, "they fit equally well"),
    (
        "fact(n) = if n < 2: 1 else: n * fact(n - 1)\nprint(fact(5))",
        1,
        "'fact' calls itself, so I can't work out what it gives back",
    ),
    ("proven f(x: i32) -> (y: i32): g(x)\ng(x: i32) = x", 1, "proven"),
    ("proven f(x: i32) -> (y: i32):\n    a = 1\n    a", 2, "leaves nothing out"),
    ("break", 1, "only inside a loop"),
    ("1 + 2", 1, "never used"),
    ("print(3 [m])", 1, "can't work with units yet"),
    ("use http", 1, "can't find 'http'"),
    ("f(x) where Ring[x] = x\nprint(f(1))", 1, "can't check this kind of condition yet"),
    ('print("{1 +}")', 1, "a value goes here"),
    ("print(1 < true)", 1, "this place needs Bool"),
    ("type A:\n    a: A", 2, "contain itself"),
    ('print("a\u202eb")', 1, "hidden character here, U+202E"),
    ("x = 5\nf() = x + 1\nvar y = x\ng() = y\nprint(f(), g())", 4, "belongs to the script"),
    ("var x = 1.5\nx += true", 2, "mixes"),
    ("print(1.5 % 2)", 1, "whole numbers"),
    ("match 3:\n    k: print(k)\n    4: print(4)", 3, "nothing gets this far"),
    ("print(99999999999999999999)", 1, "larger than any whole number"),
    ("a: Array[f64, 3] = [1, 2]", 1, "must have 3 values"),
    # if try, and calls without parentheses
    ('n = 4\nif try read(Int, "3", var n): print(n)', 2, "'n' already has a value"),
    ('if not try read(Int, "3", var n): print(1)', 1, "works right after if or while"),
    ('if try read(Int, "3", var n) or true: print(1)', 1, "works right after if or while"),
    ("f(x) = x\nif try f(3, var n): print(n)", 2, "always works, so there is nothing to ask"),
    ('if try read(Int, "3", var n): print(n)\nprint(n)', 2, "I don't know 'n'"),
    ('x = if try read(Int, "3", var n): n', 1, "needs an 'else'"),
    ("f(x) = x\nprint(f 3)", 2, "a function takes its values in parentheses, as in f(3)"),
    ("var xs = [1]\nys = copy xs", 2, "as in copy(xs)"),
    ('print("\\q")', 1, "I don't know '\\q' in text"),
    # failures
    ("type E\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\nf(1)", 5, "can fail with E; write 'try'"),
    ("type E\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\nprint(f(1) + 1)", 5, "'f(1)' can fail"),
    ("f(x: Int) = x\nprint(try f(1))", 2, "you can drop the 'try'"),
    ("f(x: Int) = x\nprint(f(1) catch 0)", 2, "nothing in this 'try' can fail"),
    (
        "type E\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\ng(x: Int) -> Int = try f(x)",
        5,
        "does not say so; write -> Int or E",
    ),
    (
        "type E\ntype F\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\ntry: print(f(1))\ncatch E: print(1)\ncatch F: print(2)",
        8,
        "nothing gets this far",
    ),
    (
        "type E\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\ntry: print(f(1))\nfinally: print(try f(2))",
        6,
        "'finally' must not fail",
    ),
    ("g() -> Int:\n    try: return 1\n    finally: return 2", 3, "nothing in it can leave early"),
    ("type S = A or B or D\nf(s: S) = match s:\n    A: 1\n    B: 2\nprint(f(A))", 2, "what to do with D"),
    (
        "type E\nf(x: Int) -> Int or E:\n    if x > 3: return E\n    x\ntry: print(f(1))\ncatch Eror: print(1)",
        6,
        "don't know a type named 'Eror'",
    ),
    ("proven f(x: i32) -> (y: i32 or none): x", 1, "proven code can't hold"),
    # habits from other languages, and near misses
    ("x = 3\nif x = 3: print(x)", 2, "to compare, write '=='"),
    (
        "type O = New or Shipped or Gone\nf(o: O) = match o:\n    New: 1\n    shipped: 2\nprint(f(New))",
        4,
        "perhaps 'Shipped'",
    ),
    ("var c = 0\nt():\n    c = 1\n    c\nprint(t())", 3, "belongs to the script"),
    ("x = if true: 1 else 2", 1, "'else' needs a ':' after it"),
    ("def f(x): x", 1, "a function is just its name"),
    ("if true: print(1)\nelif false: print(2)", 2, "try 'else if'"),
    ("bump(var n: Int):\n    n = n + 1", 1, "'var' goes with the type, as in n: var Int"),
    ("xs = [1]\nprint(siz(xs))", 2, "Did you mean 'size'?"),
    ("var i = 0\ni++", 2, "write += 1"),
    ("if true && false: print(1)", 1, "written 'and', not '&&'"),
    ("if !true: print(1)", 1, "written 'not', not '!'"),
    ("throw 5", 1, "a failure is simply given back"),
    ("count = 3\nprint(cuont)", 2, "Did you mean 'count'?"),
    ("type P:\n    width: Real\nprint(P(2).widht)", 3, "Did you mean 'width'?"),
    ("print(len([1, 2]))", 1, "Did you mean 'size'?"),
    ("x: string = 1", 1, "Did you mean 'Text'?"),
    ("if true or false and true: print(1)", 1, "parentheses will show which you mean"),
    ('twice(x: Int) = x * 2\nprint(twice("a"))', 2, "line 1 defines twice(x: Int)"),
]
for src, line, want in bad:
    r = sh(CHECKED, "check", write(src))
    check(
        f"explains {src.splitlines()[-1][:44]!r}",
        r.returncode == 1 and f":{line}:" in r.stderr and want in r.stderr,
        "-> " + r.stderr.split("\n")[0].split("/")[-1],
    )

if __name__ == "__main__":
    finish()
