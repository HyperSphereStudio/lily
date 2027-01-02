/* lily shorter FILE: what is written the long way, and the short way that means the same. It reads the text and changes nothing.

   Each rule is one step of the ladder in docs/ladder.md. To add one: recognise the long form in `pair`, `single` or `value`, build the
   short one from the same parts, and say in one line what there is to understand. tests/shorter.py puts every answer into the program it
   came from and runs both, so a rule that changes the meaning does not stay unnoticed.

   An answer is a line: first line, last line, what it replaces if that is not all of these lines, the short form, and why. */
#include "../../core/module.h"
#include <string.h>

typedef struct { Ly *ly; Buf *out; const Node *all; const char *within; } Tips; /* within: the statement, if other things stand before it in its line */

/* ---- looking at trees */
static bool is(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static bool name(const Node *n) { return n && n->kind == N_NAME; }
static bool named(const Node *n, const char *s) { return name(n) && is(n->kid[0]->text, s); }
static const char *word(const Node *n) { return n->kid[0]->text; }
static bool same(const Node *a, const Node *b) {
    if (a->kind != b->kind || a->n != b->n || (a->kind == N_STR && !is(a->text, b->text))) return false;
    for (int i = 0; i < a->n; i++)
        if (!same(a->kid[i], b->kid[i])) return false;
    return true;
}
enum { HIDDEN = 1000 };
static int uses(const Node *n, const char *s) { /* how often a name stands in there. In "{s}" it is used too, but not as a node */
    if (!n) return 0;
    if (n->kind == N_NAME) return is(word(n), s);
    if (n->kind == N_TEXT) return strchr(word(n), '{') && strstr(word(n), s) ? HIDDEN : 0;
    int k = 0;
    for (int i = 0; i < n->n; i++) k += uses(n->kid[i], s);
    return k;
}
static bool holds(const Node *n, NodeKind k) {
    if (n->kind == k) return true;
    for (int i = 0; i < n->n; i++)
        if (holds(n->kid[i], k)) return true;
    return false;
}
static int last_line(const Node *n) {
    int k = n->line;
    for (int i = 0; i < n->n; i++) {
        int j = last_line(n->kid[i]);
        if (j > k) k = j;
    }
    return k;
}
static const Node *only(const Node *block) { return block && block->kind == N_BLOCK && block->kid[0]->n == 1 ? block->kid[0]->kid[0] : NULL; }
static const Node *given(const Node *s) { return s && s->kind == N_RETURN && s->n && s->kid[0]->kind != N_NONE ? s->kid[0] : NULL; }
static int yesno(const Node *s) { /* return true, or true as the last value: 1. The same with false: 0. Else -1 */
    const Node *v = s && s->kind == N_EXPR ? s->kid[0] : given(s);
    return named(v, "true") ? 1 : named(v, "false") ? 0 : -1;
}
/* for x in xs: one statement */
typedef struct { const Node *x, *xs, *what; } Loop;
static bool plain_loop(const Node *s, Loop *l) {
    if (s && s->kind == N_EXPR) s = s->kid[0];
    if (!s || s->kind != N_FOR || s->kid[0]->n != 1 || s->kid[2]->n) return false;
    const Node *g = s->kid[0]->kid[0];
    if (g->kid[0]->n != 1 || !name(g->kid[0]->kid[0]) || g->kid[1]->kind == N_NONE) return false;
    *l = (Loop){g->kid[0]->kid[0], g->kid[1], only(s->kid[1])};
    return l->what != NULL;
}
static const Node *one_if(const Node *s, const Node **then) { /* if c: one statement. Gives c */
    if (s && s->kind == N_EXPR) s = s->kid[0];
    if (!s || s->kind != N_IF || s->kid[0]->n != 1 || s->kid[1]->kind != N_NONE) return NULL;
    *then = only(s->kid[0]->kid[0]->kid[1]);
    return *then ? s->kid[0]->kid[0]->kid[0] : NULL;
}
static const Node *call_of(const Node *n, const char *f, int k) {
    if (n && n->kind == N_EXPR) n = n->kid[0];
    return n && n->kind == N_CALL && n->kid[1]->n == k && (!f || named(n->kid[0], f)) ? n->kid[1] : NULL;
}

/* ---- writing */
static const char *text(const Tips *t, const Node *n) {
    Buf b = {0};
    node_show(&b, n);
    const char *s = arena_text(t->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    return strstr(s, " ...") || strstr(s, "several lines") || strstr(s, "; ") ? NULL : s; /* not in one line */
}
static void tip(Tips *t, int from, int to, const char *part, const char *why, const char *shape, const char *a, const char *b, const char *c) {
    if (!a || !b || !c) return;
    buf_fmt(t->out, "%d\t%d\t%s\t", from, to, *part ? part : t->within);
    buf_fmt(t->out, shape, a, b, c);
    buf_fmt(t->out, "\t%s\n", why);
}
static const char *line_at(const Tips *t, int line, size_t *n) {
    const char *s = t->ly->src, *end = s + t->ly->len;
    for (; --line && (s = memchr(s, '\n', (size_t)(end - s))); s++) {}
    if (!s) return *n = 0, "";
    const char *e = memchr(s, '\n', (size_t)(end - s));
    *n = (size_t)((e ? e : end) - s);
    return s;
}
/* a name that is free everywhere: of `rows` each is a `row` */
static const char *one_of(const Tips *t, const Node *xs) {
    const char *s = word(xs);
    const size_t n = strlen(s);
    if (n > 3 && s[n - 1] == 's' && s[n - 2] != 's') {
        const char *each = arena_text(t->ly->arena, s, n - 1);
        if (!uses(t->all, each)) return each;
    }
    return !uses(t->all, "x") ? "x" : !uses(t->all, "each") ? "each" : NULL;
}
static Node *new(const Tips *t, NodeKind k, const Node *a, const Node *b) { return node_new(t->ly, k, a->line, a->col, b ? 2 : 1, (Node *)a, (Node *)b); }
static const char *given_name(const Node *s, const Node **value, const Node **type, bool *var) { /* var s = 0, or var s: Int = 0 */
    *type = NULL;
    if (s->kind == N_DECLARE) {
        *var = s->kid[0]->n == 1 && is(s->kid[0]->kid[0]->text, "var");
        if (s->kid[0]->n > *var || s->kid[3]->n) return NULL;
        *value = s->kid[4];
        *type = s->kid[2];
        return s->kid[1]->text;
    }
    if (s->kind != N_ASSIGN || !is(s->kid[1]->text, "=")) return NULL;
    const Node *to = s->kid[2];
    *var = to->kind == N_UNARY && is(to->kid[0]->text, "var");
    *value = s->kid[3];
    if (*var) to = to->kid[1];
    return name(to) ? word(to) : NULL;
}
static bool given_again(const Node *n, const char *s) { /* does the name get another value somewhere? Then it stays a var */
    if (n->kind == N_ASSIGN && named(n->kid[2], s)) return true;
    if (n->kind == N_UNARY && is(n->kid[0]->text, "var") && named(n->kid[1], s)) return true;
    for (int i = 0; i < n->n; i++)
        if (given_again(n->kid[i], s)) return true;
    return false;
}

/* ---- two statements that are one */
static bool pair(Tips *t, const Node *list, int k) {
    const Node *a = list->kid[k], *b = list->kid[k + 1], *then, *c;
    const int from = a->line, to = last_line(b);
    Loop l;
    if (plain_loop(a, &l) && (c = one_if(l.what, &then)) && given(then) && yesno(then) >= 0 && yesno(b) == !yesno(then)) {
        const char *back = b->kind == N_RETURN ? "return " : "";
        const bool every = !yesno(then) && c->kind == N_NOT;
        const Node *f = every ? c->kid[0] : c;
        tip(t, from, to, "", every ? "every asks whether all of them are so, and stops at the first that is not" : "some asks whether at least one is so, and stops there",
            yesno(then) ? "%ssome(%s, %s)" : every ? "%severy(%s, %s)" : "%snot some(%s, %s)", back,
            text(t, new(t, N_LAMBDA, new(t, N_LIST, l.x, NULL), f)), text(t, l.xs));
        return true;
    }
    if ((c = one_if(a, &then)) && given(then) && yesno(then) >= 0 && yesno(b) == !yesno(then)) {
        tip(t, from, to, "", "a question is a value already, so it can be given back as it is", "%s%s%s", b->kind == N_RETURN ? "return " : "",
            text(t, yesno(then) ? c : new(t, N_NOT, c, NULL)), "");
        return true;
    }
    const Node *value, *type;
    bool var;
    const char *s = given_name(a, &value, &type, &var);
    if (!s || !plain_loop(b, &l) || uses(l.xs, s) || named(l.x, "_")) return false;
    for (int i = k + 2; var && i <= list->n; i++) {
        if (i == list->n) var = false;
        else if (given_again(list->kid[i], s)) break;
    }
    const char *first = arena_fmt(t->ly->arena, "%s%s%s%s", var ? "var " : "", s, type ? ": " : "", type ? text(t, type) : "");
    const Node *w = l.what;
    const bool zero = value->kind == N_NUM && is(word(value), "0");
    if (w->kind == N_ASSIGN && is(w->kid[1]->text, "+=") && named(w->kid[2], s) && !uses(w->kid[3], s) && (zero || (value->kind == N_NUM && is(word(value), "0.0") && type))) {
        Node *loop = node_new(t->ly, N_FOR, a->line, a->col, 3, b->kid[0]->kid[0], new(t, N_BLOCK, new(t, N_LIST, w->kid[3], NULL), NULL), b->kid[0]->kid[2]);
        tip(t, from, to, "", "a loop that only adds up is what sum does", "%s = sum(%s)%s", first, text(t, same(w->kid[3], l.x) ? l.xs : loop), "");
        return true;
    }
    if (zero && (c = one_if(w, &then)) && then->kind == N_ASSIGN && is(then->kid[1]->text, "+=") && named(then->kid[2], s) && then->kid[3]->kind == N_NUM && is(word(then->kid[3]), "1") && !uses(c, s)) {
        tip(t, from, to, "", "count asks each of them, and says how many say yes", "%s = count(%s, %s)", first, text(t, new(t, N_LAMBDA, new(t, N_LIST, l.x, NULL), c)), text(t, l.xs));
        return true;
    }
    if (value->kind != N_ARRAY || value->kid[0]->n || !type) return false;
    const Node *more = call_of(w, "add", 2);
    if (more && named(more->kid[0], s) && !uses(more->kid[1], s)) {
        Node *loop = node_new(t->ly, N_FOR, a->line, a->col, 3, b->kid[0]->kid[0], new(t, N_BLOCK, new(t, N_LIST, more->kid[1], NULL), NULL), b->kid[0]->kid[2]);
        tip(t, from, to, "", "a loop is a value: the list of what each pass gives", "%s = %s%s", first, text(t, loop), "");
        return true;
    }
    if ((c = one_if(w, &then)) && (more = call_of(then, "add", 2)) && named(more->kid[0], s) && !uses(more->kid[1], s) && !uses(c, s)) {
        const char *some = arena_fmt(t->ly->arena, "filter(%s, %s)", text(t, new(t, N_LAMBDA, new(t, N_LIST, l.x, NULL), c)), text(t, l.xs));
        if (same(more->kid[1], l.x)) tip(t, from, to, "", "filter keeps those for which the question is true", "%s = %s%s", first, some, "");
        else tip(t, from, to, "", "filter first, and the loop makes the list", "%s = for %s in %s", first, word(l.x), arena_fmt(t->ly->arena, "%s: %s", some, text(t, more->kid[1])));
        return true;
    }
    return false;
}

/* ---- for i in 0..<length(xs), where i is only good for xs[i] */
static int places(const Node *n, const char *xs, const char *i, bool *written) {
    if (n->kind == N_ASSIGN || (n->kind == N_UNARY && is(n->kid[0]->text, "var"))) {
        const Node *to = n->kid[n->kind == N_ASSIGN ? 2 : 1];
        while (to->kind == N_FIELD || to->kind == N_INDEX) to = to->kid[0];
        if (named(to, xs)) *written = true;
    }
    if (n->kind == N_INDEX && named(n->kid[0], xs) && n->kid[1]->n == 1 && named(n->kid[1]->kid[0], i)) return 1;
    int k = 0;
    for (int j = 0; j < n->n; j++) k += places(n->kid[j], xs, i, written);
    return k;
}
static bool by_place(Tips *t, const Node *s) {
    if (s->kind != N_EXPR || s->kid[0]->kind != N_FOR || s->kid[0]->kid[0]->n != 1) return false;
    const Node *f = s->kid[0], *g = f->kid[0]->kid[0], *r = g->kid[1], *xs;
    if (g->kid[0]->n != 1 || !name(g->kid[0]->kid[0])) return false;
    if (r->kind == N_BINARY && is(r->kid[0]->text, "..<") && r->kid[1]->kind == N_NUM && is(word(r->kid[1]), "0")) xs = call_of(r->kid[2], "length", 1);
    else xs = call_of(r, "eachindex", 1);
    if (!xs || !name(xs->kid[0])) return false;
    const char *i = word(g->kid[0]->kid[0]), *of = word(xs->kid[0]), *each = one_of(t, xs->kid[0]);
    bool written = false;
    const int k = places(f->kid[1], of, i, &written), all = uses(f->kid[1], i);
    if (!each || !k || written || uses(f->kid[1], of) != k) return false;
    /* the lines as they are, with the element in place of xs[i] */
    const char *was = arena_fmt(t->ly->arena, "%s[%s]", of, i);
    const int from = s->line, to = last_line(s);
    Buf b = {0};
    int found = 0;
    for (int line = from; line <= to; line++) {
        size_t n;
        const char *c = line_at(t, line, &n), *end = c + n;
        if (memchr(c, '#', n) || memchr(c, '\t', n)) k > 0 ? (found = -HIDDEN) : 0;
        if (line == from) {
            const char *colon = memchr(c, ')', n);
            if (!colon || !(colon = memchr(colon, ':', (size_t)(end - colon)))) { found = -HIDDEN; break; }
            buf_fmt(&b, all == k ? "for %s in %s" : "for (%s, %s) in enumerate(%s)", all == k ? each : i, all == k ? of : each, of);
            c = colon;
        } else {
            buf_fmt(&b, "\\n");
            const int in = s->col - 1;
            if (n >= (size_t)in) c += in;
        }
        while (c < end) {
            if (!strncmp(c, was, strlen(was)) && (c == t->ly->src || !(c[-1] == '_' || c[-1] == '.' || (c[-1] | 32) >= 'a'))) {
                buf_fmt(&b, "%s", each);
                c += strlen(was);
                found++;
            } else buf_add(&b, c++, 1);
        }
    }
    const char *short_one = arena_text(t->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    if (found != k) return false;
    tip(t, from, to, "", all == k ? "a loop can go through the list itself, so there is no place to get wrong" : "enumerate gives each one with its place", "%s%s%s", short_one, "", "");
    return true;
}

/* ---- one statement */
static bool single(Tips *t, const Node *s) {
    const int from = s->line, to = last_line(s);
    if (by_place(t, s)) return true;
    if (s->kind == N_ASSIGN && is(s->kid[1]->text, "=") && s->kid[3]->kind == N_BINARY) { /* x = x + 1 */
        const Node *v = s->kid[3], *to_what = s->kid[2];
        const char *o = v->kid[0]->text;
        if (strlen(o) == 1 && strchr("+-*/", *o) && same(to_what, v->kid[1]) && !holds(to_what, N_CALL)) {
            tip(t, from, to, "", "what changes is named once", "%s %s= %s", text(t, to_what), o, text(t, v->kid[2]));
            return true;
        }
    }
    const Node *f = s->kind == N_EXPR ? s->kid[0] : NULL;
    if (f && f->kind == N_IF && f->kid[0]->n == 1 && f->kid[1]->kind == N_BLOCK) { /* if c: return true else: return false */
        const Node *yes = only(f->kid[0]->kid[0]->kid[1]), *no = only(f->kid[1]), *c = f->kid[0]->kid[0]->kid[0];
        if (given(yes) && given(no) && yesno(yes) >= 0 && yesno(no) == !yesno(yes)) {
            tip(t, from, to, "", "a question is a value already, so it can be given back as it is", "return %s%s%s", text(t, yesno(yes) ? c : new(t, N_NOT, c, NULL)), "", "");
            return true;
        }
    }
    if (s->kind == N_DEFINE && s->kid[4] && s->kid[4]->kind == N_BLOCK && !(s->kid[4]->kid[0]->n == 1 && s->kid[4]->kid[0]->kid[0]->line == from && !given(s->kid[4]->kid[0]->kid[0]))) {
        const Node *b = only(s->kid[4]), *v = given(b);
        if (!v && b && b->kind == N_EXPR) v = b->kid[0];
        size_t n;
        const char *c = line_at(t, from, &n), *end = c + n;
        while (end > c && *end != ':') end--; /* what stands before the last colon; on a line of its own that is the head */
        if (!v || v->kind == N_FOR || v->kind == N_IF || v->kind == N_MATCH || v->line == from || end == c || end[1] == ' ') return false;
        if (named(v, "true") || named(v, "false") || !text(t, v)) return false;
        tip(t, from, to, "", "a function that is one expression is written like one in mathematics", "%s = %s%s", arena_text(t->ly->arena, c + s->col - 1, (size_t)(end - c) - (size_t)(s->col - 1)), text(t, v), "");
        return true;
    }
    return false;
}

/* ---- a part of a line */
static Node *dotted(Tips *t, const Node *n, const char *x, const Node *xs) { /* x * 2 + 1 for each x of xs: xs .* 2 .+ 1. NULL if it is more than numbers */
    if (named(n, x)) return (Node *)xs;
    if (n->kind == N_NUM) return (Node *)n;
    if (!uses(n, x)) return NULL;
    if (n->kind == N_CALL && n->kid[1]->n == 1 && name(n->kid[0]) && !named(n->kid[0], x) && !named(n->kid[0], "print") && !named(n->kid[0], "write")) {
        Node *a = dotted(t, n->kid[1]->kid[0], x, xs);
        return a ? new(t, N_EACH, n->kid[0], new(t, N_LIST, a, NULL)) : NULL;
    }
    if (n->kind != N_BINARY || strlen(n->kid[0]->text) != 1 || !strchr("+-*/^%", n->kid[0]->text[0])) return NULL;
    Node *a = dotted(t, n->kid[1], x, xs), *b = dotted(t, n->kid[2], x, xs);
    return !a || !b ? NULL : node_new(t->ly, N_BINARY, n->line, n->col, 3, node_str(t->ly, arena_fmt(t->ly->arena, ".%s", n->kid[0]->text), n->line, n->col), a, b);
}
static bool value(Tips *t, const Node *n, bool wanted) { /* wanted: what it gives is used */
    const int from = n->line, to = last_line(n);
    const char *all = text(t, n);
    if (!all) return false;
    Loop l;
    if (wanted && n->kind == N_FOR && plain_loop(n, &l) && l.what->kind == N_EXPR && name(l.xs)) {
        const Node *v = dotted(t, l.what->kid[0], word(l.x), l.xs);
        if (v && !name(v)) {
            tip(t, from, to, all, "a dot means: for each of them", "%s%s%s", text(t, v), "", "");
            return true;
        }
    }
    if (n->kind == N_LAMBDA && n->kid[0]->n == 1 && name(n->kid[0]->kid[0])) {
        const char *x = word(n->kid[0]->kid[0]);
        const Node *b = n->kid[1], *in = call_of(b, NULL, 1);
        if (in && named(in->kid[0], x) && name(b->kid[0]) && !named(b->kid[0], x) && word(b->kid[0])[0] > 'Z') { /* Real is a type, and only Real(x) a call */
            tip(t, from, to, all, "a function is a value, so it can be handed over by its name", "%s%s%s", word(b->kid[0]), "", "");
            return true;
        }
        if (b->kind == N_FIELD && named(b->kid[0], x)) {
            tip(t, from, to, all, "a dot and a field is the function that asks for it", ".%s%s%s", b->kid[1]->text, "", "");
            return true;
        }
    }
    if (n->kind == N_LAMBDA && n->kid[0]->n == 2 && n->kid[1]->kind == N_BINARY && name(n->kid[0]->kid[0]) && same(n->kid[0]->kid[0], n->kid[1]->kid[1]) && same(n->kid[0]->kid[1], n->kid[1]->kid[2]) && strchr("+-*/%^", n->kid[1]->kid[0]->text[0]) && !n->kid[1]->kid[0]->text[1]) {
        tip(t, from, to, all, "an operator is a function, so it can be handed over too", "%s%s%s", n->kid[1]->kid[0]->text, "", "");
        return true;
    }
    if (n->kind == N_COMPARE && n->kid[0]->n == 1 && is(n->kid[0]->kid[0]->text, "==") && (named(n->kid[1]->kid[1], "true") || named(n->kid[1]->kid[1], "false"))) {
        const Node *q = n->kid[1]->kid[0];
        tip(t, from, to, all, "it is true or false by itself", "%s%s%s", text(t, named(n->kid[1]->kid[1], "true") ? q : new(t, N_NOT, q, NULL)), "", "");
        return true;
    }
    return false;
}
static void look(Tips *t, const Node *n, const Node *above) {
    const NodeKind k = above ? above->kind : N_PROGRAM;
    if (n->kind >= N_LAMBDA && value(t, n, k == N_ASSIGN || k == N_DECLARE || k == N_RETURN || k == N_LIST || (k == N_DEFINE && n->kind == N_FOR))) return;
    if (n->kind == N_LIST && (k == N_BLOCK || k == N_PROGRAM)) {
        for (int i = 0; i < n->n; i++) {
            const Node *s = n->kid[i];
            size_t wide, in = 0;
            const char *c = line_at(t, s->line, &wide);
            while (in < wide && c[in] == ' ') in++;
            t->within = (size_t)s->col - 1 > in && (size_t)s->col <= wide ? arena_text(t->ly->arena, c + s->col - 1, wide - (size_t)s->col + 1) : "";
            const bool simple = !*t->within || (last_line(s) == s->line && !strchr(t->within, '#') && !strchr(t->within, '\t'));
            const bool done = simple && !*t->within && i + 1 < n->n && pair(t, n, i), one = !done && simple && single(t, s);
            t->within = "";
            if (done) i++;
            else if (!one) look(t, s, n);
        }
        return;
    }
    for (int i = 0; i < n->n; i++)
        if (n->kid[i]) look(t, n->kid[i], n);
}
static void work(Program *p, Buf *answer) {
    Node *all = ly_parse(&p->ly, p->ly.src, p->ly.len);
    Tips t = {&p->ly, answer, all, ""};
    look(&t, all, NULL);
}
const LilyModule lily_module_shorter = {
    .name = "shorter", .command = "shorter", .script = "shorter", .work = work, .about = "show what can be written shorter, and mean the same"};
