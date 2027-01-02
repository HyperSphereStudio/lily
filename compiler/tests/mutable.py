"""Who sees a change: lists and values of a `mutable type` are shared, everything else is a value of its own."""

from common import CHECKED, LILY, check, finish, sh, write

ACCOUNT = "mutable type Account:\n    owner: Text\n    balance: Int\n"
NODE = "mutable type Node:\n    name: Text\n    next: Array[Node]\n"


def runs(name, source, want):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout[:600] + r.stderr[:600])
    core = sh(CHECKED, "core", write(source)).stdout
    r = sh(CHECKED, "run", write(core, "core.lil"))
    check(f"{name}: and so does its Core", r.returncode == 0 and r.stdout == want, r.stdout[:600] + r.stderr[:600])


def stops(name, source, *said):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 1 and all(s in r.stderr for s in said), r.stdout[:600] + r.stderr[:600])


# ---- lists
runs("two names, one list", "xs = [1, 2]\nys = xs\nadd(ys, 3)\nys[0] = 9\nprint(xs, ys)\n", "[9, 2, 3] [9, 2, 3]\n")
runs("a copy is a list of its own, however deep", "xs = [[1], [2]]\nys = copy(xs)\nadd(ys[0], 5)\nprint(xs, ys)\n", "[[1], [2]] [[1, 5], [2]]\n")
runs("a function changes what it is given", "f(xs: Array[Int]):\n    xs[0] = 7\n    add(xs, 8)\nxs = [1]\nf(xs)\nprint(xs)\n", "[7, 8]\n")
runs("the same list twice", "f(a: Array[Int], b: Array[Int]):\n    a[0] = 5\n    add(b, a[0])\nx = [1]\nf(x, x)\nprint(x)\n", "[5, 5]\n")
runs("a row is shared with its list", "rows = [[1, 2], [3]]\nr = rows[0]\nr[1] = 9\nrows[1] = r\nadd(rows[1], 4)\nprint(rows)\n", "[[1, 9, 4], [1, 9, 4]]\n")
runs("var only gives the name another value", "var xs = [1]\nys = xs\nxs = [2]\nadd(xs, 3)\nprint(xs, ys)\n", "[2, 3] [1]\n")
runs("a function can give the caller's name another list", "f(xs: var Array[Int]): xs = [5]\nvar a = [1]\nb = a\nf(var a)\nprint(a, b)\n", "[5] [1]\n")
runs("a list in a plain type is shared by its copies", "type P:\n    xs: Array[Int]\n    n: Int\nvar p = P([1], 1)\nvar q = p\nadd(q.xs, 2)\nq.n = 5\nprint(p, q)\n", "P(xs: [1, 2], n: 1) P(xs: [1, 2], n: 5)\n")
runs("a literal is new each time", "f() -> Array[Int]:\n    xs = [1, 2]\n    add(xs, 3)\n    xs\nprint(f(), f())\n", "[1, 2, 3] [1, 2, 3]\n")
runs("a loop goes through what was there when it began", "xs = [1, 2]\nfor x in xs: add(xs, x * 10)\nprint(xs)\n", "[1, 2, 10, 20]\n")
stops("and says so when it is gone", "xs = [1, 2, 3]\nfor x in xs: takelast(xs)\nprint(xs)\n", ":2:")
runs("an element stays while it is used", "xs = [[1, 2], [3]]\nr = xs[0]\nxs[0] = [7]\nshorten(xs, 0)\nprint(r, xs)\n", "[1, 2] []\n")
runs("an operator gives a new list", "xs = [1, 2]\nys = xs .+ 1\nys[0] = 9\nprint(xs, ys, sort(xs), xs)\n", "[1, 2] [9, 3] [1, 2] [1, 2]\n")

# ---- mutable types
runs("a mutable type is shared too", ACCOUNT + 'pay(a: Account, n: Int): a.balance += n\na = Account("Ann", 1)\nb = a\npay(b, 5)\nprint(a, a == b, a == Account("Ann", 6), copy(a) == a)\n', "Account(owner: Ann, balance: 6) true true true\n")
runs("and its copy is not", ACCOUNT + 'a = Account("Ann", 1)\nb = copy(a)\nb.balance = 2\nb.owner = "Bob"\nprint(a, b)\n', "Account(owner: Ann, balance: 1) Account(owner: Bob, balance: 2)\n")
runs("in lists", ACCOUNT + 'a = Account("Ann", 1)\nall = [a, a, Account("Bob", 2)]\nall[1].balance = 9\nfor x in all: x.balance += 1\nprint(a.balance, for x in all: x.balance)\n', "11 [11, 11, 3]\n")
runs("a circle can be made, walked and let go", NODE + 'var n = 0\nfor i in 0..<2000:\n    a = Node("a{i}", [])\n    b = Node("b", [a])\n    add(a.next, b)\n    a.next[0].next[0].name = "c"\n    n += length(a.name)\nprint(n)\n', "2000\n")
runs("the copy of a circle is a circle", NODE + 'a = Node("a", [])\nadd(a.next, a)\nb = copy(a)\nb.name = "b"\nprint(a.name, b.next[0].name, b.next[0].next[0].name)\n', "a b b\n")
runs("an ordinary type is a value", "type P:\n    x: Int\nvar p = P(1)\nvar q = p\nq.x = 2\nprint(p, q)\n", "P(x: 1) P(x: 2)\n")
stops("so its name needs a var", "type P:\n    x: Int\np = P(1)\np.x = 2\n", "not marked var")
runs("mutable is still a fine name", "mutable = 3\nprint(mutable)\n", "3\n")

# ---- frozen
runs("frozen can be read", "xs = frozen([[1], [2]])\nprint(xs[1], sum(xs[0]), length(copy(xs)))\n", "[2] 1 2\n")
stops("but not changed", "xs = frozen([1, 2])\nadd(xs, 3)\n", ":2:", "frozen", "copy")
stops("at any depth", "f(r: Array[Int]): r[0] = 1\nxs = frozen([[1], [2]])\nf(xs[1])\n", ":1:", "frozen")
runs("its copy can", "xs = frozen([1])\nys = copy(xs)\nadd(ys, 2)\nprint(xs, ys)\n", "[1] [1, 2]\n")
stops("a mutable type too", ACCOUNT + 'a = frozen(Account("Ann", 1))\na.balance = 2\n', ":5:", "frozen")
stops("what was worked out while compiling stays", "t = @[1, 2, 3]\nt[0] = 5\n", ":2:", "copy")

# ---- var where it says nothing
stops("a var that says nothing", "f(xs: Array[Int]): xs[0] = 1\nys = [1]\nf(var ys)\n", ":3:", "shared", "without a 'var'")
stops("a name without var keeps its list", "xs = [1]\nxs = [2]\n", ":2:", "var")

# ---- several at once
runs("each pass of a parallel loop has its own", "ys = parallel for i in 0..<50:\n    xs = [i]\n    add(xs, i * 2)\n    xs\nadd(ys[3], 1)\nprint(length(ys), ys[3], ys[49])\n", "50 [3, 6, 1] [49, 98]\n")
stops("but none changes what all can see", "xs = [0]\nf(a: Array[Int], i: Int) -> Int:\n    a[0] = i\n    i\nys = parallel for i in 0..<50: f(xs, i)\nprint(length(ys))\n", ":3:")
runs("and reading is fine", "xs = [[1, 2], [3]]\nys = parallel for i in 0..<100: sum(xs[i % 2]) + length(xs)\nprint(sum(ys))\n", "500\n")

# ---- memory: what nobody has any more is gone
runs("a list that is replaced again and again", "var xs = fill(0, 1000)\nfor i in 0..<20000: xs = fill(i, 1000)\nprint(xs[0])\n", "19999\n")
runs("a very long chain is let go without running out of stack", NODE + 'var a = Node("end", [])\nfor i in 0..<100000: a = Node("n", [a])\na = Node("one", [])\nprint(a.name)\n', "one\n")

if __name__ == "__main__":
    finish()
