/* Where everything lives while a function runs: each value has a place in the frame, counted in cells. */
#include "inside.h"
#include <stdlib.h>
enum { MOST_IN_A_FRAME = 1 << 27 };

int run_cells(const Type *t) { return core_cells(t); }
void run_place(Plan *p, const Value *v) {
    p->at[v->id] = p->size;
    p->size += run_cells(v->type);
    if (p->size > MOST_IN_A_FRAME) p->size = MOST_IN_A_FRAME + 1; /* run_plan refuses it */
}
static void lay_out(Arena *a, Plan *p, const Function *f, const Block *b) {
    for (int i = 0; i < b->n; i++) {
        Instr *x = b->at[i];
        if (x->kind == I_LET) run_place(p, x->out);
        if (x->kind == I_LET && core_owns(x->out)) PUSH(a, p->owns, p->nowns, p->cap, x->out);
        for (int k = 0; k < x->narm; k++)
            if (x->arm[k]) {
                if (x->bind[k]) run_place(p, x->bind[k]);
                lay_out(a, p, f, x->arm[k]);
            }
        if (x->yes) lay_out(a, p, f, x->yes);
        if (x->no) lay_out(a, p, f, x->no);
    }
}
/* line = a + b makes a Text and then copies it into the var. If nobody else looks at the first one, and it was made right before, its room
   is free again at once: slot says to I_SET how many instructions ago that was. And in rows[i][j] the row is only looked at by what comes
   next, so nobody has to hold it: see brief. */
static bool only_looks(const Instr *x, const Value *v) {
    if (x->kind != I_WRITE && x->kind != I_LET) return false;
    if (x->kind == I_LET && x->op != O_LOAD && x->op != O_SIZE && x->op != O_GET && x->op != O_HASH && (x->op < O_EQ || x->op > O_GE)) return false;
    for (int k = 0; k < x->narg; k++)
        if (x->arg[k].kind == A_VALUE && x->arg[k].v == v) return true;
    return false;
}
static void count_uses(const Block *b, int *uses) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        for (int k = 0; k < x->narg; k++)
            if (x->arg[k].kind == A_VALUE) uses[x->arg[k].v->id]++;
        count_uses(x->yes, uses);
        count_uses(x->no, uses);
        for (int k = 0; k < x->narm; k++) count_uses(x->arm[k], uses);
    }
}
static void used_once(const Block *b, const int *uses) {
    for (int i = 0; b && i < b->n; i++) {
        Instr *x = b->at[i];
        const int back = i > 1 && b->at[i - 1]->kind == I_LET && b->at[i - 1]->op == O_LATER ? 2 : 1; /* the var itself may be made in between */
        const Instr *p = i >= back ? b->at[i - back] : NULL;
        if (x->kind == I_SET)
            x->slot = back * (p && p->kind == I_LET && !p->out->var && core_holds(p->out->type) && x->arg[0].kind == A_VALUE && x->arg[0].v == p->out &&
                              uses[p->out->id] == 1);
        if (x->kind == I_LET && (x->op == O_LOAD || x->op == O_GET) && !x->out->var && core_holds(x->out->type))
            x->brief = uses[x->out->id] == 0 || (uses[x->out->id] == 1 && i + 1 < b->n && only_looks(b->at[i + 1], x->out));
        used_once(x->yes, uses);
        used_once(x->no, uses);
        for (int k = 0; k < x->narm; k++) used_once(x->arm[k], uses);
    }
}
Plan *run_plan(Run *r, Function *f) {
    if (f->plan) return f->plan;
    Arena *a = r->m->ly->arena;
    Plan *p = f->plan = arena_get(a, sizeof *p);
    p->at = arena_get(a, ((size_t)f->nvalue + 1) * sizeof(int));
    for (int i = 0; i < f->nparam; i++) {
        run_place(p, f->param[i].v);
        if (f->param[i].size) run_place(p, f->param[i].size);
    }
    lay_out(a, p, f, f->body);
    int *uses = calloc((size_t)f->nvalue + 1, sizeof *uses);
    if (uses) count_uses(f->body, uses), used_once(f->body, uses);
    free(uses);
    if (p->size > MOST_IN_A_FRAME)
        run_stop(r, "%s:%d: '%s' has more values than fit into memory at once", f->file, f->line, f->name);
    p->lists = core_makes_lists(f->body) || core_holds(f->ret);
    return p;
}
