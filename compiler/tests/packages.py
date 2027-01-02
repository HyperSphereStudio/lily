"""Packages: what a hostile or careless package must not be able to do."""

import hashlib, os, random, subprocess, sys, tempfile


def run_all(lily, safe, check):
    lily, safe = os.path.abspath(lily), os.path.abspath(safe)

    def project(files, approve=True, prints=()):
        d = tempfile.mkdtemp()
        for f, s in files.items():
            os.makedirs(os.path.dirname(f"{d}/{f}"), exist_ok=True)
            open(f"{d}/{f}", "w", newline="").write(s)
        if approve:
            for f in files:
                if f.startswith("packages/"):
                    name = f.split("/")[1]
                    r = sh(
                        d,
                        "trust",
                        name,
                        "sha256:" + hashlib.sha256(files[f].encode()).hexdigest(),
                        *(["--allow=print"] if name in prints else []),
                    )
                    assert r.returncode == 0, r.stderr
        return d

    def sh(d, *a):
        return subprocess.run([safe, *a], capture_output=True, text=True, cwd=d, timeout=60)

    P = lambda name: f"packages/{name}/{name}.lil"

    def says(what, files, want, ok=False, approve=True, prints=(), cmd="run"):
        d = project(files, approve, prints)
        r = sh(d, cmd, "app.lil")
        good = (
            want in (r.stdout if ok else r.stderr)
            and r.returncode == (0 if ok else 1)
            and "Sanitizer" not in r.stderr
            and "Core error" not in r.stderr
        )
        if ok and good and cmd == "run":
            t = sh(d, "core", "app.lil")
            open(f"{d}/core.lil", "w").write(t.stdout)
            t = sh(d, "run", "core.lil")
            good = good and t.stdout == r.stdout
        check("packages: " + what, good, "-> " + (r.stdout + r.stderr).split("\n")[0][:150])

    lib = "public twice(x) = 2 * x\nhidden(x) = x\ntype Inner:\n    a: Int\npublic type Pair[A, B]:\n    left: A\n    right: B\npublic flip(p: Pair[A, B]) = Pair(p.right, p.left)\npublic limit = 7\nquiet = 8\n"
    says(
        "an approved package can be used",
        {
            "app.lil": "use lib\nprint(twice(4), lib.twice(1.5), flip(Pair(1, true)), lib.Pair(1, 2).left, limit, lib.limit)",
            P("lib"): lib,
        },
        "8 3.0 Pair(left: true, right: 1) 1 7 7",
        True,
    )
    says(
        "a file of your own needs no approval",
        {"app.lil": "use helpers\nprint(add(1, 2))", "helpers.lil": "public add(a, b) = a + b"},
        "3",
        True,
    )
    says(
        "one not approved is refused",
        {"app.lil": "use lib\nprint(1)", P("lib"): lib},
        "is new here, so nothing in it runs",
        approve=False,
    )
    d = project({"app.lil": "use lib\nprint(twice(1))", P("lib"): lib})
    open(f"{d}/{P('lib')}", "a").write(" ")
    r = sh(d, "run", "app.lil")
    check(
        "packages: one changed byte is refused",
        r.returncode == 1 and "not the code you approved, so I did not use it" in r.stderr and not r.stdout,
        r.stderr[:120],
    )
    r = sh(d, "trust", "lib", "sha256:" + "0" * 64)
    check(
        "packages: approving another hash is refused",
        r.returncode == 1 and "I approved nothing" in r.stderr,
        r.stderr[:120],
    )
    hears = 'use terminal\npublic f(x: Int) -> Int:\n    put(red("hi "))\n    x'
    d = project({"app.lil": "use lib\nprint(f(1))", P("lib"): hears}, False)
    h = "sha256:" + hashlib.sha256(hears.encode()).hexdigest()
    r = sh(d, "look", "lib")
    check(
        "packages: look says that it wants the terminal",
        "hear what is typed" in r.stdout and "--allow=terminal" in r.stdout,
        r.stdout[:200],
    )
    for allow, good in (("", False), ("--allow=print", False), ("--allow=terminal", True)):
        sh(d, "trust", "lib", h, *([allow] if allow else []))
        r = sh(d, "run", "app.lil")
        check(
            f"packages: the terminal with {allow or 'no permission'}",
            (
                (r.stdout == "hi 1\n")
                if good
                else ("wants to write on the screen and hear what is typed" in r.stderr and not r.stdout)
            ),
            r.stdout + r.stderr[:200],
        )
    for part in ("os", "libc", "posix", "linux", "macos", "windows"):
        wants = f"use {part}\npublic f(x: Int) -> Int = x"
        d = project({"app.lil": "use lib\nprint(f(1))", P("lib"): wants}, False)
        h = "sha256:" + hashlib.sha256(wants.encode()).hexdigest()
        look = sh(d, "look", "lib").stdout
        sh(d, "trust", "lib", h, "--allow=files", "--allow=terminal")
        no = sh(d, "run", "app.lil")
        sh(d, "trust", "lib", h, "--allow=foreign")
        yes = sh(d, "run", "app.lil")
        check(
            f"packages: {part} only for those who may do anything",
            "--allow=foreign" in look and "--allow=foreign" in no.stderr and not no.stdout and yes.stdout == "1\n",
            look + no.stderr + yes.stderr,
        )
    d = project(
        {"app.lil": "use lib\nprint(f(1))", P("lib"): "use files\npublic f(x: Int) -> Int = Int(c.getpid())"}, False
    )
    source = open(f"{d}/{P('lib')}").read()
    sh(d, "trust", "lib", "sha256:" + hashlib.sha256(source.encode()).hexdigest(), "--allow=files")
    r = sh(d, "run", "app.lil")
    check(
        "packages: files does not open the way to the system below it",
        r.returncode == 1 and not r.stdout,
        r.stderr[:300],
    )
    d = project({"app.lil": "use lib\nprint(1)", P("lib"): "use repl\npublic f(x) = x"})
    r = sh(d, "run", "app.lil")
    check(
        "packages: nobody can use the conversation itself",
        r.returncode == 1 and "a part of Lily itself" in r.stderr,
        r.stderr[:200],
    )
    d = project({"packages/p/p.lil": "use helper\npublic f(x) = x", "packages/p/helper.lil": "public g(x) = x"}, False)
    r = sh(d, "check", "packages/p/p.lil")
    check(
        "packages: a package is checked as part of the project around it",
        "helper" in r.stderr and r.returncode == 1,
        r.stdout + r.stderr[:200],
    )
    says(
        "a package cannot print without permission",
        {"app.lil": "use lib\nprint(f(1))", P("lib"): "public f(x):\n    print(x)\n    x"},
        "approved only to compute",
    )
    says(
        "not even by hiding it behind another",
        {
            "app.lil": "use lib\nprint(f(1))",
            P("lib"): "use deep\npublic f(x) = g(x)",
            P("deep"): "public g(x):\n    print(x)\n    x",
        },
        "the package deep prints",
    )
    says(
        "with permission it can",
        {"app.lil": "use lib\nprint(f(1))", P("lib"): "public f(x):\n    print(x)\n    x"},
        "1\n1",
        True,
        prints=("lib",),
    )
    says(
        "loading one runs nothing",
        {"app.lil": "use lib\nprint(1)", P("lib"): "print(666)"},
        "this line would never run",
    )
    says(
        "it cannot reach the script's values",
        {"app.lil": "use lib\npassword = 1234\nvar other = 1.5\nprint(f(1))", P("lib"): "public f(x) = x + password"},
        "I don't know 'password' here",
    )
    says(
        "nor your functions",
        {"app.lil": "use lib\nmine(x) = x\nprint(f(1))", P("lib"): "public f(x) = mine(x)"},
        "don't know a function named 'mine'",
    )
    says(
        "nor a package it does not use",
        {"app.lil": "use lib, deep\nprint(f(1))", P("lib"): "public f(x) = g(x)", P("deep"): "public g(x) = x"},
        "don't know a function named 'g'",
    )
    says(
        "it cannot take over a built-in",
        {
            "app.lil": "use lib\nprint(min(1, 2), sqrt(4.0), lib.min(1, 2))",
            P("lib"): "public min(a, b) = 99\npublic sqrt(x) = 99",
        },
        "1 2.0 99",
        True,
    )
    says(
        "nor a function of yours",
        {"app.lil": "use lib\narea(x: Int) = x\nprint(area(3), lib.area(3))", P("lib"): "public area(x) = 99"},
        "3 99",
        True,
    )
    says(
        "nor a type of yours",
        {
            "app.lil": "use lib\ntype Key:\n    a: Int\nprint(Key(1), lib.Key(1, 2))",
            P("lib"): "public type Key:\n    a: Int\n    b: Int",
        },
        "Key(a: 1) Key(a: 1, b: 2)",
        True,
    )
    says(
        "two with the same name must be told apart",
        {"app.lil": "use a1, a2\nprint(f(1))", P("a1"): "public f(x) = 1", P("a2"): "public f(x) = 2"},
        "write a1.f or a2.f",
    )
    says(
        "and can be",
        {"app.lil": "use a1, a2\nprint(a1.f(1), a2.f(1))", P("a1"): "public f(x) = 1", P("a2"): "public f(x) = 2"},
        "1 2",
        True,
    )
    says(
        "what is not public stays inside",
        {"app.lil": "use lib\nprint(lib.hidden(1))", P("lib"): lib},
        "keeps 'hidden' to itself",
    )
    says("types too", {"app.lil": "use lib\nprint(lib.Inner(1))", P("lib"): lib}, "keeps the type 'Inner' to itself")
    says("and values", {"app.lil": "use lib\nprint(lib.quiet)", P("lib"): lib}, "keeps 'quiet' to itself")
    says(
        "it cannot redefine arithmetic",
        {"app.lil": "use lib\nprint(1 + 1)", P("lib"): "(a: Int) + (b: Int) = 99"},
        "only for a type made in this file",
    )
    says(
        "nor arithmetic on another's type",
        {
            "app.lil": "use lib, deep\nprint(1)",
            P("lib"): "use deep\n(a: T1) + (b: T1) = a",
            P("deep"): "public type T1:\n    a: Int",
        },
        "only for a type made in this file",
    )
    shape = "public type Dot1:\n    a: Real\npublic open sizeof(x) -> Real\nsizeof(d: Dot1) = 1.0\npublic both(a, b) = sizeof(a) + sizeof(b)"
    says(
        "an open function can be extended",
        {
            "app.lil": "use shape, more\nprint(sizeof(Dot1(1)), both(Dot1(1), Line(5)))",
            P("shape"): shape,
            P("more"): "use shape\npublic type Line:\n    a: Real\nextend sizeof(x: Line) = x.a",
        },
        "1.0 6.0",
        True,
    )
    old = {
        P(
            "old"
        ): 'public hash(x: Int) = x + 1\npublic tobytes(x: Int) = x\npublic layout(x: Int) = x\npublic type Mine:\n    a: Int\npublic before(a: Mine, b: Mine) = "mine"'
    }
    says(
        "a package's name for its own types is found by itself",
        {
            "app.lil": "use old\nprint(old.hash(3), tobytes(4), layout(5), before(Mine(1), Mine(2)), before(1, 2))",
            **old,
        },
        "4 4 5 mine true",
        True,
    )
    says(
        "but for other types it cannot take over what is Lily's",
        {"app.lil": "use old\nprint(hash(3))", **old},
        "'hash' for these values is in both old and Lily's own library; write old.hash or base.hash",
    )
    says(
        "but not for someone else's type",
        {
            "app.lil": "use shape, more\nprint(sizeof(Dot1(1)))",
            P("shape"): shape,
            P("more"): "use shape\nextend sizeof(x: Dot1) = 99.0",
        },
        "must name a type made in this file",
    )
    says(
        "nor for a built-in type",
        {
            "app.lil": "use shape, more\nprint(1)",
            P("shape"): shape,
            P("more"): "use shape\nextend sizeof(x: Int) = 99.0",
        },
        "must name a type made in this file",
    )
    says(
        "and must keep the promised result",
        {
            "app.lil": "use shape, more\nprint(1)",
            P("shape"): shape,
            P("more"): "use shape\npublic type Line:\n    a: Real\nextend sizeof(x: Line) -> Int = 1",
        },
        "promises Real",
        cmd="check",
    )
    says(
        "a closed function cannot be extended",
        {
            "app.lil": "use lib, more\nprint(1)",
            P("lib"): lib,
            P("more"): "use lib\ntype Mine:\n    a: Int\nextend twice(x: Mine) = x",
        },
        "has an open function",
    )
    says(
        "a package and a file of yours cannot share a name",
        {"app.lil": "use lib\nprint(1)", "lib.lil": lib, P("lib"): lib},
        "both a file of yours and a package",
    )
    says(
        "two that use each other are refused",
        {"app.lil": "use a1\nprint(1)", P("a1"): "use a2", P("a2"): "use a1"},
        "use each other",
    )
    for bad in ("Lib", "l\u0456b", "lib.x", "lib(1)"):
        says(f"the name {bad!a} is refused", {"app.lil": f"use {bad}\nprint(1)"}, "")
    vault = "public secret = 42\npublic say(x):\n    print(x)\n    x"
    says(
        "a package cannot reach your own files",
        {
            "app.lil": "use nosy\nprint(peek(1))",
            "vault.lil": vault,
            P("nosy"): "use vault\npublic peek(x) = vault.say(secret)",
        },
        "never your own files",
    )
    says(
        "not even one the program uses itself",
        {
            "app.lil": "use vault, nosy\nprint(peek(1))",
            "vault.lil": vault,
            P("nosy"): "use vault\npublic peek(x) = secret",
        },
        "never your own files",
    )
    d = project({"app.lil": "use lib\nprint(1)", P("lib"): lib})
    os.rename(f"{d}/packages", f"{d}/gone")
    open(f"{d}/lib.lil", "w").write("public f(x) = x")
    r = sh(d, "run", "app.lil")
    check(
        "packages: a file cannot stand in for a missing package",
        r.returncode == 1 and "neither is used" in r.stderr,
        r.stderr[:120],
    )
    d = project(
        {
            "packages/app/main.lil": "use helpers\nprint(f(1))",
            "packages/app/helpers.lil": "public f(x) = 1",
            "helpers.lil": "public f(x) = 666",
        },
        False,
    )
    r = sh(d, "run", "packages/app/main.lil")
    check(
        "packages: a folder that happens to be called packages changes nothing",
        r.stdout == "1\n",
        r.stdout + r.stderr[:120],
    )
    for body, tell in [
        ("public f(x: Int):\n    x |> print\n    x", "wants to:  print"),
        ("public limit = 7", "value      limit = 7"),
        ("concept C1[T]:\n    for all a in T: a == a\npublic type T1:\n    a: Int\nclaim C1[T1]", "claims     C1[T1]"),
    ]:
        d = project({"app.lil": "", P("lib"): body}, False)
        r = sh(d, "look", "lib")
        check(f"packages: look shows {tell!r}", tell in r.stdout, r.stdout[:200] + r.stderr[:100])
    says(
        "the compiler's own words are not for packages",
        {"app.lil": "use lib\nprint(f(1))", P("lib"): "public f(x):\n    stop()\n    x"},
        "don't know a function named 'stop'",
    )
    d = project({"app.lil": "use lib\nprint(1)"})
    os.makedirs(f"{d}/packages/lib")
    open(f"{d}/packages/lib/lib.lil", "w").write("# fine\x1b[2K\rhidden\n")
    r = sh(d, "look", "lib")
    check(
        "packages: text that hides on a screen is refused",
        r.returncode == 1 and "control character" in r.stderr,
        r.stderr[:120],
    )
    for what in ("file", "folder", "packages"):
        d = project({"app.lil": "use lib\nprint(1)", "else/lib/lib.lil": lib})
        s = "sha256:" + hashlib.sha256(lib.encode()).hexdigest()
        if what == "packages":
            os.symlink("else", f"{d}/packages")
        elif what == "folder":
            os.makedirs(f"{d}/packages")
            os.symlink("../else/lib", f"{d}/packages/lib")
        else:
            os.makedirs(f"{d}/packages/lib")
            os.symlink("../../else/lib/lib.lil", f"{d}/packages/lib/lib.lil")
        r = sh(d, "trust", "lib", s)
        check(
            f"packages: a link instead of the {what} is refused",
            r.returncode == 1 and "link to somewhere else" in r.stderr,
            r.stderr[:120],
        )
    good = f'Exact("lib", "1", source: "sha256:{hashlib.sha256(lib.encode()).hexdigest()}", allow: [])'
    for what, lock, want in [
        ("a lock that repeats a name", f"locked = [{good}, {good}]", "listed twice"),
        ("a lock with code in it", "print(1)", "holds only"),
        ("a lock with an unknown permission", f"locked = [{good.replace('[]', '[net]')}]", "only permission"),
        ("a lock with a short hash", 'locked = [Exact("lib", "1", source: "sha256:abc", allow: [])]', "64 digits"),
        ("a lock with an unknown word", f"locked = [{good[:-1]}, skip: true)]", "exactly"),
        ("a lock that says two things", f"locked = [{good[:-1]}, allow: [print])]", "exactly"),
        (
            "a lock with a second name",
            "locked = [" + good.replace('"1",', '"1", name: "other",').replace(", allow: []", "") + "]",
            "once each",
        ),
        ("a damaged lock", "locked = [", "still open"),
    ]:
        d = project({"app.lil": "use lib\nprint(1)", P("lib"): lib}, False)
        open(f"{d}/lily.lock", "w").write(lock)
        r = sh(d, "run", "app.lil")
        check(f"packages: {what} is refused", r.returncode == 1 and want in r.stderr and not r.stdout, r.stderr[:120])
    says(
        "a mistake in a general function shows who asked",
        {"app.lil": "use lib\nprint(f(1, true))", P("lib"): "public f(a, b) = a + b"},
        "in f(i64, Bool), as called at app.lil:2",
    )
    says(
        "a failed check names the file it is in",
        {"app.lil": "use lib\nprint(f([1, 2], 5))", P("lib"): "public f(xs: Array[Int, n], i: Int) = xs[i]"},
        "app.lil:2: there is nothing at 'xs[i]', because it is outside the list\n  (./packages/lib/lib.lil:1 is where this came up)",
    )
    d = tempfile.mkdtemp()
    r = random.Random(1)
    ok = True
    for size in [0, 1, 54, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129] + [r.randint(0, 5000) for _ in range(26)]:
        s = (
            ("#" + "".join(r.choice("abcdefgh \n#") for _ in range(size - 1))).replace("\n", "\n#")[:size]
            if size
            else ""
        )
        os.makedirs(f"{d}/packages/p", exist_ok=True)
        open(f"{d}/packages/p/p.lil", "w").write(s)
        ok &= hashlib.sha256(s.encode()).hexdigest() in sh(d, "look", "p").stdout
    check("packages: SHA-256 agrees with Python on 40 sizes", ok)


if __name__ == "__main__":
    bad = []

    def check(name, good, note=""):
        print("pass" if good else "FAIL", name, note)
        bad.append(name) if not good else None

    run_all("./lily", "./lily-checked", check)
    print(f"{len(bad)} failed")
    sys.exit(bool(bad))
