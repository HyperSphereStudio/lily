/* How one thing lies in a list. A value in a frame takes a cell of 8 bytes for each number, which is quick. In a list that would be
   a waste, so numbers have their true size there: a million i8 are a megabyte. The same goes for a struct or a choice that is made of
   nothing but numbers. Its parts lie where C would put them. Anything that has a list inside stays in cells. */
#include "inside.h"

static int up(int n, int to) { return (n + to - 1) / to * to; }
typedef struct { int size, align; } Room; /* size: -1 if it must stay in cells */
static Room room_of(const Type *t) {
    const Room no = {-1, 1};
    if (t->kind == T_NOTHING) return (Room){0, 1};
    if (t->kind == T_BOOL) return (Room){1, 1};
    if (is_num(t)) return (Room){type_bytes(t), type_bytes(t)};
    if (t->kind == T_ARRAY || t->arrow || t->nfield < 0 || core_holds(t) || run_cells(t) > MOST_TIGHT) return no;
    const bool choice = t->kind == T_CHOICE;
    if (choice && t->nfield > 256) return no;
    int at = 0, most = 0, align = 1;
    for (int i = 0; i < t->nfield; i++) {
        Room k = room_of(t->ftype[i]);
        if (k.size < 0) return no;
        if (k.align > align) align = k.align;
        if (k.size > most) most = k.size;
        at = up(at, k.align) + k.size;
    }
    return (Room){up(choice ? align + most : at, align), align}; /* a choice: which one it is, then room for the largest */
}
static int align_of(const Type *t) {
    if (is_num(t)) return type_bytes(t);
    run_each(t);
    return t->align;
}
int run_measure(const Type *t) {
    Room k = room_of(t);
    int each = k.size < 0 ? run_cells(t) * (int)sizeof(Cell) : k.size ? k.size : 1;
    if (t->nfield < 0 || t->arrow) return each; /* not complete yet, so nothing to remember */
    Type *own = (Type *)t;
    own->align = k.align;
    own->tight = k.size >= 0;
    return own->each = each;
}
/* A field of something that lies tight: how far from its beginning */
int run_field_at(const Type *t, int field) {
    int at = 0;
    for (int i = 0;; i++) {
        at = up(at, align_of(t->ftype[i]));
        if (i == field) return at;
        at += run_size(t->ftype[i]);
    }
}
int run_size(const Type *t) { return t->kind == T_NOTHING || (t->kind == T_STRUCT && !t->nfield) ? 0 : run_each(t); }

void run_put_parts(const Type *t, const Cell *c, unsigned char *at) {
    if (!run_tight(t)) memcpy(at, c, (size_t)run_each(t));
    else if (t->kind == T_CHOICE) {
        const Type *w = t->ftype[c->i];
        *at = (unsigned char)c->i;
        if (w->kind != T_NOTHING) run_put(w, c + 1, at + t->align);
    } else if (t->kind == T_STRUCT)
        for (int i = 0, to = 0; i < t->nfield; i++) {
            const Type *w = t->ftype[i];
            to = up(to, align_of(w));
            run_put(w, c, at + to);
            to += run_size(w);
            c += run_cells(w);
        }
}
void run_get_parts(const Type *t, const unsigned char *at, Cell *c) {
    if (!run_tight(t)) memmove(c, at, (size_t)run_each(t));
    else if (t->kind == T_CHOICE) {
        const Type *w = t->ftype[*at];
        c->i = *at;
        if (w->kind != T_NOTHING) run_get(w, at + t->align, c + 1);
    } else if (t->kind == T_STRUCT)
        for (int i = 0, from = 0; i < t->nfield; i++) {
            const Type *w = t->ftype[i];
            from = up(from, align_of(w));
            run_get(w, at + from, c);
            from += run_size(w);
            c += run_cells(w);
        }
}
