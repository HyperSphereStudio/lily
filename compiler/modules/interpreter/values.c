/* Reading a value or a place in a var, and turning values into data of the compiler and back. */
#include "inside.h"
#include <string.h>

const Cell *run_value(Frame *f, const Atom *a, Cell *tmp) {
    if (a->kind == A_VALUE) return f->c + f->p->at[a->v->id];
    if (a->kind == A_TEXT) return (const Cell *)(intptr_t)a->i - 2;
    if (a->kind == A_BOOL) tmp->b = a->b;
    else if (a->type->kind == T_F64) tmp->d = a->f;
    else if (a->type->kind == T_F32) tmp->f = (float)a->f;
    else if (is_signed(a->type)) tmp->i = (int64_t)a->i;
    else tmp->u = (uint64_t)a->i;
    return tmp;
}
char *run_element(Frame *f, const Instr *x, const Type *t, const Cell *xs, const Atom *index) {
    Cell a;
    const Cell *i = run_value(f, index, &a);
    const Row row = run_row(t, xs);
    if (i->i < 0 || i->i >= row.n) run_trap(f->r, f->f, x, false);
    return row.at + i->i * run_each(t->elem);
}
void run_may_change(Frame *f, const Instr *x, const Thing *o) {
    if (o->owner == f->r->id && !o->frozen) return;
    const char *what = o->t->kind == T_ARRAY ? "list" : o->t->name;
    if (o->frozen) run_stop_in(f->r, f->f, "%s:%d: this %s is frozen, so nobody can change it; copy gives one that can change", f->f->file, x->line, what);
    if (o->owner == CONSTANT)
        run_stop_in(f->r, f->f, "%s:%d: this %s is a constant of the program, so nobody can change it; copy gives one that can change", f->f->file, x->line, what);
    run_stop_in(f->r, f->f,
                "%s:%d: this %s belongs to all passes of a parallel loop, and they run at the same time, so none of them can change it. Let each pass give its "
                "own value, and join them afterwards", f->f->file, x->line, what);
}
Spot run_reach(Frame *f, const Instr *x, const Value *v, const int *path, int n) { /* where a place is that will change */
    const Type *t = v->type;
    Cell *c = f->c + f->p->at[v->id];
    bool boxed = false;
    for (int i = 0; i < n; i++) {
        if (path[i] < 0) {
            if (!boxed) run_may_change(f, x, run_thing(c));
            boxed = false;
            char *at = run_element(f, x, t, c, &x->arg[-path[i] - 1]);
            t = t->elem;
            if (run_tight(t)) { /* there is no list inside, so the rest of the way is fields */
                for (i++; i < n; i++) {
                    at += run_field_at(t, path[i]);
                    t = t->ftype[path[i]];
                }
                return (Spot){at, true};
            }
            c = (Cell *)(void *)at;
        } else {
            if (t->mutable) {
                run_may_change(f, x, run_thing(c));
                c = run_thing(c)->at;
            }
            for (int k = 0; k < path[i]; k++) c += run_cells(t->ftype[k]);
            boxed = t->boxed && t->boxed[path[i]];
            if (boxed) run_single(f->r, c);
            t = t->ftype[path[i]];
        }
    }
    return (Spot){c, false};
}
const Type *run_type_at(const Type *t, const int *path, int n) {
    for (int i = 0; i < n; i++) t = path[i] < 0 ? t->elem : t->ftype[path[i]];
    return t;
}
/* A value worked out earlier, as cells. r: as if the program had made it just now, in its pool; otherwise a constant, which stays in the arena a */
static Thing *constant(Arena *a, const Type *t, long long n, long long bytes) {
    char *p = arena_get(a, sizeof(Thing) + (size_t)bytes + 16);
    Thing *o = (Thing *)(void *)(p + (16 - (uintptr_t)p % 16) % 16);
    *o = (Thing){.t = t, .count = 1, .owner = CONSTANT, .at = o + 1, .n = n, .room = bytes};
    return o;
}
static void put_in(Run *r, const Type *t, const Cell *v, void *at) {
    if (r && core_holds(t)) run_replace(r, t, v, at);
    else run_put(t, v, at);
}
static void laid_out(Run *r, Arena *a, const Data *d, Cell *o) {
    const Type *t = d->type;
    if (r && run_low(r)) run_too_deep(r, NULL, 0);
    if (is_text(t)) {
        Thing *s = r ? run_new(r, t, d->n, d->n) : constant(a, t, d->n, d->n);
        if (d->n) memcpy(s->at, d->text, (size_t)d->n);
        o[0].p = s->at;
        o[1].i = d->n;
    } else if (core_thing(t)) {
        const bool list = t->kind == T_ARRAY;
        long long bytes = 0;
        for (int i = 0; i < t->nfield && !list; i++) bytes += run_cells(t->ftype[i]) * (long long)sizeof *o;
        Thing *s = !r ? constant(a, t, list ? d->n : 1, list ? d->n * run_each(t->elem) : bytes) : list ? run_new_list(r, t, d->n) : run_new_struct(r, t);
        if (!s) run_stop(r, "no room left for lists");
        o->p = (Cell *)(void *)s;
        char *at = s->at;
        for (long long i = 0; i < d->n; i++) {
            const Type *w = list ? t->elem : t->ftype[i];
            Cell few[MOST_TIGHT], *one = run_cells(w) <= MOST_TIGHT ? few : arena_get(a, (size_t)run_cells(w) * sizeof *one);
            laid_out(r, a, d->kid[i], one);
            if (list) put_in(r, w, one, at);
            else if (r) run_replace(r, w, one, (Cell *)(void *)at);
            else memcpy(at, one, (size_t)run_cells(w) * sizeof *one);
            at += list ? run_each(w) : run_cells(w) * (int)sizeof(Cell);
        }
    } else if (t->kind == T_CHOICE) {
        o->i = d->which;
        if (d->n) laid_out(r, a, d->kid[0], o + 1);
    } else if (t->kind == T_STRUCT)
        for (int i = 0; i < t->nfield; i++) {
            laid_out(r, a, d->kid[i], o);
            o += run_cells(t->ftype[i]);
        }
    else if (t->kind == T_BOOL) o->b = d->i;
    else if (t->kind == T_F64) o->d = d->f;
    else if (t->kind == T_F32) o->f = (float)d->f;
    else if (is_signed(t)) o->i = d->i;
    else o->u = d->u;
}
void run_fixed(Arena *a, const Data *d, Cell *o) { laid_out(NULL, a, d, o); }
void run_made(Run *r, Arena *a, const Data *d, Cell *o) { laid_out(r, a, d, o); }
char *run_letters(Arena *a, const Cell *c) {
    char *s = arena_get(a, (size_t)c[1].i + 1);
    if (c[1].i) memcpy(s, c[0].p, (size_t)c[1].i);
    return s;
}
/* A Text is always UTF-8, wherever it comes from: each byte that is none becomes the letter U+FFFD, which looks like a question mark.
   to: where it goes, or NULL to learn how many bytes that takes. */
long long run_as_text(const unsigned char *s, long long n, unsigned char *to) {
    long long k = 0;
    for (long long i = 0; i < n;) {
        uint32_t letter;
        int length = utf8_letter(s + i, (size_t)(n - i), &letter);
        static const unsigned char unknown[] = {0xEF, 0xBF, 0xBD};
        const unsigned char *from = length ? s + i : unknown;
        int many = length ? length : 3;
        for (int j = 0; j < many; j++, k++)
            if (to) to[k] = from[j];
        i += length ? length : 1;
    }
    return k;
}
Data *run_kept(Arena *a, Type *t, const Cell *c) { /* and back */
    if (run_low(run_now)) run_too_deep(run_now, NULL, 0);
    Data *d = arena_get(a, sizeof *d);
    d->type = t;
    if (is_text(t)) {
        d->text = run_letters(a, c);
        d->n = c[1].i;
        return d;
    }
    if (t->kind == T_ARRAY || t->kind == T_STRUCT) {
        d->n = t->kind == T_ARRAY ? run_thing(c)->n : t->nfield;
        const Cell *p = t->mutable ? run_thing(c)->at : c;
        Cell room[MOST_TIGHT];
        d->kid = arena_get(a, ((size_t)d->n + 1) * sizeof *d->kid);
        for (long long i = 0; i < d->n; i++) {
            Type *w = t->kind == T_ARRAY ? t->elem : t->ftype[i];
            d->kid[i] = run_kept(a, w, t->kind == T_ARRAY ? run_look(w, c, i, room) : p);
            p += run_cells(w);
        }
    } else if (t->kind == T_CHOICE) {
        d->which = (int)c->i;
        if (t->ftype[c->i]->kind != T_NOTHING) {
            d->n = 1;
            d->kid = arena_get(a, sizeof *d->kid);
            d->kid[0] = run_kept(a, t->ftype[c->i], c + 1);
        }
    } else if (t->kind == T_BOOL) d->i = c->b;
    else if (t->kind == T_F64) d->f = c->d;
    else if (t->kind == T_F32) d->f = (double)c->f;
    else if (is_signed(t)) d->i = c->i;
    else d->u = c->u;
    return d;
}
