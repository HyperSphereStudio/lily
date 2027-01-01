"""Lily grammar prototype (step 2): source text -> syntax tree, and back in either block style.
Throwaway code for testing the grammar, not the compiler's real front end."""

import re, sys

KEYWORDS = set("""type concept claim use where if else match for in while return break continue
public open extend proven var try catch finally and or not quote context""".split())
TOKEN = re.compile(
    r"""(?P<ws>[ \t]+)|(?P<comment>\#[^\n]*)|(?P<nl>\r?\n)|(?P<num>0x[0-9a-fA-F_]+|0b[01_]+|\d[\d_]*(\.\d+)?([eE][+-]?\d+)?)
|(?P<str>"(\\.|[^"\\\n])*")|(?P<name>[^\W\d]\w*)
|(?P<op>\.\.\.|\.\.<|\.\.|\|>|=>|->|==|!=|<=|>=|\+=|-=|\*=|/=|\.\*|\./|\.\+|\.-|\.\^|[-+*/%^<>=.,:;()\[\]{}@$?])""",
    re.X,
)
BINARY = [["|>"], ["or"], ["and"], ["COMPARE"], ["..", "..<"], ["+", "-", ".+", ".-"], ["*", "/", "%", ".*", "./"]]
COMPARE = ("==", "!=", "<", "<=", ">", ">=", "in")
MARKS = ("public", "open", "extend", "proven")
OPERATORS = {"+", "-", "*", "/", "%", "^", ".+", ".-", ".*", "./", ".^", *COMPARE[:-1]}


class LilyError(Exception):
    pass


class Tok:
    __slots__ = "kind val line in_brace".split()

    def __init__(s, kind, val, line, in_brace=False):
        s.kind, s.val, s.line, s.in_brace = kind, val, line, in_brace

    def __repr__(s):
        return f"{s.kind}:{s.val}"


def fail(line, msg):
    raise LilyError(f"line {line}: {msg}")


def text_end(s, i, deep):
    """Where the text that opens at i ends, or 0. Between { and } it may hold more text, as in "{join(xs, ", ")}"."""
    i += 1
    while i < len(s) and s[i] != "\n":
        if s[i] == "\\":
            if i + 1 >= len(s) or s[i + 1] == "\n":
                return 0
            i += 2
        elif s[i] == '"':
            return i + 1
        elif s[i] == "{":
            i = value_end(s, i, deep + 1)
            if not i:
                return 0
        else:
            i += 1
    return 0


def value_end(s, i, deep):
    if deep > 20:
        return 0
    i += 1
    while i < len(s) and s[i] != "\n":
        if s[i] == "}":
            return i + 1
        if s[i] in '"{':
            i = (text_end if s[i] == '"' else value_end)(s, i, deep + 1)
            if not i:
                return 0
        else:
            i += 1
    return 0


def lex(src):
    """Tokens with layout. Inside ( ) and [ ] newlines mean nothing. Inside { } they only separate
    statements. Elsewhere indentation gives INDENT and DEDENT."""
    out, levels, brackets, pos, line = [], [0], [], 0, 1
    fresh, col = True, 0
    closes = {")": "(", "]": "[", "}": "{"}
    while pos < len(src):
        e = text_end(src, pos, 0) if src[pos] == '"' else 0
        if e:
            kind, val, pos = "str", src[pos:e], e
        else:
            m = TOKEN.match(src, pos)
            if not m:
                fail(line, f"unexpected character {src[pos]!r}")
            kind, val, pos = m.lastgroup, m.group(), m.end()
        if kind == "ws":
            if fresh:
                if "\t" in val and not brackets:
                    fail(line, "indent with spaces, not tabs")
                col = len(val)
            continue
        if kind == "comment":
            continue
        if kind == "nl":
            line += 1
            fresh, col = True, 0
            continue
        inner = brackets[-1][0] if brackets else None
        if fresh and out and inner not in ("(", "["):
            joins = val in (".", "|>", "where", "or", "and") and (inner == "{" or col > levels[-1])
            if not joins:
                if out[-1].kind != "NL" and not (inner == "{" and out[-1].val == "{"):
                    out.append(Tok("NL", "newline", line, inner == "{"))
                if inner is None:
                    if col > levels[-1]:
                        levels.append(col)
                        out.append(Tok("INDENT", "indent", line))
                    while col < levels[-1]:
                        levels.pop()
                        out.append(Tok("DEDENT", "dedent", line))
                    if col != levels[-1]:
                        fail(line, "this indentation matches no open block")
        elif fresh and not out and col:
            fail(line, "the first line must not be indented")
        fresh = False
        if val in "([{" and kind == "op":
            brackets.append((val, line))
        elif val in closes and kind == "op":
            if not brackets:
                fail(line, f"'{val}' closes nothing")
            b, at = brackets.pop()
            if b != closes[val]:
                fail(line, f"'{val}' does not match '{b}' opened on line {at}")
        out.append(Tok("kw" if val in KEYWORDS and kind == "name" else kind, val, line, inner == "{"))
    if brackets:
        fail(brackets[-1][1], f"'{brackets[-1][0]}' is never closed")
    out.append(Tok("NL", "newline", line))
    out += [Tok("DEDENT", "dedent", line) for _ in levels[1:]]
    out.append(Tok("EOF", "end of file", line))
    return out


class Parser:
    def __init__(s, src):
        s.t, s.i, s.bare = lex(src), 0, None

    @property
    def tok(s):
        return s.t[s.i]

    def peek(s, n=1):
        return s.t[min(s.i + n, len(s.t) - 1)]

    def at(s, *vals):
        return s.tok.kind in ("op", "kw") and s.tok.val in vals

    def soft(s, v):
        return s.tok.kind == "name" and s.tok.val == v  # a word only in one place, and a name everywhere else

    def take(s, *vals):
        if s.at(*vals):
            s.i += 1
            return s.t[s.i - 1].val

    def kind(s, k):
        if s.tok.kind == k:
            s.i += 1
            return s.t[s.i - 1].val

    def need(s, val, why=""):
        if not s.take(val):
            fail(s.tok.line, f"expected '{val}'{why}, found {s.tok.val!r}")

    def name(s):
        v = s.kind("name")
        if v is None:
            fail(s.tok.line, f"expected a name, found {s.tok.val!r}")
        return v

    def done(s):
        return s.t[s.i - 1].kind == "DEDENT"  # an indented block has ended: the next line is a new statement

    def word(s):
        return s.kind("kw") or s.name()  # after a dot, a keyword is just a name

    # --- statements
    def program(s):
        out = []
        while s.kind("NL"):
            pass
        while s.tok.kind != "EOF":
            out.append(s.stmt())
            s.end()
        return ("program", out)

    def end(s):
        if s.kind("NL") or s.take(";"):
            while s.kind("NL") or s.take(";"):
                pass
            return
        if s.t[s.i - 1].kind == "DEDENT" or s.at("}") or s.tok.kind in ("DEDENT", "EOF"):
            return
        fail(s.tok.line, f"expected the end of the statement, found {s.tok.val!r}")

    def body(s, item):  # one block, whichever way it is written
        line, out = s.tok.line, []
        if s.take("{"):
            while s.kind("NL") or s.take(";"):
                pass
            while not s.take("}"):
                out.append(item())
                s.end()
            return out
        s.need(":", " or '{' to open a block")
        if s.tok.kind != "NL":
            return [item()]  # one statement on the same line
        braces = s.tok.in_brace
        s.i += 1
        if not s.kind("INDENT"):
            fail(
                line,
                (
                    "inside braces, a block of several lines needs braces too"
                    if braces
                    else "expected an indented block after ':'"
                ),
            )
        while not s.kind("DEDENT"):
            out.append(item())
            s.end()
        return out

    def block(s):
        return ("block", s.body(s.stmt))

    def value(s):  # what follows '='
        if not s.kind("NL"):
            return s.expr()
        deep = s.kind("INDENT")
        e = s.expr()
        if deep:
            s.kind("NL")
            if not s.kind("DEDENT"):
                fail(s.tok.line, "expected a single expression")
        return e

    def where(s):
        out = []
        while s.take("where"):
            while True:
                if s.tok.kind == "name" and s.peek().val == ":" and s.peek(2).kind != "NL":
                    n = s.name()
                    s.i += 1
                    out.append(("named", n, s.expr()))
                else:
                    out.append(s.expr())
                if not s.take(","):
                    break
        return out

    def stmt(s):
        t = s.tok
        if t.kind == "INDENT":
            fail(t.line, "unexpected indentation")
        if s.take("use"):
            out = [s.postfix()]
            while s.take(","):
                out.append(s.postfix())
            return ("use", out)
        marks = []
        while s.at(*MARKS):
            marks.append(s.take(*MARKS))
        if s.at("context") and s.peek().kind == "name" and not marks:  # context gpu on chip:
            s.i += 1
            n, on = s.name(), []
            if s.soft("on"):
                s.i += 1
                on.append(("name", s.name()))
                while s.take(","):
                    on.append(("name", s.name()))
            return ("context", n, on, s.block() if s.at(":", "{") else None)
        lib = s.soft("library") and s.peek().kind == "name"
        if lib or s.at("type", "concept", "claim"):
            k = s.tok.val
            s.i += 1
            head = s.postfix()
            w = s.where()
            b = s.value() if s.take("=") else s.block() if s.at(":", "{") else None
            return (k, marks, head, w, b)
        if s.take("while"):
            c = s.expr()
            w = s.where()
            return ("while", c, s.block(), w)
        if s.take("return"):
            return ("return", None if s.tok.kind == "NL" or s.at("}", ";") else s.expr())
        if s.at("break", "continue"):
            return (s.take("break", "continue"),)
        if s.at("var") and s.peek().kind == "name" and s.peek(2).val == ":":
            marks.append(s.take("var"))
            t = s.tok
        if t.kind == "name" and s.peek().kind == "op" and s.peek().val == ":":
            n = s.name()
            s.i += 1
            ty = s.expr()
            w = s.where()
            return ("declare", marks, n, ty, w, s.value() if s.take("=") else None)
        e = s.expr(arrow=False)
        order = e[0] == "compare" and len(e[1]) == 1 and any(map(typed, e[2])) and s.at("->", "where", "=", ":")
        if order:  # (a: Card) < (b: Card) = ... is short for extend before(a: Card, b: Card) = ...
            if e[1][0] not in ("<", "=="):
                fail(t.line, f"tell me only what < and == mean; then {e[1][0]} follows by itself")
            e = ("call", ("name", "before" if e[1][0] == "<" else "same"), e[2])
        if defines(e) and (marks or typed(e) or s.at("->", "where", "=", ":", "{")):
            ret = s.expr() if s.take("->") else None
            w = s.where()
            b = s.value() if s.take("=") else s.block() if s.at(":", "{") else None
            return ("define", marks + ["extend"] if order and b else marks, e, ret, w, b)
        op = s.take("=", "+=", "-=", "*=", "/=")
        if op:
            return ("assign", marks, op, e, s.value())
        if marks:
            fail(t.line, f"'{marks[-1]}' must be followed by a definition")
        return ("expr", e)

    # --- expressions
    def expr(s, arrow=True):
        if s.tok.kind == "name" and s.peek().val == "=>":
            n = s.name()
            s.i += 1
            return s.lam([("name", n)])
        l = s.binary(0)
        while not s.done() and s.take(
            "catch"
        ):  # value catch other   or   value catch return x   or   value catch e: steps
            if s.at("return", "break", "continue"):
                l = ("try", l, [(None, [], ("block", [s.stmt()]))], None)
                continue
            h = None if s.at(":", "{") else s.binary(0)
            if h is None or (
                s.at(":", "{") and (h[0] in ("call", "named") or (h[0] == "name" and h[1] not in ("true", "false")))
            ):
                l = ("try", l, [(h, [], s.block())], None)
            else:
                l = ("try", l, [(None, [], h)], None)
        return ("arrow", l, s.expr()) if arrow and s.take("->") else l

    def lam(s, ps):
        return ("lambda", ps, s.block() if s.at("{") else s.expr())

    def binary(s, lvl):
        if lvl == len(BINARY):
            return s.unary()
        if BINARY[lvl] == ["COMPARE"]:
            if s.take("not"):
                return ("not", s.binary(lvl))
            xs, ops = [s.binary(lvl + 1)], []
            while not s.done() and s.at(*COMPARE):
                ops.append(s.take(*COMPARE))
                xs.append(s.binary(lvl + 1))
            return ("compare", ops, xs) if ops else xs[0]  # 0 <= x < 1 reads as in mathematics
        rng = ".." in BINARY[lvl]
        opened = s.i and s.t[s.i - 1].val == "[" and s.t[s.i - 1].kind == "op"
        l = ("num", "0") if rng and opened and s.at("..", "..<") else s.binary(lvl + 1)
        mixed = l is s.bare
        while not s.done() and s.at(*BINARY[lvl]):
            line = s.tok.line
            o = s.take(*BINARY[lvl])
            if o in ("+", "-") and s.at(o) and (s.peek().kind == "NL" or s.peek().val in (")", ":")):
                fail(s.tok.line, f"'{o}{o}' has no meaning here")
            r = ("name", "last") if o == ".." and s.at("]", ",") else s.binary(lvl + 1)
            if o == "or" and (mixed or r is s.bare):
                fail(line, "'and' and 'or' together can be read two ways; add parentheses")
            l = ("binary", o, l, r)
            if o == "and":
                s.bare = l
            if rng and s.soft("by"):  # 0..10 by 2
                s.i += 1
                l = ("binary", "by", l, s.binary(lvl + 1))
                break
        return l

    def unary(s):
        if s.soft("any") and s.peek().kind == "name":
            s.i += 1
            return ("unary", "any", s.unary())
        for k in ("-", "try", "var"):
            if not (k == "try" and s.peek().val in (":", "{")) and s.take(k):
                return ("unary", k, s.unary())
        l = s.postfix()
        o = s.take("^", ".^")
        return ("binary", o, l, s.unary()) if o else l

    def postfix(s):
        e = s.primary()
        while True:
            if s.done():
                return e
            if s.take("("):
                e = ("call", e, s.args(")"))
            elif e[0] != "quantity" and s.take("["):
                e = ("index", e, s.args("]"))
            elif s.at(".") and (s.peek().kind in ("name", "kw") or s.peek().val == "$"):
                s.i += 1
                e = ("splice_field", e, s.name()) if s.take("$") else ("field", e, s.word())
            elif s.take("?"):
                e = ("maybe", e)
            else:
                return e

    def args(s, close):
        out = []
        while not s.take(close):
            if s.tok.kind == "op" and s.tok.val in OPERATORS and s.peek().val in (",", close):
                out.append(("operator", s.tok.val))
                s.i += 1
            elif s.tok.kind == "name" and s.peek().val == ":":
                n = s.name()
                s.i += 1
                out.append(("named", n, s.expr()))
            else:
                out.append(s.expr())
            if not s.take(","):
                s.need(close)
                break
        return out

    def loop(s, k):  # for / for each / for all
        groups = []
        while True:
            if s.take("("):
                names = [("tuple", s.args(")"))]
            else:
                names = [("name", s.name())]
            while s.at(",") and s.t[s.i + 2].val in (",", "in", ":", "{"):
                s.i += 1
                names.append(("name", s.name()))
            groups.append((names, s.expr() if s.take("in") else None))
            if not s.take(","):
                w = s.where()
                return (k, groups, s.block(), w)

    def primary(s):
        t = s.tok
        if t.kind == "num":
            s.i += 1
            if s.tok.kind == "name" and s.tok.line == t.line and not s.soft("by"):
                return ("quantity", t.val, ("name", s.name()))
            if s.take("["):
                u = s.expr()
                s.need("]")
                return ("quantity", t.val, u)
            return ("num", t.val)
        if t.kind == "str":
            s.i += 1
            return ("str", t.val)
        if s.soft("with") and s.peek().kind == "name" and s.peek(2).val == "=" and s.peek(2).kind == "op":
            s.i += 1
            b = []
            while True:
                n = s.name()
                s.need("=")
                b.append((n, s.expr()))
                if not s.take(","):
                    break
            return ("with", b, s.block())
        if s.at("in") and s.peek().val == "context":
            s.i += 2
            there = ("name", s.name())
            return ("in_context", there, s.block())
        if s.at("context") and s.peek().val == ".":
            s.i += 1
            return ("name", "context")
        if s.soft("parallel") and s.peek().val == "for":
            s.i += 2
            return ("parallel", s.loop("for"))
        if s.soft("trusted") and s.peek().kind == "str":
            s.i += 1
            r = s.kind("str")
            return ("trusted", r, s.block())
        if t.kind == "name":
            s.i += 1
            return ("name", t.val)
        if s.take("..."):
            return ("const", "...")
        if s.take("."):
            return ("row_field", s.word())
        if s.take("@"):
            return ("compile_time", s.postfix())
        if s.take("$"):
            if s.take("("):
                e = s.expr()
                s.need(")")
                return ("splice", e)
            return ("splice", ("name", s.name()))
        if s.take("("):
            xs = s.args(")")
            s.bare = None
            if s.take("=>"):
                return s.lam(xs)
            return xs[0] if len(xs) == 1 and s.t[s.i - 2].val != "," and xs[0][0] != "operator" else ("tuple", xs)
        if s.take("["):
            return ("list", s.args("]"))
        if s.take("for"):
            named = s.peek().kind == "name" or (s.peek().kind == "op" and s.peek().val == "(")
            every = named and s.soft("all")
            if every:
                s.i += 1
            return s.loop("for all" if every else "for")
        if s.take("if"):
            arms, other = [(s.expr(), s.block())], None
            while True:
                if s.tok.kind == "NL" and s.peek().val == "else":
                    s.i += 1
                if not s.take("else"):
                    break
                if s.take("if"):
                    arms.append((s.expr(), s.block()))
                else:
                    other = s.block()
                    break
            return ("if", arms, other)
        if s.take("try"):
            b, arms, last = s.block(), [], None
            while True:
                if s.tok.kind == "NL" and s.peek().val in ("catch", "finally"):
                    s.i += 1
                if s.take("finally"):
                    last = s.block()
                    break
                if not s.take("catch"):
                    break
                p = None if s.at(":", "{") else s.expr()
                arms.append((p, s.where(), s.block()))
            return ("try", b, arms, last)
        if s.take("match"):
            return ("match", s.expr(), s.body(s.arm))
        if s.take("quote"):
            if s.take("("):
                e = s.expr()
                s.need(")")
                return ("quote", e)
            return ("quote", s.block())
        if s.at("{"):
            fail(t.line, "braces only hold blocks; use [ ] for lists or name(...) for records")
        fail(t.line, f"expected a value, found {t.val!r}")

    def arm(s):
        if s.take("else"):
            return (None, [], s.block())
        p = s.expr()
        return (p, s.where(), s.block())


def typed(e):  # does a typed slot, (x: T), appear on this side?
    k = e[0]
    if k == "named":
        return True
    if k == "binary":
        return typed(e[2]) or typed(e[3])
    if k == "unary":
        return typed(e[2])
    if k in ("index", "field"):
        return typed(e[1])
    return False


def defines(e):
    return e[0] == "call" or typed(e)  # definitions look like uses


def parse(src):
    return Parser(src).program()


class Printer:
    """style 'indent' or 'braces'. Inside ( ) an indented block is impossible, so braces are used there."""

    def __init__(s, style):
        s.style = style

    def lines(s, xs, f, d, inl):
        i = s.style == "indent" and not inl
        body = "".join("    " * (d + 1) + f(x, d + 1, not i) + "\n" for x in xs)
        return ":\n" + body.rstrip("\n") if i else " {\n" + body + "    " * d + "}"

    def block(s, b, d, inl):
        return s.lines(b[1], s.stmt, d, inl)

    def program(s, p):
        return "\n".join(s.stmt(x, 0, s.style == "braces") for x in p[1]) + "\n"

    def args(s, xs, d):
        return ", ".join(s.e(x, d, True) for x in xs)

    def where(s, w, d):
        return " where " + s.args(w, d) if w else ""

    def rest(s, b, d, inl):
        return "" if b is None else s.block(b, d, inl) if b[0] == "block" else " = " + s.e(b, d, inl)

    def stmt(s, x, d, inl):
        k = x[0]
        m = (
            "".join(w + " " for w in x[1])
            if k in ("type", "concept", "claim", "library", "define", "declare", "assign")
            else ""
        )
        if k == "use":
            return "use " + s.args(x[1], d)
        if k == "context":
            return "context " + x[1] + (" on " + s.args(x[2], d) if x[2] else "") + s.rest(x[3], d, inl)
        if k in ("type", "concept", "claim", "library"):
            return m + k + " " + s.e(x[2], d, True) + s.where(x[3], d) + s.rest(x[4], d, inl)
        if k == "define":
            return (
                m
                + s.e(x[2], d, True)
                + ((" -> (%s)" if x[3][0] == "named" else " -> %s") % s.e(x[3], d, True) if x[3] else "")
                + s.where(x[4], d)
                + s.rest(x[5], d, inl)
            )
        if k == "while":
            return "while " + s.e(x[1], d, True) + s.where(x[3], d) + s.block(x[2], d, inl)
        if k == "return":
            return "return" + (" " + s.e(x[1], d, inl) if x[1] else "")
        if k in ("break", "continue"):
            return k
        if k == "declare":
            return f"{m}{x[2]}: {s.e(x[3], d, True)}" + s.where(x[4], d) + (f" = {s.e(x[5], d, inl)}" if x[5] else "")
        if k == "assign":
            return f"{m}{s.e(x[3], d, True)} {x[2]} {s.e(x[4], d, inl)}"
        return s.e(x[1], d, inl)

    def w(s, x, d):  # wrap compound operands
        t = s.e(x, d, True)
        return (
            t
            if x[0]
            in (
                "name",
                "num",
                "str",
                "const",
                "call",
                "index",
                "field",
                "row_field",
                "list",
                "tuple",
                "splice",
                "quantity",
            )
            else f"({t})"
        )

    def pattern(s, p, d):
        return f"({s.e(p, d, True)})" if p[0] == "named" else s.e(p, d, True)

    def arm(s, a, d, inl):
        return ("else" if a[0] is None else s.pattern(a[0], d)) + s.where(a[1], d) + s.block(a[2], d, inl)

    def e(s, x, d, inl):
        k = x[0]
        if k in ("name", "num", "str", "const", "operator"):
            return x[1]
        if k == "quantity":
            return f"{x[1]} {x[2][1]}" if x[2][0] == "name" else f"{x[1]} [{s.e(x[2], d, True)}]"
        if k == "row_field":
            return "." + x[1]
        if k == "named":
            return f"{x[1]}: {s.e(x[2], d, True)}"
        if k == "tuple":
            return f"({s.args(x[1], d)}" + (",)" if len(x[1]) == 1 and x[1][0][0] != "operator" else ")")
        if k == "list":
            return f"[{s.args(x[1], d)}]"
        if k == "call":
            return f"{s.w(x[1], d)}({s.args(x[2], d)})"
        if k == "index":
            return f"{s.w(x[1], d)}[{s.args(x[2], d)}]"
        if k == "field":
            return f"{s.w(x[1], d)}.{x[2]}"
        if k == "splice_field":
            return f"{s.w(x[1], d)}.${x[2]}"
        if k == "maybe":
            return s.w(x[1], d) + "?"
        if k == "compile_time":
            return "@" + s.w(x[1], d)
        if k == "splice":
            return "$" + x[1][1] if x[1][0] == "name" else f"$({s.e(x[1], d, True)})"
        if k == "binary":
            return f"{s.w(x[2], d)} {x[1]} {s.w(x[3], d)}"
        if k == "arrow":
            return f"{s.w(x[1], d)} -> {s.w(x[2], d)}"
        if k == "compare":
            return s.w(x[2][0], d) + "".join(f" {o} {s.w(v, d)}" for o, v in zip(x[1], x[2][1:]))
        if k == "unary":
            return f"{x[1]}{'' if x[1] == '-' else ' '}{s.w(x[2], d)}"
        if k == "not":
            return "not " + s.w(x[1], d)
        if k == "lambda":
            h = x[1][0][1] if len(x[1]) == 1 and x[1][0][0] == "name" else "(" + s.args(x[1], d) + ")"
            return h + " =>" + (s.block(x[2], d, True) if x[2][0] == "block" else " " + s.e(x[2], d, True))
        if k in ("for", "for each", "for all"):
            return (
                k
                + " "
                + ", ".join(s.args(n, d) + (f" in {s.e(e, d, True)}" if e else "") for n, e in x[1])
                + s.where(x[3], d)
                + s.block(x[2], d, inl)
            )
        if k == "if":
            gap = "\n" + "    " * d if s.style == "indent" and not inl else " "
            out = (gap + "else ").join("if " + s.e(c, d, True) + s.block(b, d, inl) for c, b in x[1])
            return out + (gap + "else" + s.block(x[2], d, inl) if x[2] else "")
        if k == "try" and x[1][0] == "block":
            gap = "\n" + "    " * d if s.style == "indent" and not inl else " "
            arms = "".join(
                gap + "catch" + (" " + s.pattern(p, d) if p else "") + s.where(w, d) + s.block(b, d, inl)
                for p, w, b in x[2]
            )
            return "try" + s.block(x[1], d, inl) + arms + (gap + "finally" + s.block(x[3], d, inl) if x[3] else "")
        if k == "try":
            p, _, h = x[2][0]
            return (
                f"({s.w(x[1], d)} catch"
                + (" " + s.e(p, d, True) if p else "")
                + (s.block(h, d, True) if h[0] == "block" else " " + s.w(h, d))
                + ")"
            )
        if k == "match":
            return "match " + s.e(x[1], d, True) + s.lines(x[2], s.arm, d, inl)
        if k == "with":
            return "with " + ", ".join(f"{n} = {s.e(v, d, True)}" for n, v in x[1]) + s.block(x[2], d, inl)
        if k == "parallel":
            return "parallel " + s.e(x[1], d, inl)
        if k == "in_context":
            return "in context " + s.e(x[1], d, True) + s.block(x[2], d, inl)
        if k == "trusted":
            return f"trusted {x[1]}" + s.block(x[2], d, inl)
        if k == "quote":
            return "quote" + s.block(x[1], d, inl) if x[1][0] == "block" else "quote(" + s.e(x[1], d, True) + ")"
        raise ValueError(k)


def show(tree, style):
    return Printer(style).program(tree)


if __name__ == "__main__":
    style = sys.argv[2] if len(sys.argv) > 2 else None
    try:
        tree = parse(open(sys.argv[1], encoding="utf-8").read())
    except LilyError as e:
        sys.exit(f"{sys.argv[1]}: {e}")
    if style:
        print(show(tree, style), end="")
    else:
        import pprint

        pprint.pprint(tree, width=110)
