"""The tests, in sets, so that you only wait for what your change can break. The groups of a set run side by side.

python3 tests/run.py                 quick: most of the language, for after every change
python3 tests/run.py language        how programs are read and compiled, with random programs
python3 tests/run.py numbers         arithmetic, mathematics, ranges, lists and arrays, and the library against NumPy
python3 tests/run.py machines        contexts, other machines and systems, and calling C
python3 tests/run.py safety          attacks, damaged programs, and letting go of memory
python3 tests/run.py full            all of it, with many more random programs: before a version is complete
python3 tests/run.py ranges docs     or only these files
python3 tests/run.py --list          what is in each set

Only `full` tries everything: the others make do with fewer random programs (--quick, which also works for a single file).
"""

import concurrent.futures
import os
import subprocess
import sys
import time

TESTS = os.path.dirname(os.path.abspath(__file__))
SETS = {
    "quick": "samples mutable stops messages reach small ranges arrays tuples operators promotion broadcast partial docs shorter compiler learning untyped",
    "language": "mutable proofs conversation random_programs samples contexts stops messages reach parallel storage ranges arrays tuples operators promotion broadcast partial docs shorter compiler learning untyped",
    "numbers": "models random_programs maths small ranges arrays tuples operators promotion broadcast samples",
    "machines": "ffi system foreign maths modules parallel contexts targets definitions",
    "safety": "mutable damaged security random_programs stops storage",
    "full": "models mutable ffi damaged security system foreign random_programs conversation maths samples proofs stops reach modules small parallel contexts ranges arrays tuples messages targets operators promotion broadcast storage partial definitions docs shorter compiler learning untyped",
}  # the slow ones first, so that none of them is left over at the end


def run(name, flags):
    start = time.time()
    r = subprocess.run([sys.executable, f"{TESTS}/{name}.py", *flags], capture_output=True, text=True)
    lines = r.stdout.splitlines()
    wrong = [i for i, line in enumerate(lines) if line.startswith("FAIL ")]
    said = ["\n".join(lines[i : i + 6])[:900] for i in wrong]
    if r.returncode and not wrong:  # it broke off, which is no pass either
        said = [(r.stdout + r.stderr)[-1200:]]
    count = {k: sum(line.startswith(k + " ") for line in lines) for k in ("pass", "skip")}
    return name, count, said, time.time() - start


def main():
    words = [a for a in sys.argv[1:] if not a.startswith("-")] or ["quick"]
    flags = [a for a in sys.argv[1:] if a.startswith("-")]
    if "--list" in flags:
        for name, groups in SETS.items():
            print(f"{name:10}{groups}")
        return 0
    names = list(dict.fromkeys(g for w in words for g in SETS.get(w, w).split()))
    unknown = [n for n in names if not os.path.exists(f"{TESTS}/{n}.py")]
    if unknown:
        print(f"I don't know the tests '{unknown[0]}'. There are the sets {', '.join(SETS)}, and every file in tests/")
        return 2
    if "full" not in words and any(w in SETS for w in words) and "--quick" not in flags:
        flags.append("--quick")
    start, bad = time.time(), []
    with concurrent.futures.ThreadPoolExecutor(min(9, max(2, (os.cpu_count() or 4) * 2 // 3))) as pool:
        for job in concurrent.futures.as_completed([pool.submit(run, n, flags) for n in names]):
            name, count, said, took = job.result()
            skipped = f", {count['skip']} skipped" if count["skip"] else ""
            print(f"{'FAIL' if said else 'ok  '} {name:16} {count['pass']} passed{skipped}, {took:.0f} s", flush=True)
            bad += [(name, s) for s in said]
    for name, s in bad:
        print(f"\n---- {name}\n{s}")
    print(f"\n{len(bad)} failed" if bad else "\nEverything passed", f"in {time.time() - start:.0f} s")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
