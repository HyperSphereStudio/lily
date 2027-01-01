/* ys = parallel for x in xs: work(x). Every pass is a call of one function, which only computes: lower/parallel.c has made sure of it.

   Each thread is a run of its own, with its own list stack. What the passes read lies still while they run, and each writes only to its
   own place in the result. The first passes are done here, because starting threads takes longer than many small loops do. If some
   stop with a mistake, the one with the smallest number is told, so a program says the same on every computer. */
#include "inside.h"
#include <stdlib.h>

enum { MOST_THREADS = 64, WORTH_IT = 200000 };            /* nanoseconds: as long as it takes to start a few */
typedef struct Work {
    Frame *from; const Instr *x; Function *g;
    const Type *each; Cell *out;
    int64_t first; long long n;
    long long next, step, wrong;                          /* the next pass that nobody has; how many to take at once; the first pass that stopped */
    size_t room;                                          /* how much the lists of one pass may take, or 0 */
    long long steps; bool metered;
} Work;
typedef struct Worker { Work *w; void *thread; long long wrong, steps; Buf why, said; } Worker;

/* ---- before several threads look at the same things: whatever would be worked out on the first use is worked out now */
static void ready_type(const Type *t, int deep) {
    if (t->shared || deep > 64) return;
    run_cells(t);
    run_each(t);
    core_holds(t);
    if (!t->arrow) ((Type *)t)->shared = true; /* one that stands for functions can still get more of them */
    if (t->kind == T_ARRAY) ready_type(t->elem, deep + 1);
    if (t->kind == T_STRUCT || t->kind == T_CHOICE)
        for (int i = 0; i < t->nfield; i++) ready_type(t->ftype[i], deep + 1);
}
static void ready(Run *r, Function *f);
static void ready_in(Run *r, const Block *b) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        if (x->out) ready_type(x->out->type, 0);
        if (x->type) ready_type(x->type, 0);
        for (int k = 0; k < x->narg; k++) ready_type(x->arg[k].type, 0);
        if (x->kind == I_LET || x->kind == I_CALL) {
            if (x->op == O_CALL || x->op == O_EACH) ready(r, x->callee);
            if (x->op == O_DATA) run_data(r, x->data);
            if (x->op == O_TO_BYTES || x->op == O_FROM_BYTES) {
                c_size(r->m->ly->arena, is_list(x->type) ? x->type->elem : x->type);
                c_size(r->m->ly->arena, is_list(x->arg[0].type) ? x->arg[0].type->elem : x->arg[0].type);
            }
        }
        ready_in(r, x->yes);
        ready_in(r, x->no);
        for (int k = 0; k < x->narm; k++) {
            if (x->bind[k]) ready_type(x->bind[k]->type, 0);
            ready_in(r, x->arm[k]);
        }
    }
}
static void ready(Run *r, Function *f) {
    if (f->library || !f->done) return;
    Plan *p = run_plan(r, f);
    if (p->shared) return;
    p->shared = true;
    for (int i = 0; i < f->nparam; i++) ready_type(f->param[i].v->type, 0);
    ready_type(f->ret, 0);
    ready_in(r, f->body);
}

/* ---- one thread, or the one that asked */
typedef struct { Plan p; Frame f; Instr call; Cell *given; long long at, end; } Desk;
static void work(Worker *me, long long enough) { /* enough: go back after so many nanoseconds, or 0: until all is done */
    Work *const w = me->w;
    Run *const r = w->from->r;
    Run *const q = run_begin(r->m, &me->said, &me->why, me->steps);
    if (!q) {
        me->wrong = __atomic_load_n(&w->next, __ATOMIC_RELAXED);
        goto stopped;
    }
    q->quiet = true;
    q->worker = enough == 0 || r->worker;
    q->most = w->room;
    q->file = w->from->f->away ? r->file : w->from->f->file;
    q->line = w->from->f->away ? r->line : w->x->line;
    long long *const metered = run_meter;
    if (w->metered) run_meter = &q->steps;
    Arena *const a = run_borrow(q);
    Desk *const d = arena_get(a, sizeof *d);
    const int n = w->g->nparam;
    Value *const v = arena_get(a, ((size_t)n + 1) * sizeof *v);
    d->p.at = arena_get(a, ((size_t)n + 1) * sizeof(int));
    d->call = (Instr){.kind = I_CALL, .op = O_CALL, .callee = w->g, .narg = n, .line = w->x->line, .arg = arena_get(a, ((size_t)n + 1) * sizeof(Atom))};
    for (int i = 0; i < n; i++) {
        v[i] = (Value){.name = "", .type = w->g->param[i].v->type, .id = i};
        run_place(&d->p, &v[i]);
        d->call.arg[i] = (Atom){.kind = A_VALUE, .type = v[i].type, .v = &v[i]};
    }
    d->f = (Frame){.r = q, .p = &d->p, .c = arena_get(a, ((size_t)d->p.size + 1) * sizeof(Cell)), .f = w->from->f, .mark = q->top};
    for (int i = 1; i < n; i++) {
        Cell few;
        memcpy(d->f.c + d->p.at[i], run_value(w->from, &w->x->arg[i + 1], &few), (size_t)run_cells(v[i].type) * sizeof few);
    }
    d->given = arena_get(a, ((size_t)run_cells(w->each) + 1) * sizeof(Cell));
    if (setjmp(q->stop)) {
        run_let_go(q);
        me->wrong = d->at;
    } else {
        const int64_t began = enough ? sys_clock() : 0;
        for (;;) {
            d->at = __atomic_fetch_add(&w->next, w->step, __ATOMIC_RELAXED);
            d->end = d->at + w->step < w->n ? d->at + w->step : w->n;
            if (d->at >= w->n || d->at > __atomic_load_n(&w->wrong, __ATOMIC_RELAXED)) break;
            for (; d->at < d->end; d->at++) {
                Cell *const mark = q->top;
                d->f.c[d->p.at[0]].u = (uint64_t)w->first + (uint64_t)d->at;
                run_invoke(q, w->g, &d->call, &d->f, d->given);
                run_own(w->each, d->given);
                run_put(w->each, d->given, run_nth(w->each, &(Cell){.p = w->out}, d->at));
                q->top = mark;
            }
            if (enough && sys_clock() - began > enough) break;
        }
    }
    me->steps = q->steps;
    run_meter = metered;
    run_end(q);
stopped:
    for (long long was = __atomic_load_n(&w->wrong, __ATOMIC_RELAXED); me->wrong < was;)
        if (__atomic_compare_exchange_n(&w->wrong, &was, me->wrong, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) break;
}
static void thread(void *me) {
    work(me, 0);
    run_thread_over();
}
static void drop_all(const Type *t, Cell *list) {
    if (core_holds(t))
        for (long long i = 0; i < list[1].i; i++) run_drop(t, (Cell *)(void *)run_nth(t, list, i));
}
void run_together(Frame *f, const Instr *x, Cell *o) {
    Run *const r = f->r;
    Cell ta, tb;
    const Cell *a = run_value(f, &x->arg[0], &ta), *b = run_value(f, &x->arg[1], &tb);
    const bool any = is_signed(x->arg[0].type) ? a->i <= b->i : a->u <= b->u;
    uint64_t many = any ? b->u - a->u : 0; /* right for every two numbers, also where the difference is no i64 */
    if (any && x->slot && !++many) many = UINT64_MAX;
    const Type *const t = x->type->elem;
    Cell list[2] = {{.p = many > INT64_MAX / 16 ? NULL : run_take_list(r, t, (long long)many)}, {.i = (long long)many}};
    if (!list[0].p) run_trap(r, f->f, x, false);
    const long long n = list[1].i;
    if (!n) {
        memcpy(o, list, sizeof list);
        return;
    }
    if (core_holds(t)) memset(list[0].p, 0, (size_t)n * (size_t)run_each(t)); /* so that what is not there yet can be let go */
    Work w = {.from = f, .x = x, .g = x->callee, .each = t, .out = list[0].p, .first = a->i, .n = n, .step = 1, .wrong = INT64_MAX,
              .room = run_left(r), .steps = r->steps, .metered = run_meter != NULL};
    const bool here = r->steps || r->worker; /* counted steps, and a loop inside a pass, stay on this thread */
    Worker few[1] = {{.w = &w, .wrong = INT64_MAX, .steps = r->steps}}, *all = few;
    int threads = 1;
    work(few, here ? INT64_MAX : WORTH_IT);
    r->steps = few->steps;
    if (!here && w.next < n && w.wrong == INT64_MAX) {
        threads = sys_cores();
        if (threads > MOST_THREADS) threads = MOST_THREADS;
        if (threads > n - w.next) threads = (int)(n - w.next);
        ready(r, x->callee);
        ready_type(x->type, 0);
        all = threads > 1 ? calloc((size_t)threads, sizeof *all) : NULL;
        if (!all) all = few, threads = 1;
        w.step = (n - w.next) / (16LL * threads) + 1;
        for (int i = 0; i < threads; i++) all[i] = (Worker){.w = &w, .wrong = INT64_MAX};
        for (int i = 1; i < threads; i++) all[i].thread = sys_thread(thread, &all[i]); /* if there are no more, the others do it */
        work(&all[0], 0);
        for (int i = 1; i < threads; i++)
            if (all[i].thread) sys_join(all[i].thread);
    }
    Buf why = {0};
    for (int i = 0; i < threads; i++) {
        if (w.wrong != INT64_MAX && all[i].wrong == w.wrong && !why.len) buf_add(&why, all[i].why.data ? all[i].why.data : "", all[i].why.len);
        buf_free(&all[i].why);
        buf_free(&all[i].said);
    }
    if (all != few) free(all);
    if (w.wrong != INT64_MAX) {
        drop_all(t, list);
        const char *say = arena_text(run_borrow(r), why.data ? why.data : "", why.len);
        buf_free(&why);
        run_stop(r, "%s", say);
    }
    if (core_holds(t)) { /* from memory of their own to the list stack, like everything that a function gives */
        long long k = 0;
        for (long long i = 0; i < n; i++) k += run_lists_size(t, (Cell *)(void *)run_nth(t, list, i));
        Cell *to = run_take(r, k);
        if (!to) {
            drop_all(t, list);
            run_trap(r, f->f, x, false);
        }
        Cell room[32], *was = run_cells(t) <= 32 ? room : malloc((size_t)run_each(t));
        for (long long i = 0; i < n && was; i++) {
            Cell *c = (Cell *)(void *)run_nth(t, list, i);
            memcpy(was, c, (size_t)run_each(t));
            run_lists_move(t, c, &to);
            run_drop(t, was);
        }
        if (was != room) free(was);
        if (!was) run_trap(r, f->f, x, false);
    }
    memcpy(o, list, sizeof list);
}
