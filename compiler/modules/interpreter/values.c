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
    if (i->i < 0 || i->i >= xs[1].i) run_trap(f->r, f->f, x, false);
    return run_nth(t->elem, xs, i->i);
}
Spot run_reach(Frame *f, const Instr *x, const Value *v, const int *path, int n) { /* where a place inside a var is */
    const Type *t = v->type;
    Cell *c = f->c + f->p->at[v->id];
    for (int i = 0; i < n; i++) {
        if (path[i] < 0) {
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
            for (int k = 0; k < path[i]; k++) c += run_cells(t->ftype[k]);
            t = t->ftype[path[i]];
        }
    }
    return (Spot){c, false};
}
const Type *run_type_at(const Type *t, const int *path, int n) {
    for (int i = 0; i < n; i++) t = path[i] < 0 ? t->elem : t->ftype[path[i]];
    return t;
}
void run_fixed(Arena *a, const Data *d, Cell *o) { /* a value worked out earlier, as cells */
    const Type *t = d->type;
    if (is_text(t)) {
        memcpy(o, (const Cell *)(const void *)core_words(a, d->text, (size_t)d->n) - 2, 2 * sizeof *o);
        return;
    }
    if (t->kind == T_ARRAY) {
        o[0].p = arena_get(a, ((size_t)run_filled(t->elem, d->n) + 1) * sizeof *o);
        o[1].i = d->n;
        for (long long i = 0; i < d->n; i++) {
            Cell room[MOST_TIGHT], *one = run_tight(t->elem) ? room : (Cell *)(void *)run_nth(t->elem, o, i);
            run_fixed(a, d->kid[i], one);
            if (one == room) run_put(t->elem, one, run_nth(t->elem, o, i));
        }
        return;
    }
    if (t->kind == T_CHOICE) {
        o->i = d->which;
        if (d->n) run_fixed(a, d->kid[0], o + 1);
        return;
    }
    if (t->kind == T_STRUCT) {
        for (int i = 0; i < t->nfield; i++) {
            run_fixed(a, d->kid[i], o);
            o += run_cells(t->ftype[i]);
        }
        return;
    }
    if (t->kind == T_BOOL) o->b = d->i;
    else if (t->kind == T_F64) o->d = d->f;
    else if (t->kind == T_F32) o->f = (float)d->f;
    else if (is_signed(t)) o->i = d->i;
    else o->u = d->u;
}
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
        d->n = t->kind == T_ARRAY ? c[1].i : t->nfield;
        const Cell *p = c;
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
