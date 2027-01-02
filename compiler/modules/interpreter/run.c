/* The interpreter for Core: it goes through the instructions one by one. This is the plain statement of what Core means, and
   anything else that runs Core, such as machine code, must do the same. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

typedef enum { NEXT, BROKE, AGAIN, GAVE, LEFT } Flow; /* how a block ended */

/* The computer has a stack of its own, and a program that fills it would end with a crash. So everything that calls itself looks first. */
void run_too_deep(Run *r, const char *file, int line) {
    if (file) run_stop(r, "%s:%d: this is nested deeper than this computer has room for", file, line);
    run_stop(r, "a value in this program is nested deeper than this computer has room for");
}
Arena *run_borrow(Run *r) { return r->borrowed = arena_new(); }
void run_give_back(Run *r) {
    if (r->borrowed) arena_free(r->borrowed);
    r->borrowed = NULL;
}
void run_called(Run *r, const Function *f) {
    /* A mistake often shows up inside of Lily's library, but the line that can be changed is the one that called it. So that comes first. */
    const Buf *b = r->failure;
    size_t n = strlen(f->file), k = n + 1;
    if (!f->away || !r->file || !b->data) return;
    if (b->len <= k || strncmp(b->data, f->file, n) || b->data[n] != ':') {
        buf_fmt(r->failure, "\n  last called from %s:%d", r->file, r->line);
        return;
    }
    while (k < b->len && b->data[k] >= '0' && b->data[k] <= '9') k++;
    Buf say = {0};
    buf_fmt(&say, "%s:%d%s\n  (%.*s is where this came up)", r->file, r->line, b->data + k, (int)k, b->data);
    buf_free(r->failure);
    *r->failure = say;
}
#define SAY_WHY                                                                                                        \
    {                                                                                                                  \
        char s[1200];                                                                                                  \
        va_list a;                                                                                                     \
        va_start(a, fmt);                                                                                              \
        vsnprintf(s, sizeof s, fmt, a);                                                                                \
        va_end(a);                                                                                                     \
        buf_fmt(r->failure, "%s", s);                                                                                  \
    }
void run_stop(Run *r, const char *fmt, ...) { SAY_WHY longjmp(r->stop, 1); }
void run_stop_in(Run *r, const Function *f, const char *fmt, ...) {
    SAY_WHY run_called(r, f);
    longjmp(r->stop, 1);
}
#undef SAY_WHY
void run_trap(Run *r, const Function *f, const Instr *x, bool zero) {
    core_trap(r->failure, f->file, x, zero);
    run_called(r, f);
    longjmp(r->stop, 1);
}
static void step(Run *r) {
    if (r->steps && !--r->steps)
        run_stop(r, run_meter ? "it takes too long, or too much memory, to work out here"
                              : "stopped: the program took more steps than it was given");
}

/* Everything that was laid down after 'to' is gone. The checked build also writes nonsense over it, so that whoever still looks there is found. */
static inline void release(Run *r, Cell *to) {
#ifdef LILY_SPOIL
    for (Cell *c = to; c < r->top; c++) c->u = 0x7ABADBADBADBAD00u;
#endif
    r->top = to;
}
static inline void back_to(Run *r, Mark to) {
    release(r, to.top);
    if (r->npool > to.pool) run_pool_down(r, to.pool);
}

/* The next two need room of their own. They are apart from block, which calls itself and so has to stay small. */
static __attribute__((noinline)) void let_owner(Frame *f, const Instr *x, Cell *o) {
    Run *r = f->r;
    int n = run_cells(x->out->type);
    const Mark mark = run_mark(r);
    Cell few[32], *now = n <= 32 ? few : run_aside(r, n);
    run_operation(f, x, now);
    r->spare = (long long)((r->top - mark.top) * (ptrdiff_t)sizeof *now); /* nobody would make it twice on a small machine */
    run_replace(r, x->out->type, now, o);
    r->spare = 0;
    back_to(r, mark); /* o has them now */
}
static __attribute__((noinline)) void add_one(Frame *f, const Instr *x) {
    Run *r = f->r;
    const Type *w = x->arg[1].type;
    const int cells = run_cells(w);
    Thing *xs = run_thing(run_reach(f, x, x->arg[0].v, x->path, x->npath).at);
    run_may_change(f, x, xs);
    Cell t, few[32], *mark = r->top, *now = cells <= 32 ? few : run_aside(r, cells);
    memcpy(now, run_value(f, &x->arg[1], &t), (size_t)cells * sizeof t);
    const long long n = xs->n;
    if ((n + 1) * run_each(w) > xs->room) run_grow(r, xs, w, n + 1);
    if (core_holds(w)) run_own(r, w, now);
    run_put(w, now, (char *)xs->at + n * run_each(w));
    xs->n = n + 1;
    r->top = mark;
}
static __attribute__((noinline)) void shorten(Frame *f, const Instr *x, long long n) {
    Run *r = f->r;
    Thing *xs = run_thing(run_reach(f, x, x->arg[0].v, x->path, x->npath).at);
    run_may_change(f, x, xs);
    if (n < 0 || n > xs->n) run_trap(r, f->f, x, false);
    const Type *w = xs->t->elem;
    const long long was = xs->n;
    xs->n = n;
    for (long long i = n, k = run_cells(w); core_holds(w) && i < was; i++) {
        run_drop(r, w, (Cell *)xs->at + i * k);
        memset((Cell *)xs->at + i * k, 0, (size_t)k * sizeof(Cell));
    }
}

static Flow block(Frame *f, const Block *b) {
    if (run_low(f->r)) run_too_deep(f->r, f->f->file, b->n ? b->at[0]->line : f->f->line);
    Mark now = run_mark(f->r), before = now, earlier; /* how far everything went when this instruction began, and the two before it */
    for (int k = 0; k < b->n; k++) {
        const Instr *x = b->at[k];
        Cell t;
        Run *r = f->r;
        earlier = before;
        before = now;
        now = run_mark(r);
        step(r);
        r->doing = x;
        switch (x->kind) {
        case I_LET: {
            Cell *o = f->c + f->p->at[x->out->id];
            if (!core_owns(x->out)) {
                run_operation(f, x, o);
                break;
            }
            if (x->op == O_LATER) { /* what it had in the last pass of a loop goes now, so that there is never room for two */
                run_drop(r, x->out->type, o);
                memset(o, 0, (size_t)run_cells(x->out->type) * sizeof *o);
                break;
            }
            let_owner(f, x, o);
            break;
        }
        case I_CALL: run_operation(f, x, NULL); break;
        case I_SET:
            if (x->slot == 2) before = earlier;
            if (x->slot) r->spare = (long long)((r->top - before.top) * (ptrdiff_t)sizeof t);
            run_replace(r, x->out->type, run_value(f, x->arg, &t), f->c + f->p->at[x->out->id]);
            r->spare = 0;
            if (x->slot) back_to(r, now = before); /* see used_once in frames.c */
            break;
        case I_SETFIELD: {
            const Cell *v = run_value(f, x->arg, &t);
            run_change(r, x->arg[0].type, v, run_reach(f, x, x->out, x->path, x->npath));
            break;
        }
        case I_STORE: {
            const Value *v = x->arg[0].v;
            const Type *w = x->arg[2].type;
            Cell *xs = run_reach(f, x, v, x->path, x->npath).at;
            const Type *lists = run_type_at(v->type, x->path, x->npath);
            run_may_change(f, x, run_thing(xs));
            char *at = run_element(f, x, lists, xs, &x->arg[1]);
            run_change(r, w, run_value(f, &x->arg[2], &t), (Spot){at, run_tight(w)});
            break;
        }
        case I_ADD: add_one(f, x); break;
        case I_SHORTEN: shorten(f, x, run_value(f, &x->arg[1], &t)->i); break;
        case I_IF: {
            Flow w = run_value(f, x->arg, &t)->b ? block(f, x->yes) : x->no ? block(f, x->no) : NEXT;
            if (w != NEXT) return w;
            break;
        }
        case I_LOOP:
            for (const Mark mark = run_mark(r);; back_to(r, mark)) {
                if (sys_stopped) run_stop(r, "%s:%d: stopped, because you pressed Ctrl+C", f->f->file, x->line);
                step(r);
                Flow w = block(f, x->yes);
                if (w == GAVE || w == LEFT) return w;
                if (w == BROKE) break;
            }
            break;
        case I_BLOCK: {
            Flow w = block(f, x->yes);
            if (w == LEFT && r->to == x) break;
            if (w != NEXT) return w;
            break;
        }
        case I_LEAVE: r->to = x->to; return LEFT;
        case I_MATCH: {
            const Cell *c = run_value(f, x->arg, &t);
            int i = (int)c->i;
            const Block *a = x->arm[i];
            if (a && x->bind[i])
                memmove(f->c + f->p->at[x->bind[i]->id], c + 1, (size_t)run_cells(x->bind[i]->type) * sizeof t);
            Flow w = block(f, a ? a : x->no);
            if (w != NEXT) return w;
            break;
        }
        case I_TRAIL:
            if (x->slot == TRAIL_HOLD) r->held++;
            else if (x->slot == TRAIL_RESUME) r->held--;
            else if (!r->held) {
                if (x->slot == TRAIL_START) r->trails = 0;
                if (r->trails < TRAIL_SHOWN) r->trail[r->trails] = x->text;
                r->trails++;
            }
            break;
        case I_DIVERT: r->divert = true; break;
        case I_GATHER:
            if (r->gathers == DEEPEST_TEXT)
                run_stop(r, "%s:%d: text is being built inside text inside text, deeper than I can follow", f->f->file,
                         x->line);
            r->began[r->gathers++] = r->words.len;
            break;
        case I_NAMES: run_names(f, x); break;
        case I_STOP:
            if (x->slot == STOP_MISTAKE) {
                run_called(r, f->f);
                longjmp(r->stop, 1);
            }
            for (int i = 0; i < r->trails && i < TRAIL_SHOWN; i++) buf_fmt(r->failure, "\n  %s", r->trail[i]);
            if (r->trails > TRAIL_SHOWN) buf_fmt(r->failure, "\n  and %d more steps", r->trails - TRAIL_SHOWN);
            longjmp(r->stop, 1);
        case I_BREAK: return BROKE;
        case I_CONTINUE: return AGAIN;
        case I_RETURN:
            if (x->narg && core_holds(f->f->ret)) { /* its things are held until the pool of the caller has them, and its texts go down to where the caller keeps its own */
                const Type *w = f->f->ret;
                memmove(f->result, run_value(f, x->arg, &t), (size_t)run_cells(w) * sizeof t);
                run_hand_up(r, w, f->result, false);
                long long n = run_texts(w, f->result);
                Cell *to = f->mark.top;
                if (n && !is_text(w)) { /* several: first out of the way */
                    to = run_take(r, n);
                    if (!to || n > r->end - f->mark.top) run_stop(r, "%s:%d: no room left for lists", f->f->file, x->line);
                    run_texts_move(w, f->result, &to);
                    to = f->mark.top;
                }
                if (to + n > r->top && !run_take(r, to + n - r->top)) run_stop(r, "%s:%d: no room left for lists", f->f->file, x->line);
                run_texts_move(w, f->result, &to);
                release(r, to);
                return GAVE;
            }
            if (x->narg) memmove(f->result, run_value(f, x->arg, &t), (size_t)run_cells(f->f->ret) * sizeof t);
            return GAVE;
        case I_CHECK:
            if (!run_value(f, x->arg, &t)->b) run_trap(r, f->f, x, false);
            break;
        case I_WRITE: run_write(f, x); break;
        }
    }
    return NEXT;
}
/* A function becomes Core when a program first gets to it. A mistake in its lines is only seen then, and stops the program there. */
static void lower_now(Run *r, Function *g) {
    Ly *const ly = r->m->ly;
    jmp_buf outer;
    memcpy(&outer, &ly->escape, sizeof outer);
    const bool failed = setjmp(ly->escape);
    if (!failed) program_need(r->m, g);
    memcpy(&ly->escape, &outer, sizeof outer);
    if (!failed) return;
    ly_tell(ly, r->failure);
    longjmp(r->stop, 1);
}
void run_invoke(Run *r, Function *g, const Instr *x, Frame *from, Cell *result) {
    if (run_low(r)) run_too_deep(r, g->file, g->line);
    Spot lent[g->nparam + 1]; /* vars handed over to be changed: they move in here, and back at the end */
    for (int i = 0; i < g->nparam; i++)
        lent[i] = g->param[i].v->lent
                      ? run_reach(from, x, x->arg[i].v, x->in ? x->in[i].path : NULL, x->in ? x->in[i].npath : 0)
                      : (Spot){NULL, false};
    if (sys_stopped) run_stop(r, "%s:%d: stopped, because you pressed Ctrl+C", g->file, g->line);
    if (g->library) {
        run_foreign(r, g, x, from, result);
        return;
    }
    if (!g->done && g->waiting) lower_now(r, g);
    if (!g->done) run_stop(r, "'%s' is needed before it is complete", g->name);
    if (r->depth++ == DEEPEST_CALL) {
        r->depth--;
        run_stop(r, "%s:%d: '%s' calls itself too many times", g->file, g->line, g->name);
    }
    if (from && g->away && !from->f->away) {
        r->file = from->f->file;
        r->line = x->line;
    }
    Plan *p = run_plan(r, g);
    Arena *a = r->live[r->depth - 1] = arena_new();
    Cell t;
    Frame f = {r, p, arena_get(a, ((size_t)p->size + 1) * sizeof(Cell)), result, g, run_mark(r)};
    r->cells[r->depth - 1] = f.c;
    r->plans[r->depth - 1] = p;
    r->fn[r->depth - 1] = g;
    for (int i = 0; i < g->nparam; i++) {
        const Param *q = &g->param[i];
        size_t k = (size_t)run_cells(q->v->type) * sizeof t;
        const Cell *v = lent[i].at ? lent[i].at : run_value(from, &x->arg[i], &t);
        if (lent[i].tight) run_get(q->v->type, v, f.c + p->at[q->v->id]);
        else memmove(f.c + p->at[q->v->id], v, k);
        if (q->v->lent && core_holds(q->v->type)) /* the caller's own stays as it is until the end */
            run_hold(r, q->v->type, f.c + p->at[q->v->id]);
        v = f.c + p->at[q->v->id];
        if (!is_list(q->v->type)) continue;
        const long long n = run_thing(v)->n;
        bool wrong = q->fixed >= 0 && n != q->fixed;
        if (q->size) {
            bool again = false;
            for (int j = 0; j < i; j++) again |= g->param[j].size == q->size;
            if (again) wrong |= f.c[p->at[q->size->id]].i != n;
            else f.c[p->at[q->size->id]].i = n;
        }
        if (wrong) {
            core_sizes(r->failure, g->file, g, q, false);
            run_called(r, g);
            longjmp(r->stop, 1);
        }
        for (int j = 0; j < g->nparam && g->proven && q->v->var; j++) /* what is proven about one list relies on it */
            if (j != i && is_list(g->param[j].v->type) && run_value(from, &x->arg[j], &t)->p == v->p)
                run_stop_in(r, g, "%s:%d: '%s' and '%s' are the same list here, and %s is proven only for two different ones; give it copy(...) of one of them",
                            g->file, g->line, q->v->name, g->param[j].v->name, g->name);
    }
    const bool quiet = r->quiet;
    if (g->voice != AS_ITS_CALLER) r->quiet = g->voice == MAY_NOT_WRITE;
    block(&f, g->body);
    r->quiet = quiet;
    for (int i = 0; i < g->nparam; i++)
        if (g->param[i].v->lent) { /* the place is looked for again, because a list on the way may lie somewhere else by now */
            const Type *w = g->param[i].v->type;
            const Spot at = x->in && x->in[i].npath ? run_reach(from, x, x->arg[i].v, x->in[i].path, x->in[i].npath) : lent[i];
            run_change(r, w, f.c + p->at[g->param[i].v->id], at);
            run_drop(r, w, f.c + p->at[g->param[i].v->id]);
        }
    for (int i = 0; i < p->nowns; i++) run_drop(r, p->owns[i]->type, f.c + p->at[p->owns[i]->id]);
    if (r->npool > f.mark.pool) run_pool_down(r, f.mark.pool);
    if (!core_holds(g->ret)) release(r, f.mark.top);
    else run_hand_up(r, g->ret, result, true);
    arena_free(a);
    r->live[--r->depth] = NULL;
}
void run_let_go(Run *r) { /* after a stop: every frame still has its own */
    for (int i = 0; i <= DEEPEST_CALL; i++)
        if (r->live[i]) {
            const Plan *p = r->plans[i];
            const Function *g = r->fn[i];
            for (int k = 0; k < p->nowns; k++) run_drop(r, p->owns[k]->type, r->cells[i] + p->at[p->owns[k]->id]);
            for (int k = 0; k < g->nparam; k++)
                if (g->param[k].v->lent) run_drop(r, g->param[k].v->type, r->cells[i] + p->at[g->param[k].v->id]);
            arena_free(r->live[i]);
        }
}
/* ---- starting and stopping. The list stack is set aside once for each thread. A program that another one started, as the conversation does, puts
   its lists after the ones of that other program. */
PER_THREAD Run *run_now;
static PER_THREAD Cell *stack, *used;
static PER_THREAD size_t room;
static void out_of_memory(void) { run_stop(run_now, "the computer has run out of memory"); }
Run *run_begin(Core *m, Buf *into, Buf *failure, long long steps) {
    if (!stack) room = (size_t)1 << (sizeof(void *) > 4 ? 36 : 28);
    Run *r = stack || (used = stack = sys_space(&room)) ? calloc(1, sizeof *r) : NULL;
    if (!r) {
        buf_fmt(failure, "the computer has no memory left for lists");
        return NULL;
    }
    r->m = m;
    r->into = into;
    r->failure = failure;
    r->steps = steps;
    r->before = run_now;
    r->top = run_now ? run_now->top : stack;
    r->base = stack;
    r->start = r->top;
    r->end = stack + room / sizeof(Cell);
    r->used = &used;
    const char *end = sys_stack_end();
    r->floor = end ? end + STACK_KEPT : NULL;
    if (!__atomic_load_n(&run_most, __ATOMIC_RELAXED)) { /* three quarters of what the computer has, so it stays usable */
        size_t all = sys_memory();
        size_t most = all ? all / 4 * 3 : SIZE_MAX / 2;
        __atomic_store_n(&run_most, most, __ATOMIC_RELAXED);
    }
    r->asked_before = ly_no_memory;
    ly_no_memory = out_of_memory;
    run_now = r;
    r->context_before = context_enter(m->context);
    r->most = (size_t)ly_target->memory;
    run_begin_things(r);
    return r;
}
void run_end(Run *r) {
    run_end_things(r);
    run_give_back(r);
    run_now = (Run *)(uintptr_t)r->before;
    context_enter(r->context_before);
    ly_no_memory = r->asked_before;
    buf_free(&r->words);
    free(r);
}

void run_thread_over(void) {
    if (stack) sys_space_gone(stack, room);
    stack = used = NULL;
    run_thread_things_over();
}
static int run(Core *m, Buf *into, Buf *failure, long long max_steps) {
    if (!m->entry) {
        buf_fmt(failure,
                "%s only defines things, so there is nothing to run yet; a line such as print(...) at the left edge "
                "will do",
                m->ly->file);
        return 1;
    }
    Run *const r = run_begin(m, into, failure, max_steps);
    if (!r) return 1;
    volatile int code = 1;
    long long *const metered = run_meter;
    run_meter = NULL;
    if (setjmp(r->stop)) run_let_go(r);
    else {
        run_invoke(r, m->entry, NULL, NULL, NULL);
        code = 0;
    }
    run_meter = metered;
    run_end(r);
    return code;
}
/* while compiling: what it prints goes nowhere, and every step is counted */
static Data *value(Core *m, Function *f, Buf *failure, long long *steps_left) {
    static PER_THREAD Buf said;
    said.len = 0;
    Run *const r = run_begin(m, &said, failure, *steps_left);
    if (!r) return NULL;
    Cell *const out = arena_get(m->ly->arena, ((size_t)run_cells(f->ret) + 1) * sizeof *out);
    volatile bool ok = false;
    Data *volatile kept = NULL;
    run_meter = &r->steps;
    r->most = 0; /* this happens here, and not in the context */
    if (setjmp(r->stop)) run_let_go(r);
    else {
        run_invoke(r, f, NULL, NULL, out);
        *steps_left = r->steps;
        kept = run_kept(m->ly->arena, f->ret, out);
        ok = true;
    }
    run_meter = NULL;
    run_end(r);
    if (!ok) return NULL;
    if (said.len) {
        buf_fmt(failure, "it prints, and nobody can see that while compiling");
        return NULL;
    }
    return kept;
}
const Runner interpreter = {run, value};
