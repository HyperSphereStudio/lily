"""Only what a program gets to becomes Core, and only when it gets there. `lily check` and libraries ask for everything."""

from common import LILY, check, finish, sh, write


def says(name, command, src, good, *parts, never=()):
    r = sh(LILY, command, write(src))
    out = r.stdout + r.stderr
    check(name, (r.returncode == 0) == good and all(p in out for p in parts) and not any(p in out for p in never), out)


WRONG = {
    "with types": 'bad(x: Int) -> Int = x + "a"',
    "without types": 'bad(x) = x + "a"',
    "with a name that means nothing": "bad(x) = nosuch(x)",
    "with conditions": "concept O[T]:\n    (a: T) < (b: T) -> Bool\nbad(x: T) where O[T] = x + x",
    "a type": "type Bad:\n    x: Nosuch",
}
for name, src in WRONG.items():
    says(f"nobody gets to it: {name}", "run", src + '\nprint("fine")\n', True, "fine")
    says(f"nor when all of the program becomes Core: {name}", "core", src + '\nprint("fine")\n', True, "fine", never=["bad", "Bad"])
for name in ("with types", "with a name that means nothing", "with conditions", "a type"):
    says(f"lily check looks at it: {name}", "check", WRONG[name] + '\nprint("fine")\n', False)
    says(f"and so it is in a library: {name}", "run", WRONG[name] + "\n", False)
LATER = 'bad(x: Int) -> Int = x + "a"\ngo(n: Int) -> Int = if n > 5: bad(n) else: n\nprint("start")\nprint(go(1))\nprint(go(6))\nprint("end")\n'
says("the program runs until it gets there", "run", LATER, False, "start\n1\n", "text grows only", never=["end"])
says("and is refused at once if it is compiled", "core", LATER, False, "text grows only", never=["start"])
CLAIM = "concept Shape:\n    area(s: Shape) -> Real\ntype Box:\n    w: Real\narea(b: Box) -> Real = %s\nclaim Shape[Box]\nprint(1)\n"
says("a claim asks whether a function is there, and not what is in it", "run", CLAIM % 'b.w + "a"', True, "1")
says("also when all of the program becomes Core", "core", CLAIM % "b.w * b.w", True, never=["area("])
says("until the program gets there", "run", CLAIM % 'b.w + "a"' + "print(area(Box(2.0)))\n", False, "1\n", "text grows only")
says("and then it is made once", "core", CLAIM % "b.w * b.w" + "print(area(Box(2.0)))\n", True, "area(b: Box)", never=["area_2"])
says("main is a beginning too", "run", 'bad(x: Int) -> Int = x + "a"\nmain():\n    print("fine")\n', True, "fine")
says("functions that are first needed in a loop, and call themselves", "run", "even(n: Int) -> Bool = if n == 0: true else: odd(n - 1)\nodd(n: Int) -> Bool = if n == 0: false else: even(n - 1)\nfor i in 1..3: print(even(i))\n", True, "false\ntrue\nfalse\n")
says("a function value that only a later function makes", "run", "pick(n: Int) -> Int -> Int:\n    fs: Array[Int -> Int] = [x => x + 1, x => x * 10]\n    fs[n]\nuse2(n: Int) -> Int:\n    f = pick(n)\n    f(5)\nprint(use2(0), use2(1))\n", True, "6 50\n")
says("parallel, first needed while it runs", "run", "sq(n: Int) -> Int = n * n\nall(n: Int) -> Array[Int] = parallel for i in 0..<n: sq(i)\nprint(all(4))\n", True, "[0, 1, 4, 9]\n")
finish()
