"""Talks to `lily` the way a person does: through a terminal, line by line, and with pasted text."""

import os, pty, re, select, sys, time


def ready(b):
    return re.sub(rb"\x1b\[[?0-9;]*[A-Za-z]|\r", b"", b).endswith((b"> ", b". "))


def screen(text, columns=80):
    """What a terminal would show: understands just the codes that library/terminal.lil uses."""
    rows, r, c = [[]], 0, 0
    for m in re.finditer(r"\x1b\[([?0-9;]*)([A-Za-z])|(.)", text, re.S):
        n = int(m[1]) if m[1] and m[1].isdigit() else 1
        k = m[2]
        if k == "A":
            r = max(r - n, 0)
        elif k == "B":
            r += n
            rows += [[] for _ in range(r + 1 - len(rows))]
        elif k == "C":
            c += n
        elif k == "J":
            if m[1] == "2":
                rows, r, c = [[]], 0, 0
            else:
                rows[r] = rows[r][:c]
                del rows[r + 1 :]
        elif k == "H":
            r = c = 0
        elif k:
            pass
        elif m[3] == "\r":
            c = 0
        elif m[3] == "\n":
            r += 1
            rows += [[]] * 0 if r < len(rows) else [[]]
        elif m[3] >= " ":
            if c >= columns:
                r += 1
                c = 0
                rows += [] if r < len(rows) else [[]]
            rows[r] += [" "] * (c - len(rows[r]))
            rows[r][c : c + 1] = [m[3]]
            c += 1
    return "\n".join("".join(x).rstrip() for x in rows)


def talk(steps, program="./lily", wait=6, term="dumb"):
    """steps: what is typed, each after the prompt came back. Gives the whole screen as text."""
    pid, fd = pty.fork()
    if not pid:
        os.environ["TERM"] = term
        os.environ.pop("NO_COLOR", None)
        os.execv(program, [program])
    out = b""

    def until(quiet):
        nonlocal out
        end = time.time() + wait
        new = b""
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], quiet if ready(new) else 0.5)
            if r:
                try:
                    got = os.read(fd, 65536)
                except OSError:
                    return False
                if not got:
                    return False
                out += got
                new += got
            elif ready(new):
                return True
        return True

    alive = until(0.08)
    for s in steps:
        if not alive:
            break
        os.write(fd, s.encode())
        alive = until(0.08)
    try:
        os.close(fd)
    except OSError:
        pass
    try:
        os.waitpid(pid, 0)
    except ChildProcessError:
        pass
    text = out.decode("utf-8", "replace")
    return text.replace("\r\n", "\n") if term == "dumb" else text


if __name__ == "__main__":
    print(talk([l.replace("\\n", "\n") + "\n" for l in sys.argv[1:]]))
