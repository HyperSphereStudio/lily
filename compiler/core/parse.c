/* Tokens -> syntax tree. One function per rule of the grammar, written by hand. */
#include "syntax.h"
#include <string.h>

typedef struct {
    Ly *ly;
    Tok *t;
    int n, i;
    const Node *bare;
    int place, top;
} P; /* bare: the last `a and b` written without parentheses. place, top: where the last place in xs[...] and the last whole expression began */
static Node *expr(P *), *expr_top(P *), *stmt(P *), *binary(P *, int), *unary(P *), *postfix(P *), *primary(P *),
    *block(P *), *arm(P *);

static Tok *cur(P *p) { return &p->t[p->i]; }
static Tok *ahead(P *p, int k) { return &p->t[p->i + k < p->n ? p->i + k : p->n - 1]; }
/* These are asked about a hundred times for every line. s is always written out, so the compiler makes one comparison of numbers of it. */
#define QUICK static inline __attribute__((always_inline))
QUICK bool is(const Tok *t, const char *s) {
    return t->n == (int)strlen(s) && (t->kind == K_OP || t->kind == K_WORD) && !memcmp(t->text, s, strlen(s));
}
QUICK bool at(P *p, const char *s) { return is(cur(p), s); }
QUICK bool take(P *p, const char *s) {
    if (!at(p, s)) return false;
    p->i++;
    return true;
}
/* Words that mean something only in one place, and are ordinary names everywhere else: all, any, each, with, trusted */
QUICK bool soft(P *p, const char *s) {
    return cur(p)->n == (int)strlen(s) && cur(p)->kind == K_NAME && !memcmp(cur(p)->text, s, strlen(s));
}
static bool take_kind(P *p, TokKind k) {
    if (cur(p)->kind != k) return false;
    p->i++;
    return true;
}
static bool after_block(P *p) { return p->i && p->t[p->i - 1].kind == K_DEDENT; } /* the next line is a new statement */
#define FAIL(p, ...) ly_fail((p)->ly, cur(p)->line, cur(p)->col, __VA_ARGS__)
/* f 3, as some languages write a call. Here it is always f(3) */
static void as_a_call(P *p) {
    const Tok *f = p->i ? &p->t[p->i - 1] : NULL;
    TokKind k = cur(p)->kind;
    if (f && f->kind == K_NAME && f->line == cur(p)->line && (k == K_NAME || k == K_NUM || k == K_STR))
        ly_fail(p->ly, f->line, f->col, "a function takes its values in parentheses, as in %s(%s)", f->text,
                cur(p)->text);
}
static void need(P *p, const char *s) {
    if (!at(p, s)) as_a_call(p);
    if (take(p, s)) return;
    if (p->i && cur(p)->line > p->t[p->i - 1].line && (!strcmp(s, ")") || !strcmp(s, "]")))
        FAIL(p, "I was hoping for a ',' or '%s' here, but found '%s'. Inside ( ) and [ ] a block has room for one step; a longer one goes before this line, with a name for its result",
             s, cur(p)->text);
    FAIL(p, "I was hoping for '%s' here, but found '%s'", s, cur(p)->text);
}
static Node *mk(P *p, const Tok *t, NodeKind k, int n, Node *a, Node *b, Node *c, Node *d) {
    switch (n) {
    case 0: return node_new(p->ly, k, t->line, t->col, 0);
    case 1: return node_new(p->ly, k, t->line, t->col, 1, a);
    case 2: return node_new(p->ly, k, t->line, t->col, 2, a, b);
    case 3: return node_new(p->ly, k, t->line, t->col, 3, a, b, c);
    default: return node_new(p->ly, k, t->line, t->col, 4, a, b, c, d);
    }
}
#define N0(k) mk(p, t, k, 0, 0, 0, 0, 0)
#define N1(k, a) mk(p, t, k, 1, a, 0, 0, 0)
#define N2(k, a, b) mk(p, t, k, 2, a, b, 0, 0)
#define N3(k, a, b, c) mk(p, t, k, 3, a, b, c, 0)
#define N4(k, a, b, c, d) mk(p, t, k, 4, a, b, c, d)
#define STR(s) node_str(p->ly, s, t->line, t->col)
static Node *name_str(P *p) {
    Tok *t = cur(p);
    if (t->kind != K_NAME) FAIL(p, "a name goes here, but I found '%s'", t->text);
    p->i++;
    return STR(t->text);
}
static Node *word_str(P *p) { /* after a dot, a reserved word is just a name */
    Tok *t = cur(p);
    if (t->kind != K_WORD) return name_str(p);
    p->i++;
    return STR(t->text);
}
static void enter(P *p) {
    if (++p->ly->depth > LILY_DEEPEST)
        FAIL(p, "this is nested deeper than I can follow; giving a part of it its own name will help");
}
static void leave(P *p) { p->ly->depth--; }

/* Words people bring from other languages, and what to write here instead. */
static const char *const habits[][2] = {{"def", "a function is just its name: name(x) = ... or name(x): ..."},
                                        {"fn", 0},
                                        {"func", 0},
                                        {"function", 0},
                                        {"fun", 0},
                                        {"elif", "try 'else if'"},
                                        {"elsif", 0},
                                        {"elseif", 0},
                                        {"let", "you can simply leave it out: x = 5, or var x = 5 if it will change"},
                                        {"const", 0},
                                        {"auto", 0},
                                        {"int", "the type comes after the name, as in x: Int = 5"},
                                        {"float", 0},
                                        {"double", 0},
                                        {"bool", 0},
                                        {"string", 0},
                                        {"char", 0},
                                        {"class", "use 'type' for the data, and let functions stand on their own"},
                                        {"struct", 0},
                                        {"enum", "try type Color = Red or Green or Blue"},
                                        {"interface", "the word here is 'concept'"},
                                        {"trait", 0},
                                        {"import", "the word here is 'use'"},
                                        {"include", 0},
                                        {"from", 0},
                                        {"throw", "a failure is simply given back: return NotFound(...)"},
                                        {"raise", 0},
                                        {"switch", "the word here is 'match'"},
                                        {"case", 0},
                                        {"foreach", "try for x in xs:"},
                                        {"repeat", "try for _ in 1..10:"},
                                        {"loop", "try while true:"},
                                        {"print", "try print(...)"},
                                        {"echo", 0},
                                        {"except", "the word here is 'catch'"},
                                        {"defer", "put 'finally' after a 'try' block"}};
static void habit(P *p) {
    if (!p->i || p->t[p->i - 1].kind != K_NAME) return;
    const Tok *t = &p->t[p->i - 1];
    const char *say = NULL;
    for (size_t k = 0; k < sizeof habits / sizeof *habits; k++) {
        if (habits[k][1]) say = habits[k][1];
        if (!strcmp(habits[k][0], t->text))
            ly_fail(p->ly, cur(p)->line, t->col, "'%s' is not how it goes here; %s", t->text, say);
    }
}
static void end(P *p) {
    if (take_kind(p, K_NL)) {
        while (take_kind(p, K_NL)) {}
        return;
    }
    if (after_block(p) || cur(p)->kind == K_DEDENT || cur(p)->kind == K_EOF) return;
    habit(p);
    if (at(p, "=")) FAIL(p, "one '=' gives a name its value, and there is one already; to compare, write '=='");
    as_a_call(p);
    FAIL(p, "this line seemed finished, but then I found '%s'", cur(p)->text);
}
/* One block: indented lines, or a single statement after ':' */
static Node *body(P *p, Node *(*item)(P *)) {
    Tok *t = cur(p);
    Node *out = N0(N_LIST);
    if (at(p, "=")) FAIL(p, "'=' gives a name its value; to compare, write '=='");
    if (!take(p, ":")) {
        habit(p);
        if (p->i && p->t[p->i - 1].kind == K_WORD) FAIL(p, "'%s' needs a ':' after it", p->t[p->i - 1].text);
        FAIL(p, "a block starts with ':', but I found '%s'", t->text);
    }
    if (cur(p)->kind != K_NL) {
        node_add(p->ly, out, item(p));
        return out;
    }
    p->i++;
    if (!take_kind(p, K_INDENT))
        ly_fail(p->ly, t->line, t->col,
                "the lines after ':' need to be indented, so I can tell they belong to it");
    while (!take_kind(p, K_DEDENT)) {
        node_add(p->ly, out, item(p));
        end(p);
    }
    return out;
}
static bool opens_at(P *p, int k) { return is(ahead(p, k), ":"); }
static Node *block(P *p) {
    Tok *t = cur(p);
    return N1(N_BLOCK, body(p, stmt));
}
static Node *value(P *p) { /* what follows '=' */
    if (!take_kind(p, K_NL)) return expr(p);
    if (!take_kind(p, K_INDENT)) FAIL(p, "what comes after '=' is missing; on a line of its own it needs to be indented");
    Node *e = expr(p);
    take_kind(p, K_NL);
    if (!take_kind(p, K_DEDENT))
        FAIL(p, "after '=' there is room for one expression. For several steps, use ':' instead");
    return e;
}
static Node *named(P *p) {
    Tok *t = cur(p);
    Node *n = name_str(p);
    p->i++;
    return N2(N_NAMED, n, expr(p));
}
static Node *where(P *p) {
    Tok *t = cur(p);
    Node *out = N0(N_LIST);
    while (take(p, "where")) do {
            bool n = cur(p)->kind == K_NAME && is(ahead(p, 1), ":") && ahead(p, 2)->kind != K_NL;
            node_add(p->ly, out, n ? named(p) : expr(p));
        } while (take(p, ","));
    return out;
}
/* An if, a loop and the like: they end in a block, so none of them can stand where a type goes */
static bool has_block(const Node *n) {
    switch (n->kind) {
    case N_IF: case N_MATCH: case N_FOR: case N_FOR_ALL: case N_PARALLEL: case N_TRY: case N_WITH: case N_ON: case N_TRUSTED: return true;
    default: return false;
    }
}
static bool typed(const Node *e) { /* does a typed slot, (x: T), appear on this side? */
    if (e->kind == N_NAMED) return true;
    if (e->kind == N_BINARY) return typed(e->kid[1]) || typed(e->kid[2]);
    if (e->kind == N_UNARY) return typed(e->kid[1]);
    if (e->kind == N_INDEX || e->kind == N_FIELD) return typed(e->kid[0]);
    return false;
}
static bool is_dotted(const char *s) { return s[0] == '.' && s[1] && s[1] != '.'; }
static Node *stmt_inner(P *p) {
    Tok *t = cur(p);
    Ly *ly = p->ly;
    if (t->kind == K_INDENT) FAIL(p, "this line is indented, but nothing above it opens a block");
    Node *marks = N0(N_LIST);
    while (at(p, "public") || at(p, "open") || at(p, "extend") || at(p, "proven")) {
        node_add(ly, marks, STR(cur(p)->text));
        p->i++;
    }
    if (take(p, "use")) { /* use linear, and in a context also: public use base */
        if (marks->n && (marks->n > 1 || !is_same(marks->kid[0]->text, "public"))) FAIL(p, "'%s' says nothing in front of 'use'", marks->kid[is_same(marks->kid[0]->text, "public")]->text);
        Node *l = N0(N_LIST);
        do node_add(ly, l, postfix(p));
        while (take(p, ","));
        return N2(N_USE, l, marks);
    }
    if (at(p, "context") && ahead(p, 1)->kind == K_NAME) { /* context gpu on chip: */
        if (marks->n) FAIL(p, "every context can be used by its name, so '%s' says nothing here", marks->kid[0]->text);
        p->i++;
        Node *name = name_str(p), *on = N0(N_LIST);
        if (soft(p, "on")) {
            p->i++;
            do node_add(ly, on, N1(N_NAME, name_str(p)));
            while (take(p, ","));
        }
        return N3(N_CONTEXT, name, on, at(p, ":") ? block(p) : NULL);
    }
    if (soft(p, "mutable") && is(ahead(p, 1), "type")) { /* mutable type Account: whoever has one sees its changes */
        node_add(ly, marks, STR("mutable"));
        p->i++;
    }
    const bool lib = soft(p, "library") && ahead(p, 1)->kind == K_NAME; /* library m: */
    NodeKind k = lib                ? N_LIBRARY
                 : at(p, "type")    ? N_TYPE
                 : at(p, "concept") ? N_CONCEPT
                 : at(p, "claim")   ? N_CLAIM
                                    : N_NONE;
    if (k != N_NONE) {
        p->i++;
        Node *head = postfix(p);
        if (has_block(head)) ly_fail(ly, head->line, head->col, "a name goes here, as in type Point:");
        Node *w = where(p);
        Node *b = take(p, "=") ? value(p) : at(p, ":") ? block(p) : NULL;
        return N4(k, marks, head, w, b);
    }
    if (take(p, "while")) {
        Node *c = expr(p), *w = where(p);
        Node *b = block(p);
        return N3(N_WHILE, c, b, w);
    }
    if (take(p, "return")) { /* alone also in f(x catch return) */
        const bool alone = cur(p)->kind == K_NL || at(p, ")") || at(p, "]") || at(p, ",");
        return N1(N_RETURN, alone ? NULL : expr(p));
    }
    if (take(p, "break")) return N0(N_BREAK);
    if (take(p, "continue")) return N0(N_CONTINUE);
    if (at(p, "var") && ahead(p, 1)->kind == K_NAME && is(ahead(p, 2), ":")) {
        node_add(ly, marks, STR("var"));
        p->i++;
        t = cur(p);
    }
    if (t == cur(p) ? t->kind == K_NAME && is(ahead(p, 1), ":")
                    : cur(p)->kind == K_NAME && is(ahead(p, 1), ":") && t->kind == K_NAME) {
        Node *n = name_str(p);
        p->i++;
        Node *ty = expr(p), *w = where(p), *v = take(p, "=") ? value(p) : NULL;
        return node_new(ly, N_DECLARE, t->line, t->col, 5, marks, n, ty, w, v);
    }
    Node *e = expr_top(p);
    bool order = e->kind == N_COMPARE && e->kid[0]->n == 1 && (typed(e->kid[1]->kid[0]) || typed(e->kid[1]->kid[1])) &&
                 (at(p, "->") || at(p, "where") || at(p, "=") || at(p, ":"));
    if (order) { /* (a: Card) < (b: Card) = ... is short for extend before(a: Card, b: Card) = ..., and == for same */
        bool first = !strcmp(e->kid[0]->kid[0]->text, "<");
        if (!first && strcmp(e->kid[0]->kid[0]->text, "=="))
            ly_fail(ly, t->line, t->col, "tell me only what < and == mean; then %s follows by itself",
                    e->kid[0]->kid[0]->text);
        e = N2(N_CALL, N1(N_NAME, STR(first ? "before" : "same")), e->kid[1]);
    }
    if ((e->kind == N_BINARY || e->kind == N_COMPARE) && typed(e) && at(p, "=") && is_dotted(e->kind == N_BINARY ? e->kid[0]->text : e->kid[0]->kid[0]->text))
        ly_fail(ly, t->line, t->col, "say only what the operator without the dot means; with the dot it then works for many values by itself");
    if ((e->kind == N_CALL || typed(e)) &&
        (marks->n || typed(e) || at(p, "->") || at(p, "where") || at(p, "=") || at(p, ":"))) {
        Node *ret = take(p, "->") ? expr(p) : NULL;
        if (ret && has_block(ret))
            ly_fail(ly, ret->line, ret->col, "after '->' stands a type, as in -> Int");
        Node *w = where(p);
        Node *b = take(p, "=") ? value(p) : at(p, ":") ? block(p) : NULL;
        if (order && b) node_add(ly, marks, STR("extend"));
        return node_new(ly, N_DEFINE, t->line, t->col, 5, marks, e, ret, w, b);
    }
    static const char *const sets[] = {"=", "+=", "-=", "*=", "/=", ".=", ".+=", ".-=", ".*=", "./="};
    for (int i = 0; i < 10; i++)
        if (take(p, sets[i])) return N4(N_ASSIGN, marks, STR(sets[i]), e, value(p));
    if (marks->n)
        ly_fail(ly, t->line, t->col, "'%s' goes in front of a definition, and I don't see one here",
                marks->kid[marks->n - 1]->text);
    return N1(N_EXPR, e);
}
static Node *stmt(P *p) {
    enter(p);
    Node *n = stmt_inner(p);
    leave(p);
    return n;
}

/* ---- expressions */
static Node *lambda(P *p, const Tok *t, Node *params) {
    return N2(N_LAMBDA, params, expr(p));
}
/* What follows 'catch' after a value: another value; return, break or continue; or a name (or pattern) and a block. */
static bool opens(P *p) { return at(p, ":"); }
static bool pattern(const Node *e) {
    return (e->kind == N_NAME && strcmp(e->kid[0]->text, "true") && strcmp(e->kid[0]->text, "false")) ||
           e->kind == N_CALL || e->kind == N_NAMED;
}
static Node *catches(P *p, const Tok *t, Node *e) {
    while (!after_block(p) && take(p, "catch")) {
        if (at(p, "return") || at(p, "break") || at(p, "continue")) {
            Node *b = N1(N_BLOCK, N1(N_LIST, stmt(p)));
            e = N3(N_TRY, e, N1(N_LIST, N3(N_PAIR, NULL, N0(N_LIST), b)), NULL);
            continue;
        }
        Node *h = opens(p) ? NULL : binary(p, 0), *b = !h || (pattern(h) && opens(p)) ? block(p) : NULL;
        Node *one = N3(N_PAIR, b ? h : NULL, N0(N_LIST), b ? b : h);
        e = N3(N_TRY, e, N1(N_LIST, one), NULL);
    }
    return e;
}
static Node *expr_top(P *p) { /* without '->', which ends the head of a definition */
    Tok *t = cur(p);
    p->top = p->i;
    if (t->kind == K_NAME && is(ahead(p, 1), "=>")) {
        Node *l = N1(N_LIST, N1(N_NAME, name_str(p)));
        p->i++;
        return lambda(p, t, l);
    }
    return catches(p, t, binary(p, 0));
}
static Node *expr(P *p) {
    enter(p);
    Tok *t = cur(p);
    Node *l = expr_top(p);
    if (l->kind != N_LAMBDA && take(p, "->")) l = N2(N_ARROW, l, expr(p));
    leave(p);
    return l;
}
static const char *operator_at(P *p, int level) { /* the levels are in lex.c, in ly_know_words */
    if (cur(p)->level != level + 1 || after_block(p)) return NULL;
    return p->t[p->i++].text;
}
static Node *binary(P *p, int level) {
    if (level == 7) return unary(p);
    Tok *t = cur(p);
    const char *o;
    if (level == 3) {
        if (take(p, "not")) {
            enter(p);
            Node *n = N1(N_NOT, binary(p, 3));
            leave(p);
            return n;
        }
        Node *first = binary(p, 4), *ops = NULL, *xs = NULL;
        while ((o = operator_at(p, 3))) { /* 0 <= x < 1 reads as in mathematics */
            if (!ops) {
                ops = N0(N_LIST);
                xs = N1(N_LIST, first);
            }
            node_add(p->ly, ops, STR(o));
            node_add(p->ly, xs, binary(p, 4));
        }
        return ops ? N2(N_COMPARE, ops, xs) : first;
    }
    const bool in_index = level == 4 && p->place == p->i;
    bool from_start = in_index && (at(p, "..") || at(p, "..<")); /* xs[..3] */
    Node *l = from_start ? N1(N_NUM, STR("0")) : binary(p, level + 1);
    bool mixed = level == 1 && l == p->bare && l->kind == N_BINARY;
    while ((o = operator_at(p, level))) {
        if ((*o == '+' || *o == '-') && !o[1] && at(p, o) &&
            (ahead(p, 1)->kind == K_NL || is(ahead(p, 1), ")") || is(ahead(p, 1), ":")))
            FAIL(p, "there is no '%s%s' in Lily; write %s= 1 on a line of its own", o, o, o);
        const Tok *w = &p->t[p->i - 1];
        bool to_end = in_index && !w->text[2] && (at(p, "]") || at(p, ",") || soft(p, "by")); /* xs[1..] */
        Node *r = to_end ? N1(N_NAME, STR("last")) : binary(p, level + 1);
        if (level == 1 && (mixed || (r == p->bare && r->kind == N_BINARY)))
            ly_fail(p->ly, w->line, w->col,
                    "'and' and 'or' together can be read two ways; parentheses will show which you mean");
        l = N3(N_BINARY, STR(o), l, r);
        if (level == 2) p->bare = l;
        if (level == 4 && soft(p, "by")) { /* 0..10 by 2. Only right after a range, so `by` stays free as a name */
            p->i++;
            l = N3(N_BINARY, STR("by"), l, binary(p, level + 1));
        }
        if (level == 4) break; /* 1..2..3 means nothing */
    }
    return l;
}
static Node *unary(P *p) {
    static const char *const marks[] = {"-", "try", "var"};
    Tok *t = cur(p);
    if (soft(p, "any") && ahead(p, 1)->kind == K_NAME) {
        p->i++;
        enter(p);
        Node *n = N2(N_UNARY, STR("any"), unary(p));
        leave(p);
        return n;
    }
    for (int i = 0; i < 3; i++)
        if (!(i == 1 && (is(ahead(p, 1), ":"))) && take(p, marks[i])) {
            enter(p);
            Node *n = N2(N_UNARY, STR(marks[i]), unary(p));
            leave(p);
            return n;
        }
    Node *l = postfix(p);
    const char *o = take(p, "^") ? "^" : take(p, ".^") ? ".^" : NULL;
    if (!o) return l;
    enter(p);
    Node *r = unary(p);
    leave(p);
    return N3(N_BINARY, STR(o), l, r);
}
static void argument(P *p, Node *out, const char *close) {
    static const char *const ops[] = {"+",  "-",  "*",  "/",  "%", "^",  ".+", ".-", ".*",
                                      "./", ".^", "==", "!=", "<", "<=", ">",  ">=", "and", "or", "not", "in"};
    Tok *t = cur(p);
    Node *a = NULL;
    if (at(p, "var") && ahead(p, 1)->kind == K_NAME && is(ahead(p, 2), ":"))
        FAIL(p, "almost: 'var' goes with the type, as in %s: var Int", ahead(p, 1)->text);
    if ((t->kind == K_OP || t->kind == K_WORD) && (is(ahead(p, 1), ",") || is(ahead(p, 1), close)))
        for (size_t i = 0; i < sizeof ops / sizeof *ops; i++)
            if (!a && at(p, ops[i])) a = N1(N_OPERATOR, STR(ops[i]));
    if (a) p->i++;
    else a = t->kind == K_NAME && is(ahead(p, 1), ":") ? named(p) : expr(p);
    node_add(p->ly, out, a);
}
static Node *args(P *p, const char *close) {
    Tok *t = cur(p);
    Node *out = N0(N_LIST);
    while (!take(p, close)) {
        argument(p, out, close);
        if (at(p, "for")) FAIL(p, "a loop comes first, and is the list by itself: for x in xs: x^2");
        if (!take(p, ",")) {
            need(p, close);
            break;
        }
    }
    return out;
}
static Node *places(P *p) { /* xs[1.., 0]: what stands in an index. Only here may a range have open ends */
    Tok *t = cur(p);
    Node *out = N0(N_LIST);
    while (!take(p, "]")) {
        p->place = p->i;
        if (at(p, "..") || at(p, "..<")) node_add(p->ly, out, binary(p, 4));
        else argument(p, out, "]");
        if (!take(p, ",")) {
            need(p, "]");
            break;
        }
    }
    return out;
}
static Node *postfix(P *p) {
    Tok *t = cur(p);
    Node *e = primary(p);
    if (t->kind == K_NUM && e->kind == N_QUANTITY) return e;
    while (!after_block(p)) {
        if (take(p, "(")) e = N2(N_CALL, e, args(p, ")"));
        else if (take(p, "[")) e = N2(N_INDEX, e, places(p));
        else if (at(p, ".") && (ahead(p, 1)->kind == K_NAME || ahead(p, 1)->kind == K_WORD || is(ahead(p, 1), "$"))) {
            p->i++;
            if (take(p, "$")) e = N2(N_SPLICE_FIELD, e, name_str(p));
            else e = N2(N_FIELD, e, word_str(p));
        } else if (at(p, ".") && is(ahead(p, 1), "(")) { /* f.(xs) */
            p->i += 2;
            e = N2(N_EACH, e, args(p, ")"));
        } else if (take(p, "?")) e = N1(N_MAYBE, e);
        else if (take(p, "'")) e = N2(N_CALL, N1(N_NAME, STR("adjoint")), N1(N_LIST, e)); /* a' */
        else break;
    }
    return e;
}
static Node *condition(P *p) {
    Tok *t = cur(p);
    return N1(N_EXPR, expr(p));
}
static Node *loop(P *p, const Tok *t, NodeKind k) {
    Node *groups = N0(N_LIST);
    Tok *c = cur(p);
    if (k == N_FOR && (c->kind == K_NUM || c->kind == K_NAME) && ahead(p, 1)->kind == K_NAME && !strcmp(ahead(p, 1)->text, "times"))
        FAIL(p, "to do something again and again, count: for _ in 1..%s:", c->text);
    do {
        Node *names = N0(N_LIST);
        node_add(p->ly, names, take(p, "(") ? N1(N_TUPLE, args(p, ")")) : N1(N_NAME, name_str(p)));
        while (at(p, ",") &&
               (is(ahead(p, 2), ",") || is(ahead(p, 2), "in") || is(ahead(p, 2), ":"))) {
            p->i++;
            node_add(p->ly, names, N1(N_NAME, name_str(p)));
        }
        node_add(p->ly, groups, N2(N_PAIR, names, take(p, "in") ? expr(p) : NULL));
        if (at(p, "if")) FAIL(p, "to go through some of them only, write for x in filter(x => x > 1, xs): ...");
    } while (take(p, ","));
    Node *w = where(p);
    if (k == N_FOR_ALL) { /* for all i in 0..<n: xs[i] > 0. A condition follows and no statement, so that a where after it is not taken for a part of it */
        const Tok *at_block = cur(p);
        Node *all = node_new(p->ly, N_BLOCK, at_block->line, at_block->col, 1, body(p, condition));
        return N3(k, groups, all, w);
    }
    return N3(k, groups, block(p), w);
}
static bool soft_word(P *p) {
    return soft(p, "by") || soft(p, "on") || soft(p, "any") || soft(p, "all") || soft(p, "with") || soft(p, "library") ||
           soft(p, "parallel") || soft(p, "trusted") || soft(p, "true") || soft(p, "false");
}
/* [1 2; 3 4;;; 5 6; 7 8]. What a space joins lies side by side, in dimension 1; a ';' or a new line goes on below, in dimension 0; and
   more of them count further dimensions: ';;' is 1 again, ';;;' is 2. The more ';', the later they join. */
enum { SPACE = 0 };
static Node *joined(P *p, const Tok *t, const Node *parts, const int *by, int from, int to, bool open) { /* by[i] stands behind part i */
    int most = -1;
    for (int i = from; i < to - !open; i++)
        if (by[i] > most) most = by[i];
    if (most < 0) return parts->kid[from];
    Node *all = N0(N_LIST);
    for (int i = from, start = from; i < to; i++)
        if (i == to - 1 || by[i] == most) {
            node_add(p->ly, all, joined(p, t, parts, by, start, i + 1, i == to - 1 && open && by[i] != most));
            start = i + 1;
        }
    return N2(N_GRID, STR(arena_fmt(p->ly->arena, "%d", most == SPACE ? 1 : most - 1)), all);
}
static Node *bracket(P *p, const Tok *t) {
    int k = p->i, deep = 0;
    bool grid = false;
    for (; deep >= 0 && p->t[k].kind != K_EOF; k++) { /* the lexer has seen that this is closed */
        const Tok *w = &p->t[k];
        if (!deep && (w->kind == K_GAP || w->kind == K_ROW || (w->kind == K_OP && *w->text == ';'))) {
            grid = true;
            break;
        }
        if (w->kind == K_OP && w->n == 1) deep += strchr("([", *w->text) ? 1 : strchr(")]", *w->text) ? -1 : 0;
    }
    if (!grid) return N1(N_ARRAY, args(p, "]"));
    Node *parts = N0(N_LIST);
    int *by = NULL, nby = 0, cby = 0;
    bool open = false;
    for (;;) {
        if (parts->n && at(p, "for")) FAIL(p, "a loop comes first, and is the list by itself: for x in xs: x^2");
        node_add(p->ly, parts, expr(p));
        const Tok *w = cur(p);
        open = false;
        if (take(p, "]")) break;
        if (w->kind != K_GAP && w->kind != K_ROW && !(w->kind == K_OP && *w->text == ';')) need(p, "]");
        p->i++;
        PUSH(p->ly->arena, by, nby, cby, w->kind == K_GAP ? SPACE : w->kind == K_ROW ? 1 : w->n);
        if (nby > 1 && w->n > 32) FAIL(p, "an array has at most 32 dimensions");
        open = true;
        if (w->kind == K_OP && take(p, "]")) break;
    }
    PUSH(p->ly->arena, by, nby, cby, -1);
    return joined(p, t, parts, by, 0, parts->n, open);
}
static Node *primary(P *p) {
    Tok *t = cur(p);
    if (t->kind == K_NUM) {
        p->i++;
        if (cur(p)->kind == K_NAME && cur(p)->line == t->line && !soft_word(p)) {
            if (is(ahead(p, 1), "(")) FAIL(p, "a '*' is missing between %s and %s(...)", t->text, cur(p)->text);
            return N2(N_QUANTITY, STR(t->text), N1(N_NAME, name_str(p)));
        }
        if (take(p, "[")) {
            Node *u = expr(p);
            need(p, "]");
            return N2(N_QUANTITY, STR(t->text), u);
        }
        return N1(N_NUM, STR(t->text));
    }
    if (t->kind == K_STR) {
        p->i++;
        return N1(N_TEXT, STR(t->text));
    }
    if (soft(p, "with") && ahead(p, 1)->kind == K_NAME && is(ahead(p, 2), "=")) {
        p->i++;
        Node *b = N0(N_LIST);
        do {
            Node *n = name_str(p);
            need(p, "=");
            node_add(p->ly, b, N2(N_PAIR, n, expr(p)));
        } while (take(p, ","));
        return N2(N_WITH, b, block(p));
    }
    if (at(p, "in") && is(ahead(p, 1), "context")) { /* in context gpu: ... Both are Lily's own words, so nothing else can look like it */
        p->i += 2;
        if (cur(p)->kind != K_NAME || !opens_at(p, 1)) FAIL(p, "say which context, and then what to do there, as in: in context gpu: blur(image)");
        Node *where_to = N1(N_NAME, name_str(p));
        return N2(N_ON, where_to, block(p));
    }
    if (take(p, "context")) {
        if (!at(p, "."))
            FAIL(p, "'context' is the place where this code is, so ask it something, as in context.name or context.system. To do "
                    "something in another one, write: in context gpu: ...");
        return N1(N_NAME, STR("context"));
    }
    if (soft(p, "parallel") && is(ahead(p, 1), "for")) { /* two words that cannot follow each other anywhere else */
        p->i += 2;
        return N1(N_PARALLEL, loop(p, t, N_FOR));
    }
    if (soft(p, "trusted") && ahead(p, 1)->kind == K_STR) {
        p->i++;
        Tok *r = cur(p);
        p->i++;
        return N2(N_TRUSTED, STR(r->text), block(p));
    }
    if (t->kind == K_NAME) return N1(N_NAME, name_str(p));
    if (take(p, "...")) return N1(N_CONST, STR("..."));
    if (take(p, ".")) return N1(N_ROW_FIELD, word_str(p));
    if (take(p, "@")) return N1(N_COMPILE_TIME, postfix(p));
    if (take(p, "$")) {
        if (take(p, "(")) {
            Node *e = expr(p);
            need(p, ")");
            return N1(N_SPLICE, e);
        }
        return N1(N_SPLICE, N1(N_NAME, name_str(p)));
    }
    if (take(p, "(")) {
        const bool top = p->top == p->i - 1;
        Node *xs = args(p, ")");
        p->bare = NULL;
        if (at(p, "=>") && !top) FAIL(p, "a function of its own goes in parentheses here, as in f((a, b) => a + b)");
        bool comma = is(&p->t[p->i - 2], ",");
        if (take(p, "=>")) return lambda(p, t, xs);
        return xs->n == 1 && !comma && xs->kid[0]->kind != N_OPERATOR ? xs->kid[0] : N1(N_TUPLE, xs);
    }
    if (take(p, "[")) return bracket(p, t);
    if (take(p, "for")) {
        bool named = ahead(p, 1)->kind == K_NAME || is(ahead(p, 1), "("), all = named && soft(p, "all");
        if (all) p->i++;
        return loop(p, t, all ? N_FOR_ALL : N_FOR);
    }
    if (take(p, "if")) {
        Node *arms = N0(N_LIST), *other = NULL, *c = expr(p);
        node_add(p->ly, arms, N2(N_PAIR, c, block(p)));
        for (;;) {
            if (cur(p)->kind == K_NL && is(ahead(p, 1), "else")) p->i++;
            if (!take(p, "else")) break;
            if (!take(p, "if")) {
                other = block(p);
                break;
            }
            c = expr(p);
            node_add(p->ly, arms, N2(N_PAIR, c, block(p)));
        }
        return N2(N_IF, arms, other);
    }
    if (take(p, "try")) {
        Node *b = block(p), *arms = N0(N_LIST), *last = NULL;
        for (;;) {
            if (cur(p)->kind == K_NL && (is(ahead(p, 1), "catch") || is(ahead(p, 1), "finally"))) p->i++;
            Tok *c = cur(p);
            if (take(p, "finally")) {
                last = block(p);
                break;
            }
            if (!take(p, "catch")) break;
            Node *e = opens(p) ? NULL : expr(p), *w = where(p);
            node_add(p->ly, arms, node_new(p->ly, N_PAIR, c->line, c->col, 3, e, w, block(p)));
        }
        return N3(N_TRY, b, arms, last);
    }
    if (take(p, "match")) {
        Node *e = expr(p);
        return N2(N_MATCH, e, body(p, arm));
    }
    if (take(p, "quote")) {
        if (take(p, "(")) {
            Node *e = expr(p);
            need(p, ")");
            return N1(N_QUOTE, e);
        }
        return N1(N_QUOTE, block(p));
    }
    if (t->kind == K_WORD)
        FAIL(p, "a value goes here, but '%s' is one of my own words; if it was meant as a name, please pick another",
             t->text);
    FAIL(p, "a value goes here, but I found '%s'", t->text);
}
static Node *arm(P *p) {
    Tok *t = cur(p);
    if (take(p, "else")) {
        Node *none = N0(N_LIST);
        return N3(N_PAIR, NULL, none, block(p));
    }
    Node *e = expr(p), *w = where(p);
    return N3(N_PAIR, e, w, block(p));
}
Node *ly_parse(Ly *ly, const char *src, size_t len) {
    P P0 = {.ly = ly}, *p = &P0;
    ly->scratch = arena_new();
    p->t = ly_lex(ly, src, len, 1, ly_is_brief(ly->file), &p->n);
    Tok *t = cur(p);
    Node *l = N0(N_LIST);
    while (take_kind(p, K_NL)) {}
    while (cur(p)->kind != K_EOF) {
        node_add(ly, l, stmt(p));
        end(p);
    }
    Node *all = N1(N_PROGRAM, l);
    arena_free(ly->scratch);
    ly->scratch = NULL;
    return all;
}
Node *ly_parse_expr(Ly *ly, const char *src, size_t len, int line,
                    int col) { /* col: where it begins in its line, so that a message can point there */
    P P0 = {.ly = ly}, *p = &P0;
    ly->scratch = arena_new();
    p->t = ly_lex(ly, src, len, line, false, &p->n);
    for (int i = 0; i < p->n; i++)
        if (p->t[i].line == line) p->t[i].col += col;
    Node *e = expr(p);
    take_kind(p, K_NL);
    if (cur(p)->kind != K_EOF) FAIL(p, "a single value goes here, but I found '%s'", cur(p)->text);
    arena_free(ly->scratch);
    ly->scratch = NULL;
    return e;
}
