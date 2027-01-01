/* The memory of lists. A list is two cells, where it is and how long. Most lie on the list stack, which goes back down when a
   function or a pass of a loop ends. One inside a `var` has memory of its own, so that it can grow. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

/* While compiling, copying and making lists costs steps too, so the limit also holds back time and memory. */
PER_THREAD long long *run_meter;
static void pay(long long n) {
    if (run_meter && *run_meter) *run_meter = *run_meter > n / 2 ? *run_meter - n / 2 : 1;
}
long long run_lists_size(const Type *t, const Cell *c) {
    if (!core_holds(t)) return 0;
    if (run_low(run_now)) run_too_deep(run_now, NULL, 0);
    if (t->kind == T_ARRAY) {
        int each = run_cells(t->elem);
        long long n = c[1].i * each;
        if (core_holds(t->elem))
            for (long long i = 0; i < c[1].i; i++) n += run_lists_size(t->elem, c[0].p + i * each);
        return n;
    }
    if (t->kind == T_CHOICE) return run_lists_size(t->ftype[c->i], c + 1);
    long long n = 0;
    for (int i = 0; i < t->nfield; i++) {
        n += run_lists_size(t->ftype[i], c);
        c += run_cells(t->ftype[i]);
    }
    return n;
}
/* ---- lists with memory of their own. All of it is counted, so a program that wants too much stops, and not the computer. */
size_t run_most;
static size_t owned; /* bytes, in all threads together */
static _Noreturn void no_room(void) {
    run_stop(run_now, "no room left: the lists of this program would take more than the %llu MB it may use",
             (unsigned long long)(run_most >> 20));
}
Cell *run_memory(Cell *had, long long n) {
    pay(n);
    size_t before = had ? ((size_t)had->i + 1) * sizeof *had : 0;
    if (n < 0 || (unsigned long long)n >= run_most / sizeof(Cell) ||
        __atomic_load_n(&owned, __ATOMIC_RELAXED) - before + ((size_t)n + 1) * sizeof(Cell) > run_most)
        no_room();
    Cell *p = realloc(had, ((size_t)n + 1) * sizeof *p);
    if (!p) no_room();
    __atomic_fetch_add(&owned, ((size_t)n + 1) * sizeof *p - before, __ATOMIC_RELAXED);
    p->i = n;
    return p;
}
void run_memory_free(Cell *p) {
    __atomic_fetch_sub(&owned, ((size_t)p->i + 1) * sizeof *p, __ATOMIC_RELAXED);
    free(p);
}
/* ---- going through all lists in a value: to move them to *to, to give each memory of its own, or to let them go.

   A value can be nested deeper than the stack of the computer allows. Moving and owning then stop the program. Letting go must never
   stop halfway, so what lies too deep waits in a row until the stack is free again. */
typedef enum { MOVE, OWN, DROP } What;
static PER_THREAD struct Later {
    const Type *t;
    Cell *list;
    long long n;
} *later;
static PER_THREAD size_t laters, later_room;
static PER_THREAD int dropping;
static bool put_off(const Type *t, Cell *list, long long n) {
    if (laters == later_room) {
        size_t room = later_room ? 2 * later_room : 64;
        struct Later *more = realloc(later, room * sizeof *more);
        if (!more) return false; /* then this memory stays taken, which hurts nobody */
        later = more;
        later_room = room;
    }
    later[laters++] = (struct Later){t, list, n};
    return true;
}
static void each_list(const Type *t, Cell *c, Cell **to, What what) {
    if (!core_holds(t)) return;
    if (t->kind == T_ARRAY) {
        int each = run_cells(t->elem);
        long long k = c[1].i, n = k * each;
        Cell *p = c[0].p;
        if (what == DROP && p && core_holds(t->elem) && run_low(run_now)) {
            put_off(t, p, k);
            return;
        }
        if (what != DROP && run_low(run_now)) run_too_deep(run_now, NULL, 0);
        if (what != DROP && sys_stopped) run_stop(run_now, "stopped, because you pressed Ctrl+C");
        if (what == MOVE) {
            if (n) memmove(*to, p, (size_t)n * sizeof *c);
            p = *to;
            *to += n;
        } else if (what == OWN) {
            if (!k) p = NULL;
            else {
                p = run_memory(NULL, n) + 1;
                memcpy(p, c[0].p, (size_t)n * sizeof *c);
            }
        }
        if (what != DROP) c[0].p = p;
        if (core_holds(t->elem))
            for (long long i = 0; i < k; i++) each_list(t->elem, p + i * each, to, what);
        if (what == DROP && p) run_memory_free(p - 1);
        return;
    }
    if (t->kind == T_CHOICE) {
        each_list(t->ftype[c->i], c + 1, to, what);
        return;
    }
    for (int i = 0; i < t->nfield; i++) {
        each_list(t->ftype[i], c, to, what);
        c += run_cells(t->ftype[i]);
    }
}
void run_lists_move(const Type *t, Cell *c, Cell **to) { each_list(t, c, to, MOVE); }
void run_own(const Type *t, Cell *c) { each_list(t, c, NULL, OWN); }
void run_drop(const Type *t, Cell *c) {
    dropping++;
    each_list(t, c, NULL, DROP);
    while (dropping == 1 && laters) {
        struct Later one = later[--laters];
        Cell list[2] = {{.p = one.list}, {.i = one.n}};
        each_list(one.t, list, NULL, DROP);
    }
    dropping--;
}
void run_replace(const Type *t, const Cell *v,
                 Cell *at) { /* the new one is copied before the old one goes, since it may be a part of it */
    size_t n = (size_t)run_cells(t);
    if (!core_holds(t)) {
        memmove(at, v, n * sizeof *v);
        return;
    }
    Run *r = run_now;
    Cell few[2 * 32], *mark = r->top, *was = n <= 32 ? few : run_aside(r, 2 * (long long)n), *now = was + n;
    memcpy(was, at, n * sizeof *was);
    memcpy(now, v, n * sizeof *now);
    run_own(t, now);
    memcpy(at, now, n * sizeof *now);
    run_drop(t, was);
    r->top = mark;
}
Cell *run_aside(Run *r, long long n) {
    Cell *p = run_take(r, n, 1);
    if (!p) run_stop(r, "no room left for lists");
    return p;
}
Cell *run_take(Run *r, long long n, int each) {
    if (n < 0 || n > (r->end - r->top) / each) return NULL;
    pay(n * each);
    if (r->steps == 1) return NULL;
    Cell *p = r->top;
    r->top += n * each;
    if (r->top > *r->used) {
        size_t k = (size_t)(r->top - *r->used) + (1 << 17), left = (size_t)(r->end - *r->used);
        if (k > left) k = left;
        if (r->top > r->end || owned + (size_t)(*r->used - r->base + (ptrdiff_t)k) * sizeof *p > run_most) return NULL;
        if (!sys_use(*r->used, k * sizeof *p)) return NULL;
        *r->used += k;
    }
    return p;
} /* Windows wants to be told before memory is used */
