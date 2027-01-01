/* Where everything lives while a function runs: each value has a place in the frame, counted in cells. */
#include "inside.h"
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
        if (x->kind == I_LET && (x->op == O_LIST || x->op == O_FILL) && in_frame(x, f)) {
            x->slot = p->size;
            long long more = (long long)run_cells(x->type->elem) * (x->op == O_LIST ? x->narg : x->arg[0].i);
            p->size = more > MOST_IN_A_FRAME - p->size ? MOST_IN_A_FRAME + 1 : p->size + (int)more;
        }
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
    if (p->size > MOST_IN_A_FRAME)
        run_stop(r, "%s:%d: '%s' has more values than fit into memory at once", f->file, f->line, f->name);
    p->lists = core_makes_lists(f->body) || core_holds(f->ret);
    return p;
}
