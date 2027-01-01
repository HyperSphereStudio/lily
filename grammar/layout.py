"""What the grammar does not say: which lines belong together. Words go in, and come out with NL, INDENT and DEDENT between them.

An indented line opens a block, and one further to the left ends it. Inside ( ) and [ ] lines mean nothing. A line that is indented and
begins with one of JOINING goes on with the one before."""

from antlr4 import Token
from antlr4.ListTokenSource import ListTokenSource
from antlr4.CommonTokenFactory import CommonTokenFactory

JOINING = (".", "|>", "where", "or", "and")
CLOSES = {")": "(", "]": "["}


class LilyError(Exception):
    pass


def fail(line, why):
    raise LilyError(f"line {line}: {why}")


def layout(lexer, kinds, src):
    """kinds: the numbers of NL, INDENT and DEDENT"""
    nl, indent, dedent = kinds
    lines = src.split("\n")
    words, out, levels, brackets = lexer.getAllTokens(), [], [0], []

    def put(kind, at):
        t = CommonTokenFactory.DEFAULT.create(at.source, kind, "", Token.DEFAULT_CHANNEL, -1, -1, at.line, at.column)
        out.append(t)

    before = None
    for t in words:
        fresh = before is None or t.line != before.line
        if fresh and not brackets:
            if "\t" in lines[t.line - 1][: t.column]:
                fail(t.line, "indent with spaces, not tabs")
            if before is None:
                if t.column:
                    fail(t.line, "the first line must not be indented")
            elif not (t.text in JOINING and t.column > levels[-1]):
                put(nl, t)
                if t.column > levels[-1]:
                    levels.append(t.column)
                    put(indent, t)
                while t.column < levels[-1]:
                    levels.pop()
                    put(dedent, t)
                    put(nl, t)
                if t.column != levels[-1]:
                    fail(t.line, "this indentation matches no open block")
        if t.text in ("(", "["):
            brackets.append(t)
        elif t.text in CLOSES:
            if not brackets:
                fail(t.line, f"'{t.text}' closes nothing")
            if brackets.pop().text != CLOSES[t.text]:
                fail(t.line, f"'{t.text}' closes something else")
        out.append(t)
        before = t
    if brackets:
        fail(brackets[-1].line, f"'{brackets[-1].text}' is never closed")
    if before:
        end = before.clone()
        end.line = len(lines)
        put(nl, end)
        for _ in levels[1:]:
            put(dedent, end)
            put(nl, end)
    return ListTokenSource(out)
