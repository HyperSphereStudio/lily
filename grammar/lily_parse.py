"""Lily text -> syntax tree, and back. The grammar is Lily.g4; here its rules become the tree that compiler/core/parse.c makes too.

python3 lily_parse.py program.lil            the tree, and with one more word the program written out again
"""

import os, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "generated"))
try:
    from antlr4 import CommonTokenStream, InputStream
except ImportError:
    sys.exit("this needs ANTLR for Python: pip install antlr4-python3-runtime==4.13.2")
from antlr4.error.ErrorListener import ErrorListener
from layout import LilyError, fail, layout
from LilyLexer import LilyLexer
from LilyParser import LilyParser
from LilyVisitor import LilyVisitor


class Refuse(ErrorListener):
    def syntaxError(s, recognizer, symbol, line, column, msg, e):
        fail(line, msg)


# They end in a block, so none of them can stand where a type goes
WITH_BLOCK = ("if", "match", "for each", "for all", "parallel", "try", "with", "in_context", "trusted")


def typed(e):  # does a name with a type, (x: T), appear on this side?
    k = e[0]
    if k == "named":
        return True
    if k == "binary":
        return typed(e[2]) or typed(e[3])
    if k == "unary":
        return typed(e[2])
    return k in ("index", "field") and typed(e[1])


class Tree(LilyVisitor):
    """One method for each rule that makes something of its own. A rule with a single part is that part."""

    def visitChildren(s, n):
        assert n.getChildCount() == 1, type(n).__name__
        return s.visit(n.getChild(0))

    def visitTerminal(s, n):
        return n.getText()

    def visitErrorNode(s, n):
        fail(n.symbol.line, "this does not belong here")

    def all(s, xs):
        return [s.visit(x) for x in xs]

    def maybe(s, x):
        return s.visit(x) if x else None

    def marks(s, n):
        return [m.getText() for m in n.mark()]

    def wheres(s, n):
        return [c for w in n.where() for c in s.all(w.condition())]

    def body(s, n):
        return s.maybe(n.value() or n.block())

    # ---- statements
    def visitProgram(s, n):
        return ("program", s.all(n.statement()))

    def visitUse(s, n):
        return ("use", s.all(n.postfix()), ["public"] if n.getChild(0).getText() == "public" else [])

    def visitContext(s, n):
        first, *on = s.all(n.name())
        return ("context", first, [("name", x) for x in on], s.maybe(n.block()))

    def visitKindOfThing(s, n):
        head = s.visit(n.postfix())
        if head[0] in WITH_BLOCK:
            fail(n.start.line, "a name goes here, as in type Point:")
        return (n.kind.text, s.marks(n) + (['mutable'] if n.mutable else []), head, s.wheres(n), s.body(n))

    def visitLibrary(s, n):
        return ("library", s.marks(n), s.suffixes(("name", s.visit(n.name())), n), s.wheres(n), s.body(n))

    def visitWhile(s, n):
        return ("while", s.visit(n.expression()), s.visit(n.block()), s.wheres(n))

    def visitReturn(s, n):
        return ("return", s.maybe(n.expression()))

    def visitBreak(s, n):
        return ("break",)

    def visitContinue(s, n):
        return ("continue",)

    def visitTypedName(s, n):
        marks = s.marks(n) + (["var"] if n.changes else [])
        return ("declare", marks, s.visit(n.name()), s.visit(n.expression()), s.wheres(n), s.maybe(n.value()))

    def visitMeaning(s, n):
        line, marks, e = n.start.line, s.marks(n), s.visit(n.head())
        gives, wheres, body = s.maybe(n.expression()), s.wheres(n), s.body(n)
        says = gives or wheres or body
        if gives and gives[0] in WITH_BLOCK:
            fail(line, "after '->' stands a type")
        if says and e[0] == "compare" and len(e[1]) == 1 and any(map(typed, e[2])):
            if e[1][0] not in ("<", "=="):  # (a: Card) < (b: Card) = ... is short for extend before(a: Card, b: Card) = ...
                fail(line, f"tell me only what < and == mean; then {e[1][0]} follows by itself")
            return ("define", marks + ["extend"] * bool(body), ("call", ("name", "before" if e[1][0] == "<" else "same"), e[2]), gives, wheres, body)
        if (e[0] == "call" and (marks or says)) or typed(e):
            if e[0] == "binary" and e[1][0] == "." and e[1][1:2] not in ("", ".") and n.value():
                fail(line, "say only what the operator without the dot means")
            return ("define", marks, e, gives, wheres, body)
        if not says and not marks:
            return ("expr", e)
        if gives or wheres or n.block() or not n.value():
            part = n.expression() or (n.where() or [None])[0] or n.block()
            fail(part.start.line if part else line, "only a function can have this, and there is none here")
        return ("assign", marks, "=", e, body)

    def visitChange(s, n):
        return ("assign", [], n.change.text, s.visit(n.head()), s.visit(n.expression()))

    def visitCondition(s, n):
        return s.named(n) if n.name() else s.visit(n.expression())

    def named(s, n):
        return ("named", s.visit(n.name()), s.visit(n.expression()))

    def visitValue(s, n):
        return s.visit(n.expression())

    def visitBlock(s, n):
        return ("block", s.all(n.statement()))

    # ---- expressions
    def visitHead(s, n):
        if n.expression():
            params = s.visit(n.arguments()) if n.arguments() else [("name", s.visit(n.name()))]
            return ("lambda", params, s.visit(n.expression()))
        e = s.visit(n.pipe())
        for h in n.handler():
            e = ("try", e, [s.visit(h)], None)
        return e

    def visitHandler(s, n):
        if n.pipe():
            return (None, [], s.visit(n.pipe()))
        if n.block():
            return (s.maybe(n.pattern()), [], s.visit(n.block()))
        word = n.start.text
        return (None, [], ("block", [("return", s.maybe(n.expression())) if word == "return" else (word,)]))

    def visitPattern(s, n):
        if n.NAME():
            return ("name", n.getText())
        if n.expression():
            return s.named(n)
        e = ("name", s.visit(n.name()))
        for w in n.word():
            e = ("field", e, s.visit(w))
        return ("call", e, s.visit(n.arguments()))

    def visitExpression(s, n):
        e = s.visit(n.head())
        return ("arrow", e, s.visit(n.expression())) if n.expression() else e

    def chain(s, n):  # a op b op c, from the left
        e = s.visit(n.getChild(0))
        for i in range(1, n.getChildCount(), 2):
            e = ("binary", n.getChild(i).getText(), e, s.visit(n.getChild(i + 1)))
        return e

    visitPipe = visitLogic = visitSum = visitProduct = chain

    def visitComparison(s, n):
        if n.comparison():
            return ("not", s.visit(n.comparison()))
        xs = s.all(n.range_())
        return ("compare", [c.getText() for c in n.compare()], xs) if n.compare() else xs[0]

    def stepped(s, e, n):
        return ("binary", "by", e, s.visit(n.step().sum_())) if n.step() else e

    def visitRange(s, n):
        xs = s.all(n.sum_())
        return s.stepped(("binary", n.getChild(1).getText(), *xs), n) if len(xs) > 1 else xs[0]

    def visitUnary(s, n):
        if n.start.text == "any" and n.unary() and n.unary().start.text[0] in "0123456789\"":
            fail(n.start.line, "a function takes its values in parentheses, as in any(3)")
        return s.visit(n.power()) if n.power() else ("unary", n.start.text, s.visit(n.unary()))

    def visitPower(s, n):
        e = s.visit(n.quantity() or n.postfix())
        return ("binary", n.getChild(1).getText(), e, s.visit(n.unary())) if n.unary() else e

    def visitQuantity(s, n):
        if n.NAME() and n.NAME().symbol.line != n.start.line:
            fail(n.NAME().symbol.line, "a comma is missing")
        return ("quantity", n.start.text, ("name", n.NAME().getText()) if n.NAME() else s.visit(n.expression()))

    def suffixes(s, e, n):
        for x in n.suffix():
            k = type(x).__name__[:-7]
            if k in ("Call", "Each"):
                e = (k.lower(), e, s.visit(x.arguments()))
            elif k == "Index":
                e = ("index", e, s.all(x.place()))
            elif k == "Field":
                e = ("field", e, s.visit(x.word()))
            elif k == "SplicedField":
                e = ("splice_field", e, s.visit(x.name()))
            elif k == "Adjoint":
                e = ("call", ("name", "adjoint"), [e])
            else:
                e = ("maybe", e)
        return e

    def visitPostfix(s, n):
        return s.suffixes(s.visit(n.primary()), n)

    def visitArguments(s, n):
        return s.all(n.argument())

    def visitArgument(s, n):
        return s.named(n) if n.name() else ("operator", n.operator().getText()) if n.operator() else s.visit(n.expression())

    def visitPlace(s, n):
        if n.argument():
            return s.visit(n.argument())
        one, last = s.maybe(n.sum_()), ("name", "last")
        xs = [("num", "0"), one or last] if n.start is n.open_ else [one, last]
        return s.stepped(("binary", n.open_.text, *xs), n)

    def visitNumber(s, n):
        return ("num", n.getText())

    def visitText(s, n):
        return ("str", n.getText())

    def visitVariable(s, n):
        return ("name", n.getText())

    def visitParentheses(s, n):
        xs = s.visit(n.arguments())
        comma = n.arguments().getChildCount() > 1
        return xs[0] if len(xs) == 1 and not comma and xs[0][0] != "operator" else ("tuple", xs)

    def visitList(s, n):
        return ("list", s.visit(n.arguments()))

    # What a space joins lies side by side, in dimension 1, and what ';' or a new line joins lies below, in dimension 0
    def visitRow(s, n):
        xs = s.all(n.expression())
        return ("grid", "1", xs) if len(xs) > 1 else xs[0]

    def visitRows(s, n):
        xs = s.all(n.row())
        return ("grid", "0", xs) if n.getChildCount() > 1 else xs[0]

    def visitMatrix(s, n):
        return s.joined(s.all(n.rows()), [len(m.getText()) for m in n.FURTHER()])

    def joined(s, xs, by):  # the more ';' there are, the later they join: ';;' is dimension 1 again, and ';;;' is dimension 2
        if not by:
            return xs[0]
        most, out, start = max(by), [], 0
        for i in [i for i, b in enumerate(by) if b == most] + [len(xs)]:
            if start < len(xs):
                out.append(s.joined(xs[start : i + 1], by[start:i]))
            start = i + 1
        return ("grid", str(most - 1), out)

    def visitIf(s, n):
        blocks = s.all(n.block())
        arms = list(zip(s.all(n.expression()), blocks))
        return ("if", arms, blocks[-1] if len(blocks) > len(arms) else None)

    def visitMatch(s, n):
        return ("match", s.visit(n.expression()), s.all(n.arm()))

    def visitArm(s, n):
        return (s.maybe(n.expression()), s.wheres(n), s.visit(n.block()))

    def visitFor(s, n):
        e = ("for", s.visit(n.groups()), s.visit(n.block()), s.wheres(n))
        return ("parallel", e) if n.start.text == "parallel" else e

    def visitForAll(s, n):
        return ("for all", s.visit(n.groups()), ("block", [("expr", e) for e in s.all(n.expression())]), s.wheres(n))

    def visitGroups(s, n):
        return s.all(n.group())

    def visitGroup(s, n):
        return ([s.visit(n.target())] + [("name", x) for x in s.all(n.name())], s.maybe(n.expression()))

    def visitTarget(s, n):
        return ("name", s.visit(n.name())) if n.name() else ("tuple", s.visit(n.arguments()))

    def visitTry(s, n):
        first, arms, last, arm = None, [], None, None
        for c in n.getChildren():
            k = type(c).__name__
            if c.getText() == "catch" and k == "TerminalNodeImpl":
                arm = [None, []]
            elif c.getText() == "finally" and k == "TerminalNodeImpl":
                arm = None
            elif k == "ExpressionContext":
                arm[0] = s.visit(c)
            elif k == "WhereContext":
                arm[1] += s.all(c.condition())
            elif k == "BlockContext":
                b = s.visit(c)
                if first is None:
                    first = b
                elif arm:
                    arms.append((arm[0], arm[1], b))
                else:
                    last = b
        return ("try", first, arms, last)

    def visitWith(s, n):
        return ("with", list(zip(s.all(n.name()), s.all(n.expression()))), s.visit(n.block()))

    def visitInContext(s, n):
        return ("in_context", ("name", s.visit(n.name())), s.visit(n.block()))

    def visitContextFact(s, n):
        return ("field", ("name", "context"), s.visit(n.word()))

    def visitTrusted(s, n):
        return ("trusted", n.STRING().getText(), s.visit(n.block()))

    def visitQuote(s, n):
        return ("quote", s.visit(n.expression() or n.block()))

    def visitSplice(s, n):
        return ("splice", ("name", s.visit(n.name())) if n.name() else s.visit(n.expression()))

    def visitCompileTime(s, n):
        return ("compile_time", s.visit(n.postfix()))

    def visitRowField(s, n):
        return ("row_field", s.visit(n.word()))

    def visitLater(s, n):
        return ("const", "...")


def parse(src):
    sys.setrecursionlimit(max(sys.getrecursionlimit(), 20000))
    lexer = strict(LilyLexer(InputStream(src)))
    words = layout(lexer, LilyParser, src)
    return Tree().visit(strict(LilyParser(CommonTokenStream(words))).program())


def strict(reader):
    reader.removeErrorListeners()
    reader.addErrorListener(Refuse())
    return reader


class Printer:
    """Inside ( ) a block has one step, so that it goes on the same line."""

    def lines(s, xs, f, d, inl):
        if inl and len(xs) == 1:
            return ": " + f(xs[0], d, True)
        return ":\n" + "\n".join("    " * (d + 1) + f(x, d + 1, False) for x in xs)

    def block(s, b, d, inl):
        return s.lines(b[1], s.stmt, d, inl)

    def program(s, p):
        return "\n".join(s.stmt(x, 0, False) for x in p[1]) + "\n"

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
            return "public " * len(x[2]) + "use " + s.args(x[1], d)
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
                "each",
                "index",
                "field",
                "row_field",
                "list",
                "grid",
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
        if k == "grid":
            return "[" + s.w(x[2][0], d) + ";" * (int(x[1]) + 1) + "]" if len(x[2]) == 1 else "[" + (";" * (int(x[1]) + 1) + " ").join(s.w(y, d) for y in x[2]) + "]"
        if k == "call":
            return f"{s.w(x[1], d)}({s.args(x[2], d)})"
        if k == "each":
            return f"{s.w(x[1], d)}.({s.args(x[2], d)})"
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
            return h + " =>" + " " + s.e(x[2], d, True)
        if k in ("for", "for each", "for all"):
            return (
                k
                + " "
                + ", ".join(s.args(n, d) + (f" in {s.e(e, d, True)}" if e else "") for n, e in x[1])
                + s.where(x[3], d)
                + s.block(x[2], d, inl)
            )
        if k == "if":
            gap = "\n" + "    " * d if not inl else " "
            out = (gap + "else ").join("if " + s.e(c, d, True) + s.block(b, d, inl) for c, b in x[1])
            return out + (gap + "else" + s.block(x[2], d, inl) if x[2] else "")
        if k == "try" and x[1][0] == "block":
            gap = "\n" + "    " * d if not inl else " "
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


def show(tree):
    return Printer().program(tree)


if __name__ == "__main__":
    try:
        tree = parse(open(sys.argv[1], encoding="utf-8").read())
    except LilyError as e:
        sys.exit(f"{sys.argv[1]}: {e}")
    if len(sys.argv) > 2:
        print(show(tree), end="")
    else:
        import pprint

        pprint.pprint(tree, width=110)
