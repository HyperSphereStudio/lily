/* The list stack. Everything whose end is known lies here, which today is every Text on its way: it goes back down when a function or a
   pass of a loop ends. What lives longer, and what is shared, is a thing: see things.c. */
#include "inside.h"
#include <string.h>

/* While compiling, copying and making lists costs steps too, so the limit also holds back time and memory. */
PER_THREAD long long *run_meter;
static void pay(long long n) {
    if (run_meter && *run_meter) *run_meter = *run_meter > n / 2 ? *run_meter - n / 2 : 1;
}
size_t run_most;
static size_t owned; /* bytes of things, in all threads together */
/* A context can say how much memory there is. A program for it that wants more stops here too, as it would there */
static long long used(const Run *r) { return (long long)((r->top - r->start) * (ptrdiff_t)sizeof(Cell)) + (r->own > 0 ? r->own : 0) - r->spare; }
static void within(Run *r, long long bytes) {
    if (!r->most || used(r) + bytes <= (long long)r->most) return;
    const Function *f = r->depth ? r->fn[r->depth - 1] : NULL;
    if (!f) run_stop(r, "no room left: the lists would take %lld bytes here, and the context '%s' has %lld", used(r) + bytes, ly_target->name, ly_target->memory);
    run_stop_in(r, f, "%s:%d: no room left: the lists would take %lld bytes here, and the context '%s' has %lld", f->file, r->doing ? r->doing->line : 0,
                used(r) + bytes, ly_target->name, ly_target->memory);
}
size_t run_left(const Run *r) { return !r->most ? 0 : used(r) < (long long)r->most ? r->most - (size_t)used(r) : 1; }
/* Things are counted in large steps, so that several threads do not wait for each other. */
void run_count(Run *r, long long bytes) {
    enum { STEP = 1 << 20 };
    if (bytes > 0) {
        pay(bytes / (long long)sizeof(Cell));
        within(r, bytes);
        if ((unsigned long long)bytes > run_most || __atomic_load_n(&owned, __ATOMIC_RELAXED) + (size_t)(r->loose > 0 ? r->loose : 0) + (size_t)bytes > run_most)
            run_stop(r, "no room left: the lists of this program would take more than the %llu MB it may use", (unsigned long long)(run_most >> 20));
    }
    r->own += bytes;
    r->loose += bytes;
    if (r->loose > STEP || r->loose < -STEP) run_counted(r);
}
void run_counted(Run *r) {
    __atomic_fetch_add(&owned, (size_t)r->loose, __ATOMIC_RELAXED);
    r->loose = 0;
}

long long run_texts(const Type *t, const Cell *c) {
    if (is_text(t)) return (c[1].i + 7) / 8;
    if (!core_holds(t) || core_thing(t)) return 0;
    if (t->kind == T_CHOICE) return run_texts(t->ftype[c->i], c + 1);
    long long n = 0;
    for (int i = 0; i < t->nfield; i++) {
        n += run_texts(t->ftype[i], c);
        c += run_cells(t->ftype[i]);
    }
    return n;
}
void run_texts_move(const Type *t, Cell *c, Cell **to) {
    if (is_text(t)) {
        if (c[1].i) memmove(*to, c[0].p, (size_t)c[1].i);
        c[0].p = *to;
        *to += (c[1].i + 7) / 8;
    } else if (!core_holds(t) || core_thing(t)) return;
    else if (t->kind == T_CHOICE) run_texts_move(t->ftype[c->i], c + 1, to);
    else
        for (int i = 0; i < t->nfield; i++) {
            run_texts_move(t->ftype[i], c, to);
            c += run_cells(t->ftype[i]);
        }
}
Cell *run_aside(Run *r, long long n) {
    Cell *p = run_take(r, n);
    if (!p) run_stop(r, "no room left for lists");
    return p;
}
Cell *run_take_text(Run *r, long long bytes) { return bytes < 0 || bytes > (r->end - r->top) * 8 ? NULL : run_take(r, (bytes + 7) / 8); }
Cell *run_take(Run *r, long long n) {
    if (n < 0 || n > r->end - r->top) return NULL;
    within(r, n * (long long)sizeof(Cell));
    pay(n);
    if (r->steps == 1) return NULL;
    Cell *p = r->top;
    r->top += n;
    if (r->top > *r->used) {
        size_t k = (size_t)(r->top - *r->used) + (1 << 17), left = (size_t)(r->end - *r->used);
        if (k > left) k = left;
        if (r->top > r->end || __atomic_load_n(&owned, __ATOMIC_RELAXED) + (size_t)(*r->used - r->base + (ptrdiff_t)k) * sizeof *p > run_most) return NULL;
        if (!sys_use(*r->used, k * sizeof *p)) return NULL;
        *r->used += k;
    }
    return p;
} /* Windows wants to be told before memory is used */
