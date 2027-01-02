/* What a program prints, and how a value looks as text. */
#include "inside.h"
#include "digits.inc"
#include <string.h>

void run_say(Run *r, const char *s, size_t n) {
    Buf *b = r->divert ? r->failure : r->gathers ? &r->words : r->into;
    if (b) buf_add(b, s, n);
    else fwrite(s, 1, n, stdout);
}
/* A real number prints the digits needed to read the same number back, and always looks like one: 5.0, not 5. */
void run_write(Frame *f, const Instr *x) {
    if (f->r->quiet && !f->r->gathers && !f->r->divert)
        run_stop_in(f->r, f->f,
                    "%s:%d: a package writes on the screen here, but was approved only to compute; if that is wanted, "
                    "approve it "
                    "again with --allow=print",
                    f->f->file, x->line);
    Cell t;
    const Cell *c = run_value(f, x->arg, &t);
    const Type *y = x->arg[0].type;
    if (is_text(y)) {
        if (x->arg->kind == A_TEXT && !x->slot) {
            run_say(f->r, (const char *)(intptr_t)x->arg->i, (size_t)c[1].i);
            return;
        }
        Buf w = {0};
        if (x->slot) buf_add(&w, "\"", 1);
        for (long long i = 0; i < c[1].i; i++) {
            char q = ((const char *)c[0].p)[i];
            if (x->slot && (q == '\n' || q == '\t' || strchr("\"\\{}", q))) {
                buf_add(&w, "\\", 1);
                q = q == '\n' ? 'n' : q == '\t' ? 't' : q;
            }
            buf_add(&w, &q, 1);
        }
        if (x->slot) buf_add(&w, "\"", 1);
        if (w.len) run_say(f->r, w.data, w.len);
        buf_free(&w);
        return;
    }
    char s[64];
    if (y->kind == T_BOOL) snprintf(s, sizeof s, c->b ? "true" : "false");
    else if (y->kind == T_F64) s[real_text(c->d, 0, s)] = 0;
    else if (y->kind == T_F32) s[real_text((double)c->f, 1, s)] = 0;
    else if (is_signed(y)) s[int_text(c->i, s)] = 0;
    else s[nat_text(c->u, s)] = 0;
    run_say(f->r, s, strlen(s));
}
/* What the names of a program hold when it ends, as lines of source, so that repl.lil can go on from there. */
static bool plain(const Type *t, int deep) {
    if (t->calls) return false;
    if (is_text(t) || deep > 12) return true;
    if (t->kind == T_ARRAY) return plain(t->elem, deep + 1);
    if (t->kind == T_STRUCT || t->kind == T_CHOICE)
        for (int i = 0; i < t->nfield; i++)
            if (!plain(t->ftype[i], deep + 1)) return false;
    return true;
}
void run_names(Frame *f, const Instr *x) {
    Core *m = f->r->m;
    Arena *a = arena_new();
    Cell t;
    for (int i = 0; i < x->narg; i++) {
        const struct Named *k = &m->named[i];
        Type *w = x->arg[i].type;
        int same = -1; /* two names for the same list: the next lines have to know that */
        const Cell *c = run_value(f, &x->arg[i], &t);
        for (int j = 0; j < i && core_thing(w) && same < 0; j++) {
            Cell q;
            if (x->arg[j].type == w && run_value(f, &x->arg[j], &q)->p == c->p) same = j;
        }
        if (same >= 0 && plain(w, 0)) {
            buf_fmt(m->names, "%s%s = %s\n", k->var ? "var " : "", k->name, m->named[same].name);
            continue;
        }
        if (!plain(w, 0)) {
            buf_fmt(m->names, "?%s\n", k->name);
            continue;
        }
        buf_fmt(m->names, "%s%s: ", k->var ? "var " : "", k->name);
        type_say(m->names, w);
        buf_fmt(m->names, " = ");
        core_data(m->names, run_kept(a, w, run_value(f, &x->arg[i], &t)));
        buf_fmt(m->names, "\n");
    }
    arena_free(a);
}
