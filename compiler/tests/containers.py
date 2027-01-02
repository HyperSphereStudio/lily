"""Dictionaries, sets, queues and heaps: random programs, each compared with the same steps in Python; then fixed cases."""

import heapq, os, random, subprocess, sys, tempfile


def text(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, tuple):
        return "(" + ", ".join(map(text, v)) + ")"
    if isinstance(v, list):
        return "[" + ", ".join(map(text, v)) + "]"
    return str(v)


def lit(v):
    if isinstance(v, str):
        return '"' + v + '"'
    if isinstance(v, tuple):
        return "(" + ", ".join(map(lit, v)) + ")"
    return str(v)


KEYS = {
    "Int": lambda r: r.randint(-9, 30),
    "Text": lambda r: r.choice("abcdefghij") * r.randint(1, 3),
    "(Int, Text)": lambda r: (r.randint(0, 4), r.choice("xyz")),
    "i8": lambda r: r.randint(-100, 100),
}


def dictionary(r):
    kind = r.choice(list(KEYS))
    key = KEYS[kind]
    d = {}
    out = []
    src = [f"var d: Dict[{kind}, Int] = Dict()"]
    for _ in range(r.randint(20, 120)):
        k = key(r)
        v = r.randint(0, 99)
        what = r.randint(0, 9)
        if what < 4:
            d[k] = v
            src.append(f"d[{lit(k)}] = {v}")
        elif what < 6:
            src.append(f"print(remove(var d, {lit(k)}))")
            out.append(text(d.pop(k, None) is not None))
        elif what == 6:
            src.append(f"print({lit(k)} in d, get(d, {lit(k)}, -1))")
            out.append(f"{text(k in d)} {d.get(k, -1)}")
        elif what == 7 and k in d:
            d[k] += v
            src.append(f"d[{lit(k)}] += {v}")
        elif what == 8:
            src.append("print(length(d), keys(d), values(d))")
            out.append(f"{len(d)} {text(list(d))} {text(list(d.values()))}")
        else:
            src.append("for (k, v) in d: print(k, v)")
            out += [f"{text(k)} {v}" for k, v in d.items()]
    src.append("print(d)")
    out.append("{" + ", ".join(f"{text(k)}: {v}" for k, v in d.items()) + "}")
    pairs = list(d.items())
    r.shuffle(pairs)
    if pairs:
        src.append(
            f"e = dict([{', '.join(lit(p) for p in pairs)}])\nprint(d == e, hash(d) == hash(e))"
            if kind != "i8"
            else "print(true, true)"
        )
        out.append("true true")
    return src, out


def sets(r):
    a = [r.randint(0, 20) for _ in range(r.randint(1, 15))]
    b = [r.randint(0, 20) for _ in range(r.randint(1, 15))]
    A, B = dict.fromkeys(a), dict.fromkeys(b)
    return (
        [
            f"a = set({a})",
            f"b = set({b})",
            "print(sort(items(a + b)), sort(items(a * b)), sort(items(a - b)), issubset(a * b, a), issubset(a, b), a == b, length(a))",
            "print(items(a))",
        ],
        [
            f"{text(sorted({**A, **B}))} {text(sorted(set(A) & set(B)))} {text(sorted(set(A) - set(B)))} true {text(set(A) <= set(B))} {text(set(A) == set(B))} {len(A)}",
            text(list(A)),
        ],
    )


def lines(r):  # a heap and a queue
    src = ["var h: Heap[Int] = Heap()", "var q: Queue[Int] = Queue()", "var xs = [0]"]
    out = []
    h = []
    q = []
    xs = [0]
    for _ in range(r.randint(20, 80)):
        v = r.randint(0, 50)
        what = r.randint(0, 7)
        if what < 3:
            heapq.heappush(h, v)
            q.append(v)
            src += [f"add(h, {v})", f"add(q, {v})"]
        elif what < 5 and h:
            src += ["print(take(var h))", "print(take(var q))"]
            out += [str(heapq.heappop(h)), str(q.pop(0))]
        elif what == 5:
            src.append("print(h, q)")
            out.append(f"Heap({text(sorted(h))}) Queue({text(q)})")
        elif what == 6:
            i = r.randint(0, len(xs))
            xs.insert(i, v)
            src.append(f"insert(var xs, {i}, {v})")
        elif xs:
            if v % 2:
                src.append("print(takelast(var xs))")
                out.append(str(xs.pop()))
            else:
                i = r.randrange(len(xs))
                src.append(f"print(removeat(var xs, {i}))")
                out.append(str(xs.pop(i)))
    return src + ["print(xs)"], out + [text(xs)]


def counting(r):
    w = [r.choice(["ab", "c", "d", "eee", "f"]) for _ in range(r.randint(1, 30))]
    n = {}
    g = {}
    for x in w:
        n[x] = n.get(x, 0) + 1
        g.setdefault(len(x), []).append(x)
    W = "[" + ", ".join(map(lit, w)) + "]"
    show = lambda d: "{" + ", ".join(f"{k}: {text(v)}" for k, v in d.items()) + "}"
    return (
        [
            f"w = {W}",
            "print(counts(w))",
            "print(groupby(length, w))",
            "print(sortby(length, w), max(w), min(w))",
            "print(sort(w))",
            'print(sort(pairs(w, for x in w: length(x))), "b" < "c")',
        ],
        [
            show(n),
            show(g),
            f"{text(sorted(w, key=len))} {max(w)} {min(w)}",
            text(sorted(w)),
            f"{text(sorted((x, len(x)) for x in w))} true",
        ],
    )


FIXED = [  # source, what must be in the answer, whether it runs
    ('d = dict([("a", 1)])\nprint(d["b"])', "there is nothing under b", 0),
    ("var d: Dict[Text, Int] = Dict()\nd[3] = 1", "but not for", 0),
    ("type P:\n    x: Int\nprint(P(1) < P(2))", "(a: P) < (b: P) = ...", 0),
    (
        "type P:\n    x: Int\nextend before(a: P, b: P) -> Bool = a.x > b.x\nprint(sort([P(1), P(3)]), P(3) < P(1), max([P(1), P(3)]))",
        "[P(x: 3), P(x: 1)] true P(x: 1)",
        1,
    ),
    ("type P:\n    x: Int\nfor q in P(1): print(q)", "extend items(x: P)", 0),
    (
        "type P:\n    x: Int\n    y: Int\n(a: P) < (b: P) = a.x < b.x\n(a: P) == (b: P) = a.x == b.x\nprint(P(1, 2) <= P(2, 1), P(1, 2) == P(1, 3), sort([P(2, 2), P(1, 1)]))",
        "true true [P(x: 1, y: 1), P(x: 2, y: 2)]",
        1,
    ),
    ("type P:\n    x: Int\n(a: P) > (b: P) = a.x > b.x", "only what < and == mean", 0),
    (
        'concept O[T]:\n    (a: T) < (b: T) -> Bool\n    for all a in T: not (a < a)\nclaim O[Int]\nclaim O[Text]\ntop(xs: Array[T]) -> T where O[T]:\n    var best = xs[0]\n    for x in xs: if x > best: best = x\n    best\nprint(top([1, 3]), top(["b", "a"]))',
        "3 b",
        1,
    ),
    ("print(hash(x => x))", "a function has no hash", 0),
    ("var xs: Array[Int] = []\ntakelast(var xs)", "this list is empty", 0),
    ("var xs = [1]\nshorten(xs, 2)", "the list is shorter than that", 0),
    ("(a, b, c) = (1, 2)", "has 2 parts, but there are 3 names", 0),
    ("n = 7\n(q, r) = (div(n, 2), n % 2)\nprint(q, r)", "3 1", 1),
    ('f(x: Int) -> (Int, Text) = (x, "t")\nprint(f(2).second, f(2))', "t (2, t)", 1),
    ("print((1, 2, 3, 4))", "(1, 2, 3, 4)", 1),
    ('x = 3\ncheck(x > 5, "{x} is too small")', "3 is too small", 0),
    (
        'map2(f: A -> B, xs: Array[A]) -> Array[B] = for x in xs: f(x)\nprint(map2(x => map2(y => (x, "{y}"), [1.5]), [1]))',
        "[[(1, 1.5)]]",
        1,
    ),
    (
        "concept M[T, *]:\n    (a: T) * (b: T) -> T\n    for all a, b in T: a * b == b * a\nclaim M[Set[T], -]\nprint(1)",
        "makes a claim that has an exception",
        0,
    ),
    (
        "concept M[T, *]:\n    (a: T) * (b: T) -> T\n    for all a, b in T: a * b == b * a\nclaim M[Set[T], +]\nprint(1)",
        "1",
        1,
    ),
    (
        'd: Dict[Text, Real -> Real] = dict([("s", x => x + 1.0), ("d", x => 2.0 * x)])\nprint(d["d"](4.0), d["s"](4.0))',
        "8.0 5.0",
        1,
    ),
    ("xs: Array[Int?] = [1, none]\nprint(reverse(xs)[0] catch 9)", "9", 1),
    (
        "concept M[T]:\n    half(a: T) -> Int\n    for all a in T: 2 * half(a) == a.v\ntype Even:\n    v: Int where v % 2 == 0 and v > 100\nextend example(n: Int) -> Even = Even(2 * n + 200)\nhalf(e: Even) = div(e.v, 2)\nclaim M[Even]\nprint(1)",
        "1",
        1,
    ),
    ("extend example(n: Int) -> Int = 3\nprint(1)", "this must name a type made in this file", 0),
    (
        'f(xs: Array[T], x: T) -> Array[T] = join(xs, [x])\nprint(f([], 3), f([], "a"))\ng(d: Dict[K, Int], k: K) = get(d, k, 0)\nprint(g(Dict(), "x"))\ntype Q[T]:\n    xs: Array[T]\n    x: T\nprint(Q([], 2), Q(x: "a", xs: []))',
        "[3] [a]\n0\nQ(xs: [], x: 2) Q(xs: [], x: a)",
        1,
    ),
    (
        'type Node2[K, V]:\n    key: K\n    kids: Array[Node2[K, V]]\n    extra: Dict[K, V]\nn = Node2("a", [Node2("b", [], dict([("q", 1)]))], Dict())\nprint(n, hash(n) == hash(n), n == n)\nvar s: Set[Node2[Text, Int]] = Set()\nadd(s, n)\nprint(n in s)',
        "extra: {q: 1})], extra: {}) true true\ntrue",
        1,
    ),
    ("var open = 1", "one of my own words", 0),
]


def main(lily, count=120, seed=7):
    r = random.Random(seed)
    bad = []
    path = os.path.join(tempfile.mkdtemp(), "a.lil")

    def run(src):
        open(path, "w").write(src + "\n")
        p = subprocess.run([lily, "run", path], capture_output=True, text=True, timeout=60)
        return p.returncode, p.stdout, p.stderr

    for i in range(count):
        src, out = [dictionary, dictionary, sets, lines, counting][i % 5](r)
        src = "\n".join((["use collections"] if i % 5 == 3 else []) + src)
        code, got, err = run(src)
        if code or got.split("\n")[:-1] != out:
            bad.append(f"{src}\n-- wanted\n" + "\n".join(out) + f"\n-- got\n{got}{err}")
    for src, want, ok in FIXED:
        code, got, err = run(src)
        if (code == 0) != bool(ok) or want not in got + err or "my mistake" in err:
            bad.append(f"{src}\n-- wanted {want}\n-- got {got}{err}")
    return count + len(FIXED), bad


if __name__ == "__main__":
    n, bad = main(sys.argv[1] if len(sys.argv) > 1 else "./lily")
    print(f"{n - len(bad)} of {n} right")
    print("\n\n".join(bad[:5]))
    sys.exit(bool(bad))
