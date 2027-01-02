"""What is there for people who learn: lily help NAME, short forms for those who know more, and answers to habits from elsewhere."""

import re

from common import CHECKED, LILY, check, finish, sh, write


def told(*words):
    r = sh(LILY, "help", *words)
    return r.stdout + r.stderr


words = re.search(r"words of mine: (.*)", told("wobble"))[1].split("  ")
check("help lists its words", len(words) > 20, words)
for w in words:
    said = told(*w.split(" "))
    sample = "\n".join(x[4:] for x in re.match(r".*?:\n\n((?:    .*\n?)+)", said)[1].splitlines())
    r = sh(CHECKED, "run", write(sample))
    check(f"help {w}: its example runs", r.returncode == 0 and r.stdout and not r.stderr, r.stdout + r.stderr)
for w, want in [
    ("split", "split(t: Text, by: Text) -> Array[Text]"),
    ("split(", "at every space"),
    ("mean", "after  use statistics"),
    ("Dict", "type Dict[K, V]"),
    ("else", "if  does something"),
    ("frozen", "always there"),
]:
    check(f"help {w}", want in told(w), told(w)[:300])
check("help keeps to its memory", "Array[Text]" in sh(CHECKED, "help", "split").stdout)
r = sh(CHECKED, input="help count\n", stdin=None)
check("help in the conversation", "count(yes: Array[Bool]) -> Int" in r.stdout, r.stdout + r.stderr)


def runs(name, source, want):
    r = sh(CHECKED, "run", write(source))
    check(name, r.returncode == 0 and r.stdout == want and not r.stderr, r.stdout + r.stderr)


def says(source, line, *what):
    r = sh(CHECKED, "run", write(source))
    check(f"{source.splitlines()[line - 1]!r}: {what[0]}", r.returncode and f":{line}:" in r.stderr and all(w in r.stderr for w in what), r.stdout + r.stderr)


runs("two names change places", "var a = 1\nvar b = 2\n(a, b) = (b, a)\nprint(a, b)\n", "2 1\n")
runs("and so do places", "xs = [1, 2, 3]\n(xs[0], xs[last]) = (xs[last], xs[0])\nprint(xs)\n", "[3, 2, 1]\n")
runs("some of the names may be new", "var a = 1\n(a, b) = (2, 3)\n(_, a) = (5, 6)\nprint(a, b)\n", "6 3\n")
runs("again and again", "var a = 0\nvar b = 1\nfor _ in 1..10: (a, b) = (b, a + b)\nprint(a)\n", "55\n")
runs("rows change places", "xs = [[1], [2, 3]]\n(xs[0], xs[1]) = (xs[1], xs[0])\nadd(xs[0], 4)\nprint(xs)\n", "[[2, 3, 4], [1]]\n")
runs("a field is a function", "type P:\n    x: Int\n    y: Real\nps = [P(3, 1.5), P(1, 2.5)]\nprint(map(.x, ps), .y.(ps), sortby(.x, ps), sum(.x.(ps)))\n", "[3, 1] [1.5, 2.5] [P(x: 1, y: 2.5), P(x: 3, y: 1.5)] 4\n")
runs("questions about a whole list", "xs = [3, 1, 4]\nprint(some(xs .> 3), every(xs .> 3), count(xs .> 2), some([1 2] .> 5))\n", "true false 2 false\n")
runs("words of a text", 'print(split("  to be  or\\n"), split(""), split(" "))\n', "[to, be, or] [] []\n")
says("a = 1\n(a, b) = (2, 3)\n", 2, "not marked var")
says("xs = [1]\nprint([x^2 for x in xs])\n", 2, "a loop comes first")
says("xs = [1]\nprint(sum(x^2 for x in xs))\n", 2, "a loop comes first")
says("xs = [1]\nprint(for x in xs if x > 1: x)\n", 2, "filter(")
says("f = x -> x + 1\nprint(f(1))\n", 1, "'=>'")
says("x = 3\nprint(2x)\n", 2, "write 2 * x")
says("print(mean([1, 2]))\n", 1, "'statistics'", "use statistics")
says("print(any([true]))\n", 1, "'some'")
says("print(reduce(+, [1]))\n", 1, "'fold'")
says("xs = [1]\nprint(sort(xs, x => x))\n", 2, "function")

if __name__ == "__main__":
    finish()
