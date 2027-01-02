"""What the grammar does not say: which words belong together. Words go in, and come out with these between them:

NL, INDENT, DEDENT   An indented line opens a block, and one further to the left ends it. Inside ( ) and [ ] lines mean nothing. A line that is
                     indented and begins with one of JOINING goes on with the one before.
GAP, ROW             Inside of [1 2; 3 4], a space or a new line between two values. With a comma anywhere in the brackets it is a list, and
                     spaces mean nothing. [1 -2] are two values, and [1 - 2] and [1-2] are one.

The short form, docs/short-form.md, has the same grammar. Only what comes before it differs, and compiler/core/lex.c does that: { is ':' NL INDENT,
} is NL DEDENT, ; is NL, ret is 'return', and so on."""

from antlr4 import Token
from antlr4.ListTokenSource import ListTokenSource
from antlr4.CommonTokenFactory import CommonTokenFactory

JOINING = (".", "|>", "where", "or", "and")
CLOSES = {")": "(", "]": "["}


class LilyError(Exception):
    pass


def fail(line, why):
    raise LilyError(f"line {line}: {why}")


class Bracket:
    def __init__(s, word, first, values):
        s.word, s.first, s.values, s.commas = word, first, values, False  # values: [1, 2] or [1 2; 3 4], and no index


def layout(lexer, kinds, src):
    """kinds: the parser, which knows the numbers of all kinds of words"""
    lines = src.split("\n")
    words, out, levels, brackets = lexer.getAllTokens(), [], [0], []
    values = (kinds.NUMBER, kinds.STRING, kinds.NAME)

    def put(kind, at):
        out.append(CommonTokenFactory.DEFAULT.create(at.source, kind, "", Token.DEFAULT_CHANNEL, -1, -1, at.line, at.column))

    def named(t):  # a name, also one of those that mean something in one place
        return t.type == kinds.NAME or t.text in ("on", "any", "all", "with", "library", "parallel", "trusted", "true", "false")

    def ends(i):
        t = words[i]
        return t.type in values or named(t) or t.text in (")", "]", "?", "'") or (t.text.isalpha() and t.text != "by" and i > 0 and words[i - 1].text == ".")

    def starts(i):
        t = words[i]
        if t.text == "-":
            return not src[t.stop + 1 : t.stop + 2].isspace()
        return t.type in values or named(t) or t.text in ("(", "[", "$", "@", "not", "try", "if", "for", "match")

    for i, t in enumerate(words):
        before = words[i - 1] if i else None
        fresh = not before or t.line != before.line
        spaced = fresh or before.stop + 1 < t.start
        inside = brackets[-1] if brackets else None
        if fresh and not brackets:
            if "\t" in lines[t.line - 1][: t.column]:
                fail(t.line, "indent with spaces, not tabs")
            if not before:
                if t.column:
                    fail(t.line, "the first line must not be indented")
            elif not (t.text in JOINING and t.column > levels[-1]):
                put(kinds.NL, t)
                if t.column > levels[-1]:
                    levels.append(t.column)
                    put(kinds.INDENT, t)
                while t.column < levels[-1]:
                    levels.pop()
                    put(kinds.DEDENT, t)
                    put(kinds.NL, t)
                if t.column != levels[-1]:
                    fail(t.line, "this indentation matches no open block")
        gap = inside and inside.values and spaced and ends(i - 1) and starts(i)
        if gap:
            put(kinds.ROW if fresh else kinds.GAP, t)
        if t.text[0] == ";" and not (inside and inside.values and not inside.commas):
            fail(t.line, "';' belongs into a matrix, [1 2; 3 4]")
        if t.text == "'" and (spaced or not ends(i - 1)):
            fail(t.line, "text goes between double quotes")
        if t.text == "," and inside:
            inside.commas = True
        out.append(t)
        if t.text in ("(", "["):
            brackets.append(Bracket(t, len(out), t.text == "[" and bool(gap or not before or not ends(i - 1))))
        elif t.text in CLOSES:
            if not brackets:
                fail(t.line, f"'{t.text}' closes nothing")
            b = brackets.pop()
            if b.word.text != CLOSES[t.text]:
                fail(t.line, f"'{t.text}' closes something else")
            if b.commas and b.values:
                out[b.first :] = without_gaps(out[b.first :], (kinds.GAP, kinds.ROW))
    if brackets:
        fail(brackets[-1].word.line, f"'{brackets[-1].word.text}' is never closed")
    if words:
        end = words[-1].clone()
        end.line = len(lines)
        put(kinds.NL, end)
        for _ in levels[1:]:
            put(kinds.DEDENT, end)
            put(kinds.NL, end)
    return ListTokenSource(out)


def without_gaps(words, gaps):
    """This is a list after all. What stands in brackets of its own stays as it is."""
    out, deep = [], 0
    for t in words:
        deep += (t.text in ("(", "[")) - (t.text in CLOSES)
        if deep or t.type not in gaps:
            out.append(t)
    return out
