"""The parts stay apart: core/ works with no module at all, and a module is there only if it was asked for."""

import glob, os, re, subprocess, tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALONE = r"""#include "compile.h"
#include <string.h>
int main(int argc, char **argv) {          /* prints the Core of a program, or why not */
    Program p; (void)argc; program_begin(&p, "t.lil", argv[1], strlen(argv[1]), NULL);
    if (setjmp(p.ly.escape)) { ly_report(&p.ly, stdout); program_end(&p); return 1; }
    program_compile(&p); Buf b = {0}; for (int i = 0; i < p.core.nfn; i++) if (!p.core.fn[i]->away) core_print(&b, p.core.fn[i]);
    fwrite(b.data, 1, b.len, stdout); buf_free(&b); program_end(&p); return 0;
}
"""


def tests(check):
    def sh(*a, d=HERE):
        return subprocess.run(list(a), capture_output=True, text=True, cwd=d, timeout=600)

    with tempfile.TemporaryDirectory() as d:
        open(f"{d}/alone.c", "w").write(ALONE)
        r = sh(
            "gcc",
            "-std=gnu11",
            "-w",
            "-g",
            "-fsanitize=address,undefined",
            f"-I{HERE}/core",
            f"-I{HERE}/build",
            f"{d}/alone.c",
            *glob.glob(f"{HERE}/core/*.c"),
            "-o",
            f"{d}/alone",
            "-lm",
        )
        check("modules: core builds with no module", not r.returncode, r.stderr[-600:])
        r = sh(f"{d}/alone", "twice(x: Int) = 2 * x\nprint(twice(4))")
        check("modules: and gives Core", r.returncode == 0 and "i64.mul(2, x)" in r.stdout, r.stdout + r.stderr[:300])
        r = sh(f"{d}/alone", "print(@(2 + 3))")
        check(
            "modules: and says so when something has to run",
            "nothing here can run programs" in r.stdout and not r.stderr,
            r.stdout + r.stderr[:300],
        )
        open(f"{d}/x.lil", "w").write("public f(x: Int) -> Int = x")
        r = sh("./lily", "export", f"{d}/x.lil")
        check(
            "modules: what was not built in is not there, and Lily says where it is",
            r.returncode == 2 and "module export-c" in r.stderr,
            r.stderr[:300],
        )
        check(
            "modules: help lists only what is there",
            "lily export" not in sh("./lily", "help").stdout
            and "lily export FILE" in sh("./lily-checked", "help").stdout,
        )
    reach = [
        f"{f}: {i}"
        for f in glob.glob(f"{HERE}/core/**/*.[ch]", recursive=True)
        for i in re.findall(r'#include "(.*?)"', open(f).read())
        if ".." in i or "modules" in i
    ]
    check("modules: nothing in core/ includes a module", not reach, reach)


if __name__ == "__main__":
    tests(lambda n, ok, note="": print("pass" if ok else "FAIL", n, "" if ok else note))
