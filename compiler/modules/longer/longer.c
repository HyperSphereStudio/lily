/* lily longer FILE: one step down the ladder in docs/ladder.md, for whoever reads a program of somebody further up. The opposite of
   modules/shorter, and like it, it changes nothing.

   Each rule unfolds ONE short form, so that what comes out is something the next step can unfold. `values` looks at the parts of a line,
   from the outside in; `statement` at a whole one. Where a rule is only right for lists, or has to write a type down, it asks Core, which
   knows every type; what has more than one type there, or none, stays as it is. tests/longer.py takes every step in a program, one after
   the other, and runs it after each of them.

   An answer is a line with: first line, last line, how many lines take their place, and why. Then come these lines. */
#include "../shorter/trees.h"
#include <stdarg.h>

typedef struct {
    Tips t;
    Program *p;
    const Node *def, *s;                                  /* the function and the statement we are in */
    const Node *inner;                                    /* in if x > 1: n += 1 the part after the colon, or NULL */
    int told;                                             /* the last line that has an answer already */
} Way;
#define FMT(...) arena_fmt(w->t.ly->arena, __VA_ARGS__)

/* ---- building */
static Node *node(Way *w, NodeKind k, const Node *at, int n, ...) {
    Node *r = node_new(w->t.ly, k, at->line, at->col, 0);
    va_list v;
    va_start(v, n);
    while (n--) node_add(w->t.ly, r, va_arg(v, Node *));
    va_end(v);
    return r;
}
static Node *str(Way *w, const Node *at, const char *s) { return node_str(w->t.ly, s, at->line, at->col); }
static Node *name_of(Way *w, const Node *at, const char *s) { return node(w, N_NAME, at, 1, str(w, at, s)); }
static Node *call(Way *w, const Node *at, const char *f, const Node *a, const Node *b) {
    return node(w, N_CALL, at, 2, name_of(w, at, f), b ? node(w, N_LIST, at, 2, a, b) : node(w, N_LIST, at, 1, a));
}
static Node *lambda(Way *w, const Node *at, const Node *x, const Node *body) { return node(w, N_LAMBDA, at, 2, node(w, N_LIST, at, 1, x), body); }
static Node *loop(Way *w, const Node *at, const Node *x, const Node *xs, const Node *each) { /* for x in xs: each */
    Node *group = node(w, N_PAIR, at, 2, node(w, N_LIST, at, 1, x), xs);
    return node(w, N_FOR, at, 3, node(w, N_LIST, at, 1, group), node(w, N_BLOCK, at, 1, node(w, N_LIST, at, 1, node(w, N_EXPR, at, 1, each))), node(w, N_LIST, at, 0));
}
static Node *with(Way *w, const Node *n, const Node *old, const Node *new) { /* the same tree with another part in one place */
    if (n == old) return (Node *)new;
    if (!n->n) return (Node *)n;
    Node *r = node_new(w->t.ly, n->kind, n->line, n->col, 0);
    r->text = n->text;
    for (int i = 0; i < n->n; i++) node_add(w->t.ly, r, n->kid[i] ? with(w, n->kid[i], old, new) : NULL);
    return r;
}
static Node *renamed(Way *w, const Node *n, const char *a, const char *b) {
    if (named(n, a)) return name_of(w, n, b);
    if (!n->n) return (Node *)n;
    Node *r = node_new(w->t.ly, n->kind, n->line, n->col, 0);
    r->text = n->text;
    for (int i = 0; i < n->n; i++) node_add(w->t.ly, r, renamed(w, n->kid[i], a, b));
    return r;
}

/* ---- names */
static bool free_name(const Way *w, const char *s) { return !uses(w->t.all, s) && !library_offering(s); }
static const char *fresh(Way *w, const char *s) { /* total, total2, total3 ... */
    const char *c = s;
    for (int i = 2; !free_name(w, c); i++) c = FMT("%s%d", s, i);
    return c;
}
static int given_to(const Node *n, const char *s, int *vars) { /* how often does this name get a value in there? */
    int k = 0;
    if (n->kind == N_DECLARE && is(n->kid[1]->text, s)) {
        k++;
        for (int i = 0; i < n->kid[0]->n; i++) *vars += is(n->kid[0]->kid[i]->text, "var");
    }
    if (n->kind == N_ASSIGN) {
        const Node *to = n->kid[2];
        const bool var = to->kind == N_UNARY;
        if (var) to = to->kid[1];
        if (named(to, s)) k++, *vars += var;
        if (to->kind == N_TUPLE) k += uses(to, s);
    }
    for (int i = 0; i < n->n; i++)
        if (n->kid[i]) k += given_to(n->kid[i], s, vars);
    return k;
}
static const Node *scope(const Way *w) { return w->def ? w->def : w->t.all; }
static bool around(const Node *n, const char *s, const Node *in) { /* is it the name of a loop that `in` stands in? */
    if (n == in) return false;
    if (n->kind == N_FOR && n->line <= in->line && last_line(n) >= in->line)
        for (int i = 0; i < n->kid[0]->n; i++)
            if (uses(n->kid[0]->kid[i]->kid[0], s)) return true;
    for (int i = 0; i < n->n; i++)
        if (n->kid[i] && n->kid[i]->kind != N_LAMBDA && around(n->kid[i], s, in)) return true;
    return false;
}
static bool taken(const Way *w, const char *s) { /* does it mean something where the statement stands? Then a loop can't have it */
    int vars = 0;
    return given_to(scope(w), s, &vars) || (w->def && uses(w->def->kid[1], s)) || around(scope(w), s, w->s);
}

static bool loop_name(const Way *w, const char *s) { return !uses(w->s, s) && !taken(w, s) && !library_offering(s); } /* only the loop or the => will know it */
static const char *each_of(Way *w, const Node *xs, const char *not) { /* of `rows` each is a `row`, and otherwise it is x, y, z ... */
    const char *s = name(xs) ? word(xs) : xs->kind == N_FIELD ? xs->kid[1]->text : "";
    const size_t n = strlen(s);
    if (n > 3 && s[n - 1] == 's' && s[n - 2] != 's') {
        const bool es = s[n - 2] == 'e' && (strchr("xs", s[n - 3]) || (n > 4 && s[n - 3] == 'h')), y = n > 4 && s[n - 2] == 'e' && s[n - 3] == 'i';
        const char *each = y ? FMT("%.*sy", (int)n - 3, s) : arena_text(w->t.ly->arena, s, n - 1 - es);
        if (strcmp(s + n - 3, "ves") && loop_name(w, each) && !is(each, not)) return each;
    }
    static const char *const few[] = {"x", "y", "z", "v", "u"};
    for (size_t i = 0; i < sizeof few / sizeof *few; i++)
        if (loop_name(w, few[i]) && !is(few[i], not)) return few[i];
    return fresh(w, not ? "other" : "each");
}
/* ---- types, from Core */
typedef struct { const char *s; const Type *type; bool many; } Seen;
static void see(Seen *e, const Value *v) {
    if (!v || !v->name) return;
    const size_t n = strlen(e->s);
    if (strncmp(v->name, e->s, n)) return;
    const char *rest = v->name + n; /* a second xs is xs_2 */
    if (*rest == '_' && rest[1]) rest += 1 + strspn(rest + 1, "0123456789");
    if (*rest) return;
    if (e->type && e->type != v->type) e->many = true;
    e->type = v->type;
}
static void see_block(Seen *e, const Block *b) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        see(e, x->out);
        see_block(e, x->yes);
        see_block(e, x->no);
        for (int j = 0; j < x->narm; j++) {
            if (x->bind) see(e, x->bind[j]);
            see_block(e, x->arm[j]);
        }
    }
}
static bool here(const Way *w, const Function *f) { /* is it the function we are in, with some set of types? */
    if (!w->def) return f == w->p->core.entry;
    const Node *head = w->def->kid[1];
    return !f->away && f->line == w->def->line && head->kind == N_CALL && name(head->kid[0]) && is(f->called, word(head->kid[0]));
}
static const Type *type_of(const Way *w, const char *s) { /* NULL if it has none, or more than one */
    Seen e = {.s = s};
    for (int i = 0; i < w->p->core.nfn; i++) {
        const Function *f = w->p->core.fn[i];
        if (!here(w, f)) continue;
        for (int j = 0; j < f->nparam; j++) see(&e, f->param[j].v);
        see_block(&e, f->body);
    }
    return e.many ? NULL : e.type;
}
static const Type *type_at(const Way *w, const Node *n) {
    if (name(n)) return type_of(w, word(n));
    if (n->kind != N_FIELD) return NULL;
    const Type *t = type_at(w, n->kid[0]);
    for (int i = 0; t && t->kind == T_STRUCT && i < t->nfield; i++)
        if (is(t->field[i], n->kid[1]->text)) return t->ftype[i];
    return NULL;
}
static bool a_list(const Type *t) { return t && t->kind == T_ARRAY && !is_text(t); }
static const Type *gives(const Way *w) { /* what the function we are in gives back */
    const Type *t = NULL;
    for (int i = 0; w->def && i < w->p->core.nfn; i++) {
        const Function *f = w->p->core.fn[i];
        if (!here(w, f)) continue;
        if (t && t != f->ret && (t->kind == T_NOTHING || t->kind == T_BOOL || f->ret->kind == T_NOTHING || f->ret->kind == T_BOOL)) return NULL;
        t = f->ret;
    }
    return t;
}

/* ---- what is what */
static bool has_dot(const char *s) { return s[0] == '.' && s[1] && s[1] != '.'; }
static bool dotted(const Node *n) {
    return n->kind == N_EACH || (n->kind == N_BINARY && has_dot(n->kid[0]->text)) || (n->kind == N_COMPARE && has_dot(n->kid[0]->kid[0]->text));
}
static bool one_of(const Node *f, const char *const *these) {
    for (; name(f) && *these; these++)
        if (is(word(f), *these)) return true;
    return false;
}
static const char *const ASKS[] = {"filter", "count", "some", "every", NULL}, *const LISTS[] = {"filter", "sort", "reverse", "accumulate", "cumsum", "map", NULL},
                  *const HARMLESS[] = {"filter", "count", "some", "every", "sum", "map", "sort", "length", "sqrt", "abs", "first", "last", "maximum", "minimum", "mean", "round", "Int", "Real", "Text", "fold", "accumulate", "cumsum", "reverse", "split", "lines", "enumerate", "zip", NULL},
                  *const PAIRWISE[] = {"fold", "accumulate", "sort", "order", "reduce", NULL};
static bool range(const Node *n) { return n->kind == N_BINARY && (!strncmp(n->kid[0]->text, "..", 2) || is(n->kid[0]->text, "by")); }
static bool each_loop(const Node *n, Loop *l) { /* for x in xs: one expression. Or for (x, y) in ... */
    if (n->kind != N_FOR || n->kid[0]->n != 1 || n->kid[2]->n) return false;
    const Node *g = n->kid[0]->kid[0], *x = g->kid[0]->kid[0];
    if (g->kid[0]->n != 1 || !(name(x) || x->kind == N_TUPLE) || g->kid[1]->kind == N_NONE) return false;
    *l = (Loop){x, g->kid[1], only(n->kid[1])};
    return l->what && l->what->kind == N_EXPR;
}
static bool simple_loop(const Node *n) {
    Loop l;
    return each_loop(n, &l);
}
static Node *no(Way *w, const Node *q) { return q->kind == N_NOT ? q->kid[0] : node(w, N_NOT, q, 1, q); }
static const Node *dotted_list(const Way *, const Node *);
static bool listy(const Way *w, const Node *n) { /* surely a list with one direction */
    if (n->kind == N_NAME || n->kind == N_FIELD) return a_list(type_at(w, n));
    if (n->kind == N_ARRAY) return n->kid[0]->n > 0;
    if (n->kind == N_FOR) return simple_loop(n);
    if (n->kind == N_INDEX) return n->kid[1]->n == 1 && listy(w, n->kid[0]) && (range(n->kid[1]->kid[0]) || dotted_list(w, n->kid[1]->kid[0]));
    if (n->kind == N_CALL && n->kid[1]->n && one_of(n->kid[0], LISTS)) {
        for (int i = 0; i < n->kid[1]->n; i++)
            if (n->kid[1]->kid[i]->kind != N_NAMED && listy(w, n->kid[1]->kid[i])) return true;
        return false;
    }
    return dotted_list(w, n) != NULL;
}
static bool atom(const Node *n) { return n->kind == N_NAME || n->kind == N_NUM || n->kind == N_CONST || n->kind == N_OPERATOR || (n->kind == N_TEXT && !strchr(word(n), '{')); }
static bool harmless(const Node *n) { /* can it be worked out earlier or later, and nobody would notice? */
    if ((n->kind == N_CALL || n->kind == N_EACH) && !one_of(n->kid[0], HARMLESS)) return false;
    if (n->kind == N_TEXT) return atom(n);
    if (n->kind == N_ASSIGN || n->kind == N_TRY || n->kind == N_ON || n->kind == N_BINARY) {
        if (n->kind != N_BINARY || is(n->kid[0]->text, "|>")) return false;
    }
    for (int i = 0; i < n->n; i++)
        if (n->kid[i] && !harmless(n->kid[i])) return false;
    return true;
}

/* ---- dots: xs .* 2 .+ ys is x * 2 + y for each of them */
typedef struct { const Node *list[2], *word[2], *unknown; int n; } Dots;
static bool parts(const Way *w, const Node *n, Dots *d) { /* finds its lists. False if something may be a grid, or more than two lists */
    if (n->kind == N_NAMED) n = n->kid[1];
    if (dotted(n)) {
        if (n->kind == N_EACH && (!name(n->kid[0]) || named(n->kid[0], "print"))) return false;
        const Node *xs = n->kind == N_BINARY ? n : n->kid[1];
        for (int i = n->kind == N_BINARY; i < xs->n; i++)
            if (!parts(w, xs->kid[i], d)) return false;
        return true;
    }
    if (n->kind == N_NUM || n->kind == N_CONST) return true;
    const Type *t = type_at(w, n);
    if (t && t->kind < T_WORDS) return true;
    if (!listy(w, n) && !range(n)) {
        if (!d->unknown && !atom(n)) d->unknown = n;
        return false;
    }
    for (int i = 0; i < d->n; i++)
        if (same(d->list[i], n)) return true;
    if (d->n == 2) return false;
    d->list[d->n++] = n;
    return true;
}
static const Node *dotted_list(const Way *w, const Node *n) {
    Dots d = {0};
    return dotted(n) && parts(w, n, &d) && d.n ? d.list[0] : NULL;
}
static Node *undotted(Way *w, const Node *n, const Dots *d) {
    if (n->kind == N_NAMED) return node(w, N_NAMED, n, 2, n->kid[0], undotted(w, n->kid[1], d));
    if (!dotted(n)) {
        for (int i = 0; i < d->n; i++)
            if (same(d->list[i], n)) return (Node *)d->word[i];
        return (Node *)n;
    }
    if (n->kind == N_BINARY) return node(w, N_BINARY, n, 3, str(w, n, n->kid[0]->text + 1), undotted(w, n->kid[1], d), undotted(w, n->kid[2], d));
    Node *xs = node(w, N_LIST, n, 0), *ops = node(w, N_LIST, n, 0);
    for (int i = 0; i < n->kid[1]->n; i++) node_add(w->t.ly, xs, undotted(w, n->kid[1]->kid[i], d));
    if (n->kind == N_EACH) return node(w, N_CALL, n, 2, n->kid[0], xs);
    for (int i = 0; i < n->kid[0]->n; i++) node_add(w->t.ly, ops, str(w, n, n->kid[0]->kid[i]->text + 1));
    return node(w, N_COMPARE, n, 2, ops, xs);
}
static bool dots(Way *w, const Node *n, Dots *d) { /* its lists, each with a name for what is in it */
    *d = (Dots){0};
    if (!dotted(n) || !parts(w, n, d) || !d->n) return false;
    for (int i = 0; i < d->n; i++) d->word[i] = name_of(w, n, each_of(w, d->list[i], i ? word(d->word[0]) : NULL));
    return d->n == 1 || (!range(d->list[0]) && !range(d->list[1]));
}

/* ---- saying it */
static const char *show(Way *w, const Node *n) { return n ? text(&w->t, n) : NULL; }
static void leftmost(const Node *n, int *line, int *col) {
    if (n->kind != N_LIST && n->kind != N_STR && (n->line < *line || (n->line == *line && n->col < *col))) *line = n->line, *col = n->col;
    for (int i = 0; i < n->n; i++)
        if (n->kid[i]) leftmost(n->kid[i], line, col);
}
static size_t remark(const char *s, size_t n) { /* where the # of a line stands, or its end */
    bool in = false;
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\\' && in) i++;
        else if (s[i] == '{' && in) { /* a value, perhaps with texts in it */
            const char *after = ly_value_end(s + i, s + n, 0);
            if (!after) return n;
            i = (size_t)(after - s) - 1;
        }
        else if (s[i] == '"') in = !in;
        else if (s[i] == '#' && !in) return i;
    }
    return n;
}
/* these lines instead of from .. to. They are told once: a line that has an answer gets no second one */
static bool tell(Way *w, int from, int to, const char *why, const char *lines) {
    if (from <= w->told || !lines) return false;
    int n = 1;
    for (const char *c = lines; *c; c++) n += *c == '\n';
    buf_fmt(w->t.out, "%d\t%d\t%d\t%s\n%s\n", from, to, n, why, lines);
    w->told = to;
    return true;
}
/* for x in xs: f(x) in two lines. What comes after the colon needs a line of its own before it can become several */
static bool apart(Way *w) {
    const Node *in = w->inner;
    if (!in || last_line(in) != in->line) return false;
    int line = in->line, col = in->col;
    leftmost(in, &line, &col);
    size_t n, start = 0, at = (size_t)col - 1;
    const char *c = line_at(&w->t, line, &n);
    while (start < n && c[start] == ' ') start++;
    while (at > start && c[at - 1] == '(') at--;
    if (at < start + 3 || at >= n || c[at - 1] != ' ' || c[at - 2] != ':') return false;
    const char *head = FMT("%.*s", (int)(at - 1 - start), c + start), *rest = FMT("%.*s", (int)(n - at), c + at);
    if ((strncmp(head, "for ", 4) && strncmp(head, "if ", 3) && strncmp(head, "while ", 6) && strncmp(head, "else", 4)) || strstr(rest, " else:") || strstr(rest, " else if ")) return false;
    return tell(w, line, line, "what comes after the colon can have a line of its own", FMT("%*s%s\n%*s    %s", (int)start, "", head, (int)start, "", rest));
}
/* other lines instead of the whole statement. They come without indentation, and with a remark that stood after it */
static bool instead(Way *w, const char *why, const char *lines) {
    const Node *s = w->s;
    const int to = last_line(s);
    if (!lines) return false;
    int line = s->line, col = s->col;
    leftmost(s, &line, &col);
    size_t n, in = 0, hash;
    const char *c = line_at(&w->t, s->line, &n);
    while (in < n && c[in] == ' ') in++;
    size_t start = (size_t)col - 1;
    while (start > in && (c[start - 1] == '(' || c[start - 1] == ' ') && s->kind == N_EXPR) start--;
    hash = remark(c, n);
    if (line != s->line || memchr(c, '\t', n) || start > n) return false;
    if (start > in && (to > s->line || strchr(lines, '\n'))) return apart(w); /* something stands before it, as in if x > 1: n += 1 */
    for (int i = s->line + 1; i <= to; i++) {
        size_t k;
        const char *l = line_at(&w->t, i, &k);
        if (remark(l, k) < k) return false;
    }
    Buf b = {0};
    buf_add(&b, c, start);
    for (const char *l = lines; *l; l++) {
        if (*l == '\n' && hash < n) {
            buf_fmt(&b, "  %.*s", (int)(n - hash), c + hash);
            hash = n;
        }
        buf_add(&b, l, 1);
        if (*l == '\n') buf_fmt(&b, "%*s", (int)in, "");
    }
    if (hash < n) buf_fmt(&b, "  %.*s", (int)(n - hash), c + hash);
    const char *all = arena_text(w->t.ly->arena, b.data, b.len);
    buf_free(&b);
    return tell(w, s->line, to, why, all);
}
static const char *whole(Way *w, const Node *s) { /* a statement of one line, from its tree */
    const char *a, *b;
    switch (s->kind) {
    case N_EXPR: return show(w, s->kid[0]);
    case N_RETURN: return (b = show(w, s->kid[0])) ? FMT("return %s", b) : NULL;
    case N_ASSIGN: return (a = show(w, s->kid[2])) && (b = show(w, s->kid[3])) && !s->kid[0]->n ? FMT("%s %s %s", a, s->kid[1]->text, b) : NULL;
    default: return NULL;
    }
}
/* another part in the place of n. before: a line that comes first */
static bool swap(Way *w, const Node *n, const Node *new, const Node *above, const char *before, const char *why) {
    const bool bare = above->kind == N_LIST || above->kind == N_ASSIGN || above->kind == N_RETURN || above->kind == N_EXPR || above->kind == N_DECLARE || above->kind == N_NAMED || above->kind == N_DEFINE;
    const char *was = show(w, n), *is_now = show(w, new);
    if (!is_now) return false;
    if (!bare && !atom(new) && new->kind != N_CALL && new->kind != N_INDEX && new->kind != N_FIELD) is_now = FMT("(%s)", is_now);
    if (before && w->inner) return apart(w);
    int line = n->line, col = n->col;
    leftmost(n, &line, &col);
    size_t wide, in = 0;
    const char *c = line_at(&w->t, line, &wide);
    while (in < wide && c[in] == ' ') in++;
    if (was && last_line(n) == line && !memchr(c, '\t', wide) && (!before || line == w->s->line)) {
        const size_t k = strlen(was);
        for (size_t at = (size_t)col; at-- > in && at + 2 > (size_t)col;) { /* the ( of (a, b) => a stands before its first name */
            if (at + k > wide || strncmp(c + at, was, k) || (at + k < wide && (part_of_name(c[at + k]) || c[at + k] == '(' || c[at + k] == '['))) continue;
            return tell(w, line, line, why, FMT("%s%s%.*s%s%.*s", before ? FMT("%.*s%s\n", (int)in, c, before) : "", "", (int)at, c, is_now, (int)(wide - at - k), c + at + k));
        }
    }
    const char *all = whole(w, with(w, w->s, n, new)); /* written in another way than I would: then the whole line is new */
    return all && instead(w, why, before ? FMT("%s\n%s", before, all) : all);
}

/* ---- parts of a line */
static const Node *piped(Way *w, const Node *n) { /* a |> f |> g(b): g(f(a), b) */
    if (n->kind != N_BINARY || !is(n->kid[0]->text, "|>")) return n;
    const Node *a = piped(w, n->kid[1]), *f = n->kid[2];
    Node *args = node(w, N_LIST, n, 1, a);
    if (f->kind == N_CALL) {
        for (int i = 0; i < f->kid[1]->n; i++) node_add(w->t.ly, args, f->kid[1]->kid[i]);
        f = f->kid[0];
    }
    return node(w, N_CALL, n, 2, f, args);
}
static bool value(Way *w, const Node *n, const Node *above) {
    if (n->kind == N_BINARY && is(n->kid[0]->text, "|>")) return swap(w, n, piped(w, n), above, NULL, "what stands before |> is the first thing that the function gets");
    if (n->kind == N_ROW_FIELD) {
        const Node *x = name_of(w, n, each_of(w, n, NULL));
        return swap(w, n, lambda(w, n, x, node(w, N_FIELD, n, 2, x, str(w, n, word(n)))), above, NULL, "a dot and a field is a function: it asks for that field");
    }
    Dots d;
    if (n->kind == N_CALL) {
        const Node *f = n->kid[0], *args = n->kid[1], *a = args->n ? args->kid[0] : NULL, *b = args->n == 2 ? args->kid[1] : NULL;
        if (a && a->kind == N_OPERATOR && one_of(f, PAIRWISE) && strlen(word(a)) == 1 && strchr("+-*/%^", *word(a))) {
            const Node *x = name_of(w, a, each_of(w, a, NULL)), *y = name_of(w, a, each_of(w, a, word(x)));
            return swap(w, a, node(w, N_LAMBDA, a, 2, node(w, N_LIST, a, 2, x, y), node(w, N_BINARY, a, 3, str(w, a, word(a)), x, y)), args, NULL, "an operator is a function of two things");
        }
        if (args->n == 1 && one_of(f, ASKS + 1) && dots(w, a, &d) && d.n == 1)
            return swap(w, n, call(w, n, word(f), lambda(w, n, d.word[0], undotted(w, a, &d)), d.list[0]), above, NULL, "the dots ask each of them; here the question stands by itself, and => says for what");
        if (b && one_of(f, ASKS) && name(a) && listy(w, b)) {
            const Node *x = name_of(w, a, each_of(w, b, NULL));
            return swap(w, a, lambda(w, a, x, call(w, a, word(a), x, NULL)), args, NULL, "the name of a function stands for: give it each of them");
        }
        if (b && named(f, "map") && listy(w, b)) {
            if (a->kind == N_LAMBDA && a->kid[0]->n == 1 && name(a->kid[0]->kid[0])) return swap(w, n, loop(w, n, a->kid[0]->kid[0], b, a->kid[1]), above, NULL, "map is a loop that keeps what each pass gives");
            const Node *x = name_of(w, a, each_of(w, b, NULL));
            if (name(a)) return swap(w, n, loop(w, n, x, b, call(w, a, word(a), x, NULL)), above, NULL, "map is a loop that keeps what each pass gives");
        }
    }
    if (n->kind == N_INDEX && name(n->kid[0]) && n->kid[1]->n == 1 && listy(w, n->kid[0]) && dots(w, n->kid[1]->kid[0], &d) && d.n == 1 && same(d.list[0], n->kid[0]))
        return swap(w, n, call(w, n, "filter", lambda(w, n, d.word[0], undotted(w, n->kid[1]->kid[0], &d)), n->kid[0]), above, NULL, "a list of answers keeps the places where the answer is yes");
    if (dotted(n) && dots(w, n, &d)) {
        Node *all = loop(w, n, d.n == 1 ? d.word[0] : node(w, N_TUPLE, n, 1, node(w, N_LIST, n, 2, d.word[0], d.word[1])), d.n == 1 ? d.list[0] : call(w, n, "zip", d.list[0], d.list[1]), undotted(w, n, &d));
        return swap(w, n, all, above, NULL, d.n == 1 ? "a dot means: for each of them" : "a dot means: for each of them, and zip takes one from each list");
    }
    return false;
}

/* ---- something inside a line gets a line and a name of its own */
static const char *calls_it(const Node *n) { /* what a name for it could be, or NULL: then it has no step of its own */
    if (simple_loop(n)) return "made";
    if (n->kind != N_CALL || !name(n->kid[0])) return NULL;
    const char *f = word(n->kid[0]);
    const Node *a = n->kid[1]->n ? n->kid[1]->kid[0] : NULL;
    if (is(f, "sum") && n->kid[1]->n == 1) return "total";
    if (n->kid[1]->n != 2 || a->kind != N_LAMBDA) return NULL;
    return is(f, "filter") ? "kept" : is(f, "count") ? "number" : is(f, "some") ? "found" : is(f, "every") ? "good" : NULL;
}
static const Node *seek(Way *w, const Node *n, const Node *above, const Node **over, bool top) { /* the first one that is worked out once, and before anything that matters */
    if (!top && calls_it(n) && (n->kind == N_FOR || listy(w, n->kid[1]->kid[n->kid[1]->n - 1]))) return *over = above, n;
    const Node *xs;
    int i = 0;
    Dots d = {0};
    if (dotted(n) && !parts(w, n, &d) && d.unknown && d.unknown->kind == N_CALL && !calls_it(d.unknown) && harmless(n)) {
        for (const Node *in = n; in; in = xs) { /* who has it? */
            xs = NULL;
            const Node *kids = in->kind == N_BINARY ? in : in->kid[1];
            for (int k = in->kind == N_BINARY; k < kids->n; k++) {
                if (kids->kid[k] == d.unknown) return *over = kids, d.unknown;
                if (dotted(kids->kid[k]) && uses(kids->kid[k], word(d.unknown->kid[0]))) xs = kids->kid[k];
            }
        }
    }
    switch (n->kind) {
    case N_CALL:
        if (!name(n->kid[0])) return NULL;
        /* fall through */
    case N_EACH:
    case N_COMPARE:
        xs = n->kid[1];
        if (n->kind == N_COMPARE && xs->n != 2) return NULL;
        break;
    case N_ARRAY:
    case N_TUPLE: xs = n->kid[0]; break;
    case N_BINARY:
        if (is(n->kid[0]->text, "and") || is(n->kid[0]->text, "or") || is(n->kid[0]->text, "|>")) return NULL;
        /* fall through */
    case N_UNARY: xs = n, i = 1; break;
    case N_NOT: xs = n; break;
    case N_INDEX: {
        const Node *first = seek(w, n->kid[0], n, over, false);
        return first || !atom(n->kid[0]) || n->kid[1]->n != 1 ? first : seek(w, n->kid[1]->kid[0], n->kid[1], over, false);
    }
    case N_FIELD: return seek(w, n->kid[0], n, over, false);
    default: return NULL;
    }
    for (const int from = i; i < xs->n; i++) {
        const Node *k = xs->kid[i], *in = xs;
        if (k->kind == N_NAMED) in = k, k = k->kid[1];
        const Node *found = seek(w, k, in, over, false);
        if (found) {
            bool fine = true, all = harmless(found);
            for (int j = from; j < i; j++) fine &= atom(xs->kid[j]) || (all && harmless(xs->kid[j]));
            return fine ? found : NULL;
        }
    }
    return NULL;
}
static bool hoist(Way *w, const Node *n, const Node *above, bool top) {
    const Node *over = NULL, *found = seek(w, n, above, &over, top);
    if (!found) return false;
    const char *s = calls_it(found), *v = show(w, found);
    if (!v) return false;
    s = fresh(w, s ? s : FMT("the%s", word(found->kid[0])));
    return swap(w, found, name_of(w, found, s), over, FMT("%s = %s", s, v), "a step inside a line can have a line and a name of its own");
}

/* ---- whole statements */
/* `name = V`: what stands before the loop, and what each pass does */
static bool opened(Way *w, const char *s, bool var, const Node *type, const Node *v) {
    int vars = 0;
    const int times = given_to(scope(w), s, &vars);
    const bool again = !var && times > 1;
    if (uses(v, s) || (again && vars != 1)) return false;
    if (!w->def) /* a function that uses it would no longer find it there */
        for (int i = 0; i < w->t.all->kid[0]->n; i++)
            if (w->t.all->kid[0]->kid[i]->kind == N_DEFINE && uses(w->t.all->kid[0]->kid[i], s)) return false;
    const Type *t = type_of(w, s);
    if (!t) return false;
    Buf b = {0};
    type_say(&b, t);
    const char *kind = type && type->kind != N_NONE ? show(w, type) : arena_text(w->t.ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    if (!kind) return false;
    const char *f = v->kind == N_CALL && name(v->kid[0]) ? word(v->kid[0]) : "";
    const Node *args = v->kind == N_CALL ? v->kid[1] : NULL, *q = args && args->n == 2 ? args->kid[0] : NULL;
    const Node *x = NULL, *xs = NULL, *each = NULL;
    Loop l;
    if (q && q->kind == N_LAMBDA && q->kid[0]->n == 1 && name(q->kid[0]->kid[0]) && one_of(v->kid[0], ASKS) && listy(w, args->kid[1])) x = q->kid[0]->kid[0], xs = args->kid[1], each = q->kid[1];
    else if (is(f, "sum") && args->n == 1 && simple_loop(args->kid[0])) each_loop(args->kid[0], &l), x = l.x, xs = l.xs, each = l.what->kid[0];
    else if (is(f, "sum") && args->n == 1 && listy(w, args->kid[0])) x = each = name_of(w, v, each_of(w, args->kid[0], NULL)), xs = args->kid[0];
    else if (simple_loop(v) && a_list(t)) each_loop(v, &l), x = l.x, xs = l.xs, each = l.what->kid[0];
    else return false;
    if (name(x) && !named(x, "_") && taken(w, word(x))) {
        const char *other = each_of(w, xs, NULL);
        each = renamed(w, each, word(x), other);
        x = name_of(w, x, other);
    }
    const char *head = show(w, xs), *e = show(w, each), *is_x = show(w, x), *not = show(w, no(w, each));
    if (!head || !e || !is_x || !not || uses(each, s) || uses(xs, s)) return false;
    head = FMT("for %s in %s:", is_x, head);
    if (is(f, "sum")) {
        if (t->kind > T_F64) return false;
        const char *zero = t->kind >= T_F32 ? "0.0" : "0", *start = FMT("%s = %s", s, zero);
        if (!again) start = type || !(t == ly_int || (int)t->kind == ly_target->real) ? FMT("var %s: %s = %s", s, kind, zero) : FMT("var %s", start);
        return instead(w, "sum starts with nothing and adds one after the other", FMT("%s\n%s\n    %s += %s", start, head, s, e));
    }
    if (is(f, "count")) return instead(w, "count asks each of them, and adds 1 for every yes", FMT("%s%s = 0\n%s\n    if %s: %s += 1", again ? "" : "var ", s, head, e, s));
    if (is(f, "some")) return instead(w, "some asks one after the other, and stops at the first yes", FMT("%s%s = false\n%s\n    if %s:\n        %s = true\n        break", again ? "" : "var ", s, head, e, s));
    if (is(f, "every")) return instead(w, "every asks one after the other, and stops at the first no", FMT("%s%s = true\n%s\n    if %s:\n        %s = false\n        break", again ? "" : "var ", s, head, not, s));
    const char *empty = again ? FMT("%s = []", s) : FMT("%s%s: %s = []", var ? "var " : "", s, kind);
    if (is(f, "filter")) return instead(w, "filter starts with an empty list and adds those for which the question is true", FMT("%s\n%s\n    if %s: add(%s, %s)", empty, head, e, s, is_x));
    return instead(w, "a loop that is a value starts with an empty list, and each pass adds to it", FMT("%s\n%s\n    add(%s, %s)", empty, head, s, e));
}
static bool question(const Node *n) {
    if (n->kind == N_COMPARE) return !dotted(n);
    return n->kind == N_NOT || (n->kind == N_BINARY && (is(n->kid[0]->text, "and") || is(n->kid[0]->text, "or")));
}
static bool given_back(Way *w, const Node *s) { /* return ... */
    const Node *v = given(s);
    if (!v) return false;
    const Type *t = gives(w);
    if (question(v) && t && t->kind == T_BOOL) {
        const char *c = show(w, v);
        return c && instead(w, "a question is a value: its answer is given back", FMT("if %s: return true\nreturn false", c));
    }
    const Node *args = call_of(v, NULL, 2), *q = args ? args->kid[0] : NULL;
    const bool some = args && named(v->kid[0], "some");
    if (q && (some || named(v->kid[0], "every")) && q->kind == N_LAMBDA && q->kid[0]->n == 1 && name(q->kid[0]->kid[0]) && listy(w, args->kid[1]) && t && t->kind == T_BOOL) {
        const Node *x = q->kid[0]->kid[0], *c = q->kid[1];
        if (taken(w, word(x))) {
            const char *other = each_of(w, args->kid[1], NULL);
            c = renamed(w, c, word(x), other);
            x = name_of(w, x, other);
        }
        const char *xs = show(w, args->kid[1]), *ask = show(w, some ? c : no(w, c));
        return xs && ask && instead(w, some ? "some asks one after the other, and stops at the first yes" : "every asks one after the other, and stops at the first no",
                                    FMT("for %s in %s:\n    if %s: return %s\nreturn %s", word(x), xs, ask, some ? "true" : "false", some ? "false" : "true"));
    }
    return hoist(w, v, s, false);
}
static bool numbered(Way *w, const Node *f) { /* for (i, x) in enumerate(xs) */
    if (f->kid[0]->n != 1 || f->kid[2]->n) return false;
    const Node *g = f->kid[0]->kid[0], *two = g->kid[0]->kid[0], *xs = call_of(g->kid[1], "enumerate", 1), *body = f->kid[1];
    if (!xs || !name(xs->kid[0]) || two->kind != N_TUPLE || two->kid[0]->n != 2 || !name(two->kid[0]->kid[0]) || !name(two->kid[0]->kid[1]) || !body->kid[0]->n) return false;
    const char *i = word(two->kid[0]->kid[0]), *x = word(two->kid[0]->kid[1]), *of = word(xs->kid[0]);
    int vars = 0;
    if (!listy(w, xs->kid[0]) || uses(body, of) || is(i, "_") || is(x, "_") || given_to(body, x, &vars)) return false;
    size_t n;
    const char *c = line_at(&w->t, f->line, &n);
    const int to = last_line(f);
    const size_t in = (size_t)w->s->col - 1;
    Buf b = {0};
    buf_fmt(&b, "for %s in 0..<length(%s):\n    %s = %s[%s]", i, of, x, of, i);
    const Node *first = body->kid[0]->kid[0];
    if (first->line == f->line) { /* all in one line */
        int line = first->line, col = first->col;
        leftmost(first, &line, &col);
        const size_t end = remark(c, n);
        if (to != f->line || (size_t)col > end) return buf_free(&b), false;
        buf_fmt(&b, "\n    %.*s", (int)(end - (size_t)col + 1), c + col - 1);
        while (b.len && b.data[b.len - 1] == ' ') b.len--;
    }
    bool fine = true;
    for (int line = f->line + 1; line <= to; line++) {
        c = line_at(&w->t, line, &n);
        if (n < in) buf_fmt(&b, "\n"); /* an empty one */
        else buf_fmt(&b, "\n%.*s", (int)(n - in), c + in);
        fine &= remark(c, n) == n;
    }
    const char *all = arena_text(w->t.ly->arena, b.data, b.len);
    buf_free(&b);
    return fine && instead(w, "enumerate counts the places, and takes what is there", all);
}
static bool statement(Way *w, const Node *s) {
    if (s->kind == N_RETURN) return given_back(w, s);
    if (s->kind == N_EXPR) {
        const Node *e = s->kid[0];
        if (e->kind == N_FOR) return numbered(w, e) || (e->kid[0]->n == 1 && e->kid[0]->kid[0]->kid[1]->kind != N_NONE && hoist(w, e->kid[0]->kid[0]->kid[1], e, false));
        if (e->kind == N_IF) return hoist(w, e->kid[0]->kid[0]->kid[0], e, false);
        return hoist(w, e, s, true);
    }
    if (s->kind == N_DECLARE) {
        const bool var = s->kid[0]->n == 1 && is(s->kid[0]->kid[0]->text, "var");
        if (s->kid[0]->n > var || s->kid[3]->n || s->kid[4]->kind == N_NONE) return false;
        return opened(w, s->kid[1]->text, var, s->kid[2], s->kid[4]) || hoist(w, s->kid[4], s, true);
    }
    if (s->kind != N_ASSIGN || s->kid[0]->n) return false;
    const Node *to = s->kid[2], *v = s->kid[3];
    const char *o = s->kid[1]->text;
    if (strlen(o) == 2 && o[1] == '=' && strchr("+-*/", *o) && !holds(to, N_CALL)) {
        if (hoist(w, v, s, false)) return true;
        const char *a = show(w, to), *b = show(w, node(w, N_BINARY, s, 3, str(w, s, FMT("%c", *o)), to, v));
        return a && b && instead(w, "it gets a new value, made from the one it has", FMT("%s = %s", a, b));
    }
    if (strlen(o) == 3 && *o == '.' && strchr("+-*/", o[1]) && name(to) && listy(w, to) && (v->kind == N_NUM || (name(v) && type_at(w, v) && type_at(w, v)->kind <= T_F64))) {
        const char *i = free_name(w, "i") ? "i" : fresh(w, "place");
        return instead(w, "a dot means: for each of them, and here each gets a new value", FMT("for %s in eachindex(%s):\n    %s[%s] %s %s", i, word(to), word(to), i, o + 1, show(w, v)));
    }
    if (!is(o, "=")) return false;
    if (to->kind == N_TUPLE && v->kind == N_TUPLE && to->kid[0]->n == 2 && v->kid[0]->n == 2) { /* (a, b) = (b, a) */
        const Node *a = to->kid[0]->kid[0], *b = to->kid[0]->kid[1];
        if (!same(a, v->kid[0]->kid[1]) || !same(b, v->kid[0]->kid[0]) || holds(a, N_CALL) || holds(b, N_CALL) || holds(a, N_UNARY)) return false;
        const char *x = show(w, a), *y = show(w, b), *kept = fresh(w, "before");
        return x && y && instead(w, "both move at once. One after the other, the first has to be kept somewhere", FMT("%s = %s\n%s = %s\n%s = %s", kept, x, x, y, y, kept));
    }
    const bool var = to->kind == N_UNARY && is(to->kid[0]->text, "var");
    if (var) to = to->kid[1];
    return (name(to) && opened(w, word(to), var, NULL, v)) || hoist(w, v, s, true);
}
static bool function(Way *w, const Node *d) { /* f(x) = E */
    const Node *v = d->kid[4];
    const Type *t = gives(w);
    if (!v || !t || v->kind == N_BLOCK || v->kind == N_IF || v->kind == N_MATCH || last_line(d) != d->line) return false;
    int line = v->line, col = v->col;
    leftmost(v, &line, &col);
    size_t n;
    const char *c = line_at(&w->t, d->line, &n);
    size_t at = (size_t)col - 1;
    while (at && at < n && c[at] != '=') at--;
    if (line != d->line || !at || c[at - 1] != ' ' || c[at + 1] != ' ' || (size_t)d->col - 1 > at) return false;
    const size_t end = remark(c, n);
    size_t stop = end, in = 0, head = at - 1;
    while (stop > at && c[stop - 1] == ' ') stop--;
    while (c[in] == ' ') in++;
    return tell(w, d->line, d->line, "a function can be one expression, and that is what it gives back",
                FMT("%.*s:%s%.*s\n%*s    %s%.*s", (int)head, c, end < n ? "  " : "", (int)(n - end), c + end, (int)in, "", t->kind == T_NOTHING ? "" : "return ", (int)(stop - at - 2), c + at + 2));
}

/* ---- all of it */
static void look(Way *w, const Node *list);
static void values(Way *w, const Node *n, const Node *above) {
    switch (n->kind) {
    case N_TYPE: case N_CONCEPT: case N_CLAIM: case N_LIBRARY: case N_CONTEXT: case N_USE: case N_QUOTE: case N_COMPILE_TIME: case N_PARALLEL: case N_ON: case N_STR: return;
    case N_BLOCK:
        if (!only(n) || only(n)->kind != N_EXPR || only(n)->line != w->s->line || above->kind != N_FOR || w->s->kid[0] == above) {
            look(w, n->kid[0]);
            return;
        }
        break;
    case N_DEFINE: {
        for (int i = 0; i < n->kid[0]->n; i++)
            if (is(n->kid[0]->kid[i]->text, "proven")) return;
        const Node *def = w->def;
        w->def = n;
        if (n->kid[4]) {
            if (n->kid[4]->kind == N_BLOCK) look(w, n->kid[4]->kid[0]);
            else {
                values(w, n->kid[4], n);
                function(w, n);
            }
        }
        w->def = def;
        return;
    }
    default: break;
    }
    if (n->kind >= N_LAMBDA && !(above->kind == N_EXPR && dotted(n)) && value(w, n, above)) return;
    for (int i = n->kind == N_ASSIGN ? 3 : n->kind == N_DECLARE ? 4 : 0; i < n->n; i++)
        if (n->kid[i]) values(w, n->kid[i], n);
}
static void look(Way *w, const Node *list) {
    const Node *s = w->s, *inner = w->inner;
    for (int i = 0; i < list->n; i++) {
        w->s = list->kid[i];
        w->inner = !s || s->line != w->s->line ? NULL : inner ? inner : w->s;
        const int told = w->told;
        const size_t had = w->t.out->len;
        if (w->s->kind == N_DEFINE || w->s->kind == N_ASSIGN || w->s->kind == N_DECLARE || w->s->kind == N_RETURN) values(w, w->s, list);
        else if (w->s->kind == N_EXPR) { /* what stands at its head comes before the lines inside it */
            const Node *e = w->s->kid[0];
            if ((e->kind == N_FOR || e->kind == N_IF) && statement(w, w->s) && w->told > w->s->line) continue;
            values(w, w->s, list);
        } else values(w, w->s, list);
        if (w->told == told && w->t.out->len == had) statement(w, w->s);
    }
    w->s = s;
    w->inner = inner;
}
static void work(Program *p, Buf *answer) {
    Node *all = ly_parse(&p->ly, p->ly.src, p->ly.len);
    p->core.whole = true;
    program_compile(p);
    Way w = {.t = {&p->ly, answer, all, ""}, .p = p};
    look(&w, all->kid[0]);
}
const LilyModule lily_module_longer = {
    .name = "longer", .command = "longer", .script = "longer", .work = work, .about = "show what the short forms in it stand for"};
