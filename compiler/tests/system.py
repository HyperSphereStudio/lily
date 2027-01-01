"""The module os: time, settings, folders, and programs that are started with every kind of text."""

import os
import sys

from common import CHECKED, LILY, check, finish, outcome, sh, tmp, write

r, why = outcome(write("""use os
print(here(), processors(), pagesize(), processid() > 0, hostname() != "", home(), workingfolder(), temporary() != "")
start = ticks()
sleep(0.1)
passed = ticks() - start
print(passed >= 0.1 and passed < 5.0, now() > 1.7e9, memorysize() > 1000000)
set("LILY_TEST", "a = b")
print(setting("LILY_TEST"), setting("LILY_NOT_THERE"), setting(""))
print(enter("/"), workingfolder(), enter("/no/such/folder"))
"""))
home = os.environ.get("HOME", "/")
name = {"linux": "Linux", "darwin": "MacOS"}.get(sys.platform)
want = f"{name} {os.cpu_count()} {os.sysconf('SC_PAGESIZE')} true true {home} {tmp} true\ntrue true true\na = b none none\ntrue / false\n"
check("the computer says the same to Lily as to Python", r and r[0] == want, why or r)

r, why = outcome(write("""use os
tell(r) = match r:
    Finished(code, output): print(code, output)
    NoProgram(name, why): print("no {name}: {why}")
tell(run(["printf", "%s|", "a b", "$HOME", "\\"q\\"", "", "*", "é", "; echo bad"]))
tell(run(["sh", "-c", "exit 3"]))
tell(run(["sh", "-c", "kill -9 $$"]))
tell(run(["printenv", "LILY_TEST"]))
set("LILY_TEST", "here")
tell(run(["printenv", "LILY_TEST"]))
tell(run(["no_such_program"]))
tell(run([]))
tell(run(["echo", "a\\x00b"]))
print(length(try run(["head", "-c", "3000000", "/dev/zero"])))
length(f: Finished) = length(bytes(f.output))
for _ in 1..50: run(["true"]) catch NoProgram(_, _): print("?")
print("done")
"""))
want = (
    '0 a b|$HOME|"q"||*|é|; echo bad|\n3 \n137 \n1 \n0 here\n\nno no_such_program: No such file or directory\n'
    "no : there is no program to start\nno echo: a zero byte would end 'a\0b' early\n3000000\ndone\n"
)
check("programs get exactly what they are given, and say how they ended", r and r[0] == want, why or r)
r = sh(LILY, "run", write('use os\nprint("before")\nexit(7)\nprint("after")'))
check("exit ends the program with its number", (r.returncode, r.stdout) == (7, "before\n"), r.stdout + r.stderr)
r = sh(CHECKED, "run", write("library c:\n    getpid(x: i32) -> i32\nuse posix\nprint(c.getpid(1) > 0, c.isatty(99))"))
check("a list of your own comes before a public one", r.stdout == "true 0\n", r.stderr)
r = sh(
    CHECKED,
    "run",
    write("use posix\ntype Csize:\n    n: Int\nvar raw = fill(u8(0), 9)\nprint(c.read(99, var raw, length(raw)))"),
)
check("the types in a list mean what they mean in its own file", r.stdout == "Clong(value: -1)\n", r.stderr)
r = sh(CHECKED, "run", write("use files\nprint(c.getpid())"))
check("a list is public only in the file that says so", r.returncode == 1 and "getpid" in r.stderr, r.stdout + r.stderr)

if __name__ == "__main__":
    finish()
