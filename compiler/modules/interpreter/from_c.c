/* C calls Lily: lily_call in embed.c ends here. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

/* ---- what may come in. C can say anything, so everything is looked at before any of it is used. */
static bool c_number(const Type *t) { return is_num(t) && type_bits(t) >= 8; } /* C has no name for the smaller ones */
static bool only_numbers(const Type *t) { /* a struct of numbers and Bool, at any depth */
    if (c_number(t) || t->kind == T_BOOL) return true;
    if (t->kind != T_STRUCT || !t->nfield || t->calls) return false;
    for (int i = 0; i < t->nfield; i++)
        if (!only_numbers(t->ftype[i])) return false;
    return true;
}
static bool can_cross(const Type *t) { return is_text(t) || (is_list(t) ? c_number(t->elem) : only_numbers(t)); }
static bool number_fits(const Type *t, const LilyValue *v) {
    return !is_int(t) || (is_signed(t) ? int_fits(v->i, false, t) : type_bits(t) == 64 || !(v->u >> type_bits(t)));
}
static const char *wrong_value(const Type *t, const LilyValue *v) { /* NULL, or what is wrong with it */
    enum { MOST = 1 << 30 };
    if (is_text(t) || is_list(t)) {
        if (v->list.n < 0 && !(is_text(t) && v->list.n == -1)) return "has a length below 0";
        if (v->list.n > MOST) return "is too long";
        if (!v->list.at && v->list.n) return "is NULL";
        return NULL;
    }
    if (t->kind != T_STRUCT) return number_fits(t, v) ? NULL : "does not fit into its type";
    if (!v->list.at) return "is NULL";
    const LilyValue *w = v->list.at;
    for (int i = 0; i < t->nfield; i++) { /* the numbers of a struct inside this one follow in the same row */
        LilyValue in = {.list = {(void *)(uintptr_t)w, 0}};
        const char *wrong = wrong_value(t->ftype[i], t->ftype[i]->kind == T_STRUCT ? &in : w);
        if (wrong) return wrong;
        w += run_cells(t->ftype[i]);
    }
    return NULL;
}
static bool welcome(const Function *g, const LilyValue *args, Buf *failure) {
    for (int i = 0; i < g->nparam; i++) {
        const Value *v = g->param[i].v;
        const char *wrong = !can_cross(v->type) || (v->var && is_text(v->type))
                                ? "is something that C has no way to hand over"
                                : wrong_value(v->type, &args[i]);
        if (!wrong) continue;
        buf_fmt(failure, "%s:%d: '%s' of %s %s", g->file, g->line, v->name, g->name, wrong);
        return false;
    }
    const Type *t = can_fail(g->ret) ? g->ret->ftype[0] : g->ret;
    if (t->kind == T_NOTHING || can_cross(t)) return true;
    buf_fmt(failure, "%s:%d: %s gives back something that C has no type for", g->file, g->line, g->name);
    return false;
}

/* The values are laid out as if a function of Lily had them, and then it is a call like any other. */
static void come_in(Run *r, Arena *a, const Type *t, LilyValue *v, Cell *c, bool var) {
    if (is_text(t)) {
        const unsigned char *s = v->list.at;
        long long n = !s ? 0 : v->list.n < 0 ? (long long)strlen((const char *)s) : v->list.n;
        c[1].i = run_as_text(s, n, NULL);
        c[0].p = arena_get(a, (size_t)c[1].i + 1);
        run_as_text(s, n, (unsigned char *)c[0].p);
        return;
    }
    if (t->kind == T_ARRAY) {
        const size_t n = (size_t)v->list.n * (size_t)run_each(t->elem); /* numbers lie in a list of Lily as they do in C */
        Thing *o = run_new_list(r, t, v->list.n);
        if (n) memcpy(o->at, v->list.at, n);
        o->frozen = !var; /* C only lent it, so a change would be lost */
        c->p = (Cell *)(void *)o;
        return;
    }
    if (t->kind == T_STRUCT) {
        int at = 0;
        for (int i = 0; i < t->nfield; i++) {
            LilyValue *w = (LilyValue *)v->list.at + at, in = {.list = {w, 0}};
            come_in(r, a, t->ftype[i], t->ftype[i]->kind == T_STRUCT ? &in : w, c + at, var);
            at += run_cells(t->ftype[i]);
        }
        return;
    }
    c->u = 0;
    if (t->kind == T_BOOL) c->b = v->i != 0;
    else if (t->kind == T_F32) c->f = (float)v->d;
    else c->u = v->u;
}
static void go_out(Arena *a, const Type *t, const Cell *c, LilyValue *v,
                   bool back) { /* back: into the memory it came from */
    if (is_text(t)) {
        v->list.at = run_letters(a, c);
        v->list.n = c[1].i;
        return;
    }
    if (t->kind == T_ARRAY) {
        const size_t k = (size_t)run_each(t->elem);
        const Thing *o = run_thing(c);
        if (!back) {
            v->list.at = arena_get(a, (size_t)o->n * k + 8);
            v->list.n = o->n;
        }
        const long long n = o->n < v->list.n ? o->n : v->list.n;
        if (n > 0) memcpy(v->list.at, o->at, (size_t)n * k);
        return;
    }
    if (t->kind == T_STRUCT) {
        int n = run_cells(t), at = 0;
        if (!back) {
            v->list.at = arena_get(a, ((size_t)n + 1) * sizeof *v);
            v->list.n = n;
        }
        for (int i = 0; i < t->nfield; i++) {
            LilyValue *w = (LilyValue *)v->list.at + at, in = {.list = {w, 0}};
            bool deeper = t->ftype[i]->kind == T_STRUCT; /* its numbers go into the same row */
            go_out(a, t->ftype[i], c + at, deeper ? &in : w, back || deeper);
            at += run_cells(t->ftype[i]);
        }
        return;
    }
    if (t->kind == T_BOOL) v->i = c->b;
    else if (t->kind == T_F32) v->d = (double)c->f;
    else v->u = c->u;
}
int interpreter_call(Core *m, Function *g, LilyValue *args, LilyValue *result, Arena *keep, Buf *failure) {
    if (!welcome(g, args, failure)) return 1;
    Run *const r = run_begin(m, NULL, failure, 0);
    if (!r) return 1;
    volatile int code = 1;
    Arena *const a = arena_new();
    const size_t n = (size_t)g->nparam;
    /* a caller that has exactly these values, and an instruction that calls with them */
    Plan p = {.at = arena_get(a, (n + 1) * sizeof(int))};
    Value *const v = arena_get(a, (n + 1) * sizeof *v);
    Function caller = {.name = "C", .file = "C", .away = true};
    Instr x = {
        .kind = I_CALL, .op = O_CALL, .callee = g, .narg = g->nparam, .arg = arena_get(a, (n + 1) * sizeof(Atom))};
    for (int i = 0; i < g->nparam; i++) {
        const Value *w = g->param[i].v;
        v[i] = (Value){.name = w->name, .type = w->type, .id = i, .var = w->var};
        run_place(&p, &v[i]);
        x.arg[i] = (Atom){.kind = A_VALUE, .type = w->type, .v = &v[i]};
    }
    Frame f = {.r = r, .p = &p, .c = arena_get(a, ((size_t)p.size + 1) * sizeof(Cell)), .f = &caller, .mark = run_mark(r)};
    Cell *const given = arena_get(a, ((size_t)run_cells(g->ret) + 1) * sizeof *given);
    if (setjmp(r->stop)) run_let_go(r);
    else {
        for (int i = 0; i < g->nparam; i++) come_in(r, a, v[i].type, &args[i], f.c + p.at[i], v[i].var);
        run_invoke(r, g, &x, &f, given);
        code = 0;
        Type *t = g->ret;
        const Cell *out = given;
        for (int i = 0; i < g->nparam; i++)
            if (v[i].var) go_out(keep, v[i].type, f.c + p.at[i], &args[i], true);
        if (can_fail(t)) {
            if (out->i) {
                core_data(failure, run_kept(keep, t->ftype[out->i], out + 1));
                code = 1;
            } else {
                t = t->ftype[0];
                out++;
            }
        }
        if (!code && result && t->kind != T_NOTHING) go_out(keep, t, out, result, false);
    }
    run_end(r);
    arena_free(a);
    return code;
}
