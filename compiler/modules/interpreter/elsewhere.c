/* in context gpu: ... while the program runs. The function belongs to another context, so another run is started for it, with the types and the
   numbers of that place. What goes in and what comes out is copied, and every number is checked on the way. */
#include "inside.h"

static void carry(Run *r, const Frame *f, const Instr *x, Data *d, Type *to) {
    Type *const was = d->type;
    d->type = to;
    if (is_text(to)) return;
    if (to->kind == T_ARRAY || to->kind == T_STRUCT)
        for (long long i = 0; i < d->n; i++) carry(r, f, x, d->kid[i], to->kind == T_ARRAY ? to->elem : to->ftype[i]);
    else if (to->kind == T_CHOICE) {
        if (d->n) carry(r, f, x, d->kid[0], to->ftype[d->which]);
    } else if (is_int(to)) {
        const bool low = is_signed(was) && d->i < 0;
        if (low ? !int_fits(d->i, false, to) : is_signed(was) ? !int_fits(d->i, false, to) : !int_fits((int64_t)d->u, d->u > INT64_MAX, to)) {
            if (is_signed(was)) run_stop_in(r, f->f, "%s:%d: %lld does not fit in %s in that context", f->f->file, x->line, (long long)d->i, to->name);
            run_stop_in(r, f->f, "%s:%d: %llu does not fit in %s in that context", f->f->file, x->line, (unsigned long long)d->u, to->name);
        }
    } else if (to->kind == T_F32) d->f = (double)(float)d->f;
}
typedef struct { /* in an arena, because a stop jumps past everything that C keeps in registers */
    Buf why;
    Plan p;
    Frame f;
    Function caller;
    Instr call;
    Data *out;
} Journey;
void run_elsewhere(Frame *f, const Instr *x, Cell *o) {
    Run *const r = f->r;
    Function *const g = x->callee;
    if (r->m->only_computes || run_meter)
        run_stop_in(r, f->f, "%s:%d: this goes to another context, which is only possible while the program runs", f->f->file, x->line);
    Arena *const a = run_borrow(r); /* let go even if this program stops */
    const size_t n = (size_t)x->narg;
    Journey *const t = arena_get(a, sizeof *t);
    Data **const in = arena_get(a, (n + 1) * sizeof *in);
    for (int i = 0; i < x->narg; i++) {
        Cell few;
        in[i] = run_kept(a, x->arg[i].type, run_value(f, &x->arg[i], &few));
        carry(r, f, x, in[i], g->param[i].v->type);
    }
    Run *const q = run_begin(g->core, r->into, &t->why, 0);
    if (!q) run_stop(r, "%s", t->why.data);
    q->quiet = r->quiet;
    volatile bool good = false;
    Value *const v = arena_get(a, (n + 1) * sizeof *v);
    t->p.at = arena_get(a, (n + 1) * sizeof(int));
    t->caller = (Function){.name = "in context", .file = f->f->file, .away = true};
    t->call = (Instr){.kind = I_CALL, .op = O_CALL, .callee = g, .narg = x->narg, .line = x->line, .arg = arena_get(a, (n + 1) * sizeof(Atom))};
    for (int i = 0; i < x->narg; i++) {
        v[i] = (Value){.name = "", .type = g->param[i].v->type, .id = i};
        run_place(&t->p, &v[i]);
        t->call.arg[i] = (Atom){.kind = A_VALUE, .type = v[i].type, .v = &v[i]};
    }
    t->f = (Frame){.r = q, .p = &t->p, .c = arena_get(a, ((size_t)t->p.size + 1) * sizeof(Cell)), .f = &t->caller, .mark = q->top};
    if (setjmp(q->stop)) run_let_go(q);
    else {
        for (int i = 0; i < x->narg; i++) run_fixed(a, in[i], t->f.c + t->p.at[i]);
        Cell *given = arena_get(a, ((size_t)run_cells(g->ret) + 1) * sizeof *given);
        run_invoke(q, g, &t->call, &t->f, given);
        if (x->type->kind != T_NOTHING) t->out = run_kept(a, g->ret, given);
        good = true;
    }
    run_end(q);
    if (!good) {
        const char *why = arena_text(a, t->why.data ? t->why.data : "", t->why.len);
        buf_free(&t->why);
        run_stop(r, "%s", why);
    }
    buf_free(&t->why);
    if (x->type->kind == T_NOTHING) o->b = true;
    else {
        carry(r, f, x, t->out, x->type);
        run_fixed(a, t->out, o);
        Cell *to = run_take(r, run_lists_size(x->type, o), 1);
        if (!to) run_trap(r, f->f, x, false);
        run_lists_move(x->type, o, &to);
    }
    run_give_back(r);
}
