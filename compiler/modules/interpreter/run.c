/* The interpreter for Core: it goes through the instructions one by one. This is the plain statement of what Core means, and
   anything else that runs Core, such as machine code, must do the same. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

enum { MOST_LONG = 1 << 30 }; /* elements in a list that grows: 64-bit places of any element stay in reach */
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

/* The next two need room of their own. They are apart from block, which calls itself and so has to stay small. */
static __attribute__((noinline)) void let_owner(Frame *f, const Instr *x, Cell *o) {
    Run *r = f->r;
    int n = run_cells(x->out->type);
    Cell few[32], *mark = r->top, *now = n <= 32 ? few : run_aside(r, n);
    run_operation(f, x, now);
    run_replace(x->out->type, now, o);
    if (n > 32) r->top = mark; /* o has lists of its own now */
}
static __attribute__((noinline)) void add_one(Frame *f, const Instr *x) {
    Run *r = f->r;
    const Type *w = x->arg[1].type;
    int each = run_cells(w);
    Cell *xs = run_reach(f, x, x->arg[0].v, x->path, x->npath);
    Cell t, few[32], *mark = r->top, *now = each <= 32 ? few : run_aside(r, each);
    memcpy(now, run_value(f, &x->arg[1], &t), (size_t)each * sizeof t);
    if (core_holds(w)) run_own(w, now);
    long long n = xs[1].i;
    if (!xs[0].p || (n + 1) * each > xs[0].p[-1].i) { /* the cell in front says how much fits */
        if (n > MOST_LONG / each) run_stop(r, "no room left for lists");
        xs[0].p = run_memory(xs[0].p ? xs[0].p - 1 : NULL, (n < 2 ? 4 : 2 * n) * each) + 1;
    }
    memcpy(xs[0].p + n * each, now, (size_t)each * sizeof t);
    xs[1].i = n + 1;
    r->top = mark;
}

static Flow block(Frame *f, const Block *b) {
    if (run_low(f->r)) run_too_deep(f->r, f->f->file, b->n ? b->at[0]->line : f->f->line);
    for (int k = 0; k < b->n; k++) {
        const Instr *x = b->at[k];
        Cell t;
        Run *r = f->r;
        step(r);
        switch (x->kind) {
        case I_LET: {
            Cell *o = f->c + f->p->at[x->out->id];
            const Type *w = x->out->type;
            if (!core_owns(x->out)) {
                run_operation(f, x, o);
                break;
            }
            if (x->op == O_LATER) break;
            if (x->op == O_ROOM) {
                run_drop(w, o);
                run_operation(f, x, o);
                break;
            }
            let_owner(f, x, o);
            break;
        }
        case I_CALL: run_operation(f, x, NULL); break;
        case I_SET: run_replace(x->out->type, run_value(f, x->arg, &t), f->c + f->p->at[x->out->id]); break;
        case I_SETFIELD: {
            const Cell *v = run_value(f, x->arg, &t);
            run_replace(x->arg[0].type, v, run_reach(f, x, x->out, x->path, x->npath));
            break;
        }
        case I_STORE: {
            const Value *v = x->arg[0].v;
            Cell *xs = run_reach(f, x, v, x->path, x->npath);
            run_replace(x->arg[2].type, run_value(f, &x->arg[2], &t),
                        run_element(f, x, run_type_at(v->type, x->path, x->npath), xs, &x->arg[1]));
            break;
        }
        case I_ADD: add_one(f, x); break;
        case I_SHORTEN: {
            long long n = run_value(f, &x->arg[1], &t)->i;
            Cell *xs = run_reach(f, x, x->arg[0].v, x->path, x->npath);
            if (n < 0 || n > xs[1].i) run_trap(r, f->f, x, false);
            const Type *w = run_type_at(x->arg[0].v->type, x->path, x->npath)->elem;
            int each = run_cells(w);
            for (long long i = n; core_holds(w) && i < xs[1].i; i++) run_drop(w, xs[0].p + i * each);
            xs[1].i = n;
            break;
        }
        case I_IF: {
            Flow w = run_value(f, x->arg, &t)->b ? block(f, x->yes) : x->no ? block(f, x->no) : NEXT;
            if (w != NEXT) return w;
            break;
        }
        case I_LOOP:
            for (Cell *mark = r->top;; release(r, mark)) {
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
            if (x->narg && f->f->ret->kind == T_ARRAY &&
                !core_holds(f->f->ret->elem)) { /* copied once, to where the caller keeps its own */
                const Cell *v = run_value(f, x->arg, &t);
                int each = run_cells(f->f->ret->elem);
                long long n = v[1].i;
                if (n > (r->end - f->mark) / each) run_stop(r, "%s:%d: no room left for lists", f->f->file, x->line);
                Cell *from = v[0].p;
                r->top = f->mark;
                if (!run_take(r, n, each)) run_stop(r, "%s:%d: no room left for lists", f->f->file, x->line);
                if (n) memmove(f->mark, from, (size_t)n * (size_t)each * sizeof t);
                f->result[0].p = f->mark;
                f->result[1].i = n;
                return GAVE;
            }
            if (x->narg && core_holds(f->f->ret)) {
                memmove(f->result, run_value(f, x->arg, &t), (size_t)run_cells(f->f->ret) * sizeof t);
                long long n = run_lists_size(f->f->ret, f->result);
                Cell *to = run_take(r, n, 1);
                if (!to || n > r->end - f->mark) run_stop(r, "%s:%d: no room left for lists", f->f->file, x->line);
                run_lists_move(f->f->ret, f->result, &to);
                to = f->mark;
                run_lists_move(f->f->ret, f->result, &to);
                release(r, to);
                return GAVE; /* first out of the way, then down to where the caller keeps its own */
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
void run_invoke(Run *r, Function *g, const Instr *x, Frame *from, Cell *result) {
    if (run_low(r)) run_too_deep(r, g->file, g->line);
    Cell *lent[g->nparam + 1]; /* vars handed over to be changed: they move in here, and back at the end */
    for (int i = 0; i < g->nparam; i++)
        lent[i] = g->param[i].v->var
                      ? run_reach(from, x, x->arg[i].v, x->in ? x->in[i].path : NULL, x->in ? x->in[i].npath : 0)
                      : NULL;
    if (sys_stopped) run_stop(r, "%s:%d: stopped, because you pressed Ctrl+C", g->file, g->line);
    if (g->library) {
        run_foreign(r, g, x, from, result);
        return;
    }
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
    Frame f = {r, p, arena_get(a, ((size_t)p->size + 1) * sizeof(Cell)), result, g, r->top};
    r->cells[r->depth - 1] = f.c;
    r->plans[r->depth - 1] = p;
    r->fn[r->depth - 1] = g;
    for (int i = 0; i < g->nparam; i++) {
        const Param *q = &g->param[i];
        size_t k = (size_t)run_cells(q->v->type) * sizeof t;
        const Cell *v = lent[i] ? lent[i] : run_value(from, &x->arg[i], &t);
        memmove(f.c + p->at[q->v->id], v, k);
        if (q->v->lent && core_holds(q->v->type)) memset(lent[i], 0, k);
        v = f.c + p->at[q->v->id];
        if (q->v->type->kind != T_ARRAY) continue;
        bool wrong = q->fixed >= 0 && v[1].i != q->fixed;
        if (q->size) {
            bool again = false;
            for (int j = 0; j < i; j++) again |= g->param[j].size == q->size;
            if (again) wrong |= f.c[p->at[q->size->id]].i != v[1].i;
            else f.c[p->at[q->size->id]].i = v[1].i;
        }
        if (wrong) {
            core_sizes(r->failure, g->file, g, q, false);
            run_called(r, g);
            longjmp(r->stop, 1);
        }
    }
    const bool quiet = r->quiet;
    if (g->voice != AS_ITS_CALLER) r->quiet = g->voice == MAY_NOT_WRITE;
    block(&f, g->body);
    r->quiet = quiet;
    if (!core_holds(g->ret)) release(r, f.mark);
    for (int i = 0; i < g->nparam; i++)
        if (g->param[i].v->lent)
            memcpy(lent[i], f.c + p->at[g->param[i].v->id], (size_t)run_cells(g->param[i].v->type) * sizeof t);
    for (int i = 0; i < p->nowns; i++) run_drop(p->owns[i]->type, f.c + p->at[p->owns[i]->id]);
    arena_free(a);
    r->live[--r->depth] = NULL;
}
void run_let_go(Run *r) { /* after a stop: every frame still has its own */
    for (int i = 0; i <= DEEPEST_CALL; i++)
        if (r->live[i]) {
            const Plan *p = r->plans[i];
            const Function *g = r->fn[i];
            for (int k = 0; k < p->nowns; k++) run_drop(p->owns[k]->type, r->cells[i] + p->at[p->owns[k]->id]);
            for (int k = 0; k < g->nparam; k++)
                if (g->param[k].v->lent) run_drop(g->param[k].v->type, r->cells[i] + p->at[g->param[k].v->id]);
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
    return r;
}
void run_end(Run *r) {
    run_give_back(r);
    run_now = (Run *)(uintptr_t)r->before;
    context_enter(r->context_before);
    ly_no_memory = r->asked_before;
    buf_free(&r->words);
    free(r);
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
    run_meter = &r->steps;
    if (setjmp(r->stop)) run_let_go(r);
    else {
        run_invoke(r, f, NULL, NULL, out);
        *steps_left = r->steps;
        ok = true;
    }
    run_meter = NULL;
    run_end(r);
    if (!ok) return NULL;
    if (said.len) {
        buf_fmt(failure, "it prints, and nobody can see that while compiling");
        return NULL;
    }
    return run_kept(m->ly->arena, f->ret, out);
}
const Runner interpreter = {run, value};
