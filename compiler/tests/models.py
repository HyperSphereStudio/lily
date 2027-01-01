"""Random programs compared with the same programs in Python, where everything is simpler and slower."""

from common import CHECKED, LILY, QUICK, check, finish, outcome, write

import containers, failures, library, lists, nested, packages

library.main(LILY, check)

wrong, ran = nested.main(CHECKED, 120 if not QUICK else 15, 5)
check(
    "random programs with lists of lists and trees agree with Python",
    not wrong,
    f"{ran} programs",
)
wrong, ran = lists.main(CHECKED, 200 if not QUICK else 20, 9)
check(
    "random programs with lists agree with Python, and so does their Core",
    not wrong,
    f"{ran} programs",
)
wrong, refused, failed, why = failures.main(LILY, CHECKED, 300 if not QUICK else 30, 5)
check(
    "random failures behave like the Python model, trails included",
    not wrong and not refused,
    f"{failed} ended with an unhandled failure",
)
[print(w[0], w[2], w[3]) for w in wrong[:1]]
r, why = outcome(
    write(
        "type Full\nsave(x: Int) -> nothing or Full:\n    if x > 3: return Full\nmain() -> nothing or Full:\n    try save(1)\n    for _ in 1..2: print(1)\n    try save(5)\n"
    )
)
check(
    "a main that fails says why",
    r and r[2] == 1 and r[0] == "1\n1\n" and "Full\n  failed in save, line 3\n  passed on by main, line 7" in r[1],
    why or r,
)


n, wrong = containers.main(LILY, 400 if not QUICK else 40)
check("dictionaries, sets, queues and heaps agree with Python", not wrong, f"{n} programs")
[print(w) for w in wrong[:1]]
n, wrong = containers.main(CHECKED, 60, 8)
check("and keep their memory in order", not wrong, f"{n} programs")
[print(w) for w in wrong[:1]]


packages.run_all(LILY, CHECKED, check)

if __name__ == "__main__":
    finish()
