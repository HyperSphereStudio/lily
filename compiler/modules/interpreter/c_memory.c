/* How a Lily value looks in the memory of C, and back.

   In a frame of the interpreter every number has 8 bytes of its own. C packs them: an i32 takes 4, and a struct has its fields where the
   C compiler put them. core/layout.c says where that is; this file moves the numbers there and back. */
#include "inside.h"
#include <string.h>

static bool low_byte_first(void) {
    const uint16_t one = 1;
    return *(const unsigned char *)&one == 1;
}
static void turn_around(unsigned char *at, int size) {
    for (int i = 0; i < size / 2; i++) {
        unsigned char b = at[i];
        at[i] = at[size - 1 - i];
        at[size - 1 - i] = b;
    }
}
int c_size(Arena *a, const Type *t) {
    int size = 0, align = 0;
    const char *wrong;
    core_in_c(a, t, &size, &align, &wrong);
    return size;
}

/* ---- one number */
static void store_whole(uint64_t u, int size, void *to) {
    if (size == 1) *(uint8_t *)to = (uint8_t)u;
    else if (size == 2) {
        uint16_t v = (uint16_t)u;
        memcpy(to, &v, 2);
    } else if (size == 4) {
        uint32_t v = (uint32_t)u;
        memcpy(to, &v, 4);
    } else memcpy(to, &u, 8);
}
static uint64_t load_whole(const void *from, int size, bool is_signed_one) {
    uint64_t u = 0;
    if (size == 1) u = *(const uint8_t *)from;
    else if (size == 2) {
        uint16_t v;
        memcpy(&v, from, 2);
        u = v;
    } else if (size == 4) {
        uint32_t v;
        memcpy(&v, from, 4);
        u = v;
    } else memcpy(&u, from, 8);
    return is_signed_one ? c_widen(u, 8 * size) : u;
}
uint64_t c_widen(uint64_t u, int bits) { /* the sign of a small number, carried on to 64 bits */
    if (bits >= 64) return u;
    u &= ((uint64_t)1 << bits) - 1;
    return u >> (bits - 1) ? u | ~(uint64_t)0 << bits : u;
}
void c_store_number(const Type *t, const Cell *c, void *to) {
    if (t->kind == T_F32) memcpy(to, &c->f, 4);
    else if (t->kind == T_F64) memcpy(to, &c->d, 8);
    else if (t->kind == T_BOOL) *(uint8_t *)to = c->b;
    else store_whole(c->u, type_bytes(t), to);
}
void c_load_number(const Type *t, const void *from, Cell *c) {
    c->u = 0;
    if (t->kind == T_F32) memcpy(&c->f, from, 4);
    else if (t->kind == T_F64) memcpy(&c->d, from, 8);
    else if (t->kind == T_BOOL) c->b = *(const uint8_t *)from != 0;
    else {
        c->u = load_whole(from, type_bytes(t), is_signed(t));
        if (type_bits(t) < 8) /* the rest of the byte means nothing, as in C, and must not make a number that i4 cannot have */
            c->u = is_signed(t) ? c_widen(c->u, type_bits(t)) : c->u & (((uint64_t)1 << type_bits(t)) - 1);
    }
}

/* ---- any value that has a place in C: a number, a struct, or a list of them */
void c_store(const Trip *trip, const Type *t, const Cell *c, unsigned char *to, int order) {
    if (!order) order = ly_target->high_first ? HIGH_FIRST : LOW_FIRST; /* as the machine it is made for has them */
    Arena *keep = trip->r->m->ly->arena;
    if (t->kind != T_STRUCT) {
        c_store_number(t, c, to);
        if (order && (order == LOW_FIRST) != low_byte_first()) turn_around(to, c_size(keep, t));
        return;
    }
    const Layout *k = core_layout(keep, (Type *)t);
    if (core_narrow(t)) { /* such as Clong: as wide as C has it here */
        const Type *w = t->ftype[0];
        bool fits = k->size == 8 || (is_signed(w) ? c_widen(c->u, 8 * k->size) == c->u : !(c->u >> (8 * k->size)));
        if (!fits)
            run_stop_in(trip->r, trip->f,
                        "%s:%d: this %s does not fit into the %d bytes that C has for it on this machine",
                        trip->f->file, trip->line, t->name, k->size);
        store_whole(c->u, k->size, to);
        if (order && (order == LOW_FIRST) != low_byte_first()) turn_around(to, k->size);
        return;
    }
    memset(to, 0, (size_t)k->size); /* the gaps too, so nothing that was there before leaks out */
    for (int i = 0; i < t->nfield; i++) {
        const Type *w = t->ftype[i];
        int its = k->order[i] ? k->order[i] : order;
        if (is_list(w)) {
            if (run_thing(c)->n != k->count[i])
                run_stop_in(trip->r, trip->f, "%s:%d: '%s' of %s has %lld values, and its place in C holds exactly %d",
                            trip->f->file, trip->line, t->field[i], t->name, (long long)run_thing(c)->n, k->count[i]);
            int each = c_size(keep, w->elem);
            Cell room[MOST_TIGHT];
            for (int j = 0; j < k->count[i]; j++)
                c_store(trip, w->elem, run_look(w->elem, c, j, room), to + k->at[i] + j * each, its);
        } else c_store(trip, w, c, to + k->at[i], its);
        c += run_cells(w);
    }
}
void c_load_nth(const Trip *trip, const Type *elem, const unsigned char *from, const Cell *list, long long i, int order, bool fresh) {
    Cell room[MOST_TIGHT];
    Cell *c = (Cell *)(void *)run_nth(elem, list, i);
    if (run_tight(elem)) {
        c_load(trip, elem, from, room, order);
        run_put(elem, room, c);
    } else if (fresh) { /* nothing is there yet */
        c_load(trip, elem, from, c, order);
        run_own(trip->r, elem, c);
    } else c_replace(trip, elem, from, c);
}
/* C gave a place another value. Its lists are new ones, because the old ones may have been shared with somebody C knows nothing of. */
void c_replace(const Trip *trip, const Type *t, const unsigned char *from, Cell *c) {
    Cell *const mark = trip->r->top, *const now = run_aside(trip->r, run_cells(t));
    c_load(trip, t, from, now, 0);
    run_replace(trip->r, t, now, c);
    trip->r->top = mark;
}
/* The lists in it are made here. */
void c_load(const Trip *trip, const Type *t, const unsigned char *from, Cell *c, int order) {
    if (!order) order = ly_target->high_first ? HIGH_FIRST : LOW_FIRST;
    Arena *keep = trip->r->m->ly->arena;
    if (t->kind != T_STRUCT || core_narrow(t)) {
        unsigned char one[8];
        int size = c_size(keep, t);
        memcpy(one, from, (size_t)size);
        if (order && (order == LOW_FIRST) != low_byte_first()) turn_around(one, size);
        if (t->kind == T_STRUCT) c->u = load_whole(one, size, is_signed(t->ftype[0]));
        else c_load_number(t, one, c);
        return;
    }
    const Layout *k = core_layout(keep, (Type *)t);
    for (int i = 0; i < t->nfield; i++) {
        const Type *w = t->ftype[i];
        int its = k->order[i] ? k->order[i] : order;
        if (is_list(w)) {
            c->p = (Cell *)(void *)run_new_list(trip->r, w, k->count[i]);
            int each = c_size(keep, w->elem);
            for (int j = 0; j < k->count[i]; j++) c_load_nth(trip, w->elem, from + k->at[i] + j * each, c, j, its, true);
        } else c_load(trip, w, from + k->at[i], c, its);
        c += run_cells(w);
    }
}

/* ---- tobytes and frombytes */
enum { MOST_LONG_LIST = 1 << 30 };
static const Type *one_of(const Type *t) { return is_list(t) ? t->elem : t; }
void c_to_bytes(Frame *f, const Instr *x, const Cell *c, Cell *out) {
    Trip trip = {f->r, f->f, x->line};
    const Type *t = x->arg[0].type, *one = one_of(t);
    long long many = is_list(t) ? run_thing(c)->n : 1;
    int each = c_size(f->r->m->ly->arena, one);
    if (many > MOST_LONG_LIST / each) run_trap(f->r, f->f, x, false);
    Thing *const made = run_new_list(f->r, x->out->type, many * each);
    unsigned char *const to = made->at;
    Cell room[MOST_TIGHT];
    for (long long i = 0; i < many; i++)
        c_store(&trip, one, is_list(t) ? run_look(one, c, i, room) : c, to + i * each, 0);
    out->p = (Cell *)(void *)made;
}
void c_from_bytes(Frame *f, const Instr *x, const Cell *c, Cell *out) {
    Trip trip = {f->r, f->f, x->line};
    const Type *t = x->type, *one = one_of(t);
    long long n = run_thing(c)->n;
    int each = c_size(f->r->m->ly->arena, one);
    if (is_list(t) ? n % each != 0 : n != each)
        run_stop_in(f->r, f->f, "%s:%d: %s takes %s%d bytes, and here are %lld", f->f->file, x->line, one->name,
                    is_list(t) ? "a multiple of " : "", each, n);
    const unsigned char *bytes = run_thing(c)->at;
    if (!is_list(t)) {
        c_load(&trip, one, bytes, out, 0);
        return;
    }
    const long long many = n / each;
    const Cell to = {.p = (Cell *)(void *)run_new_list(f->r, t, many)};
    if (!to.p) run_trap(f->r, f->f, x, false);
    for (long long i = 0; i < many; i++) c_load_nth(&trip, one, bytes + i * each, &to, i, 0, true);
    *out = to;
}

/* The numbers inside a struct, from the first to the last. Small structs travel in registers, and which ones depends on these. */
int c_parts(Arena *a, const Type *t, int at, CPart *part, int n, int most) {
    if (t->kind == T_STRUCT && !core_narrow(t)) {
        const Layout *k = core_layout(a, (Type *)t);
        for (int i = 0; i < t->nfield && n <= most; i++) {
            const Type *w = t->ftype[i];
            int many = is_list(w) ? k->count[i] : 1, each = c_size(a, one_of(w));
            for (int j = 0; j < many && n <= most; j++)
                n = c_parts(a, one_of(w), at + k->at[i] + j * each, part, n, most);
        }
        return n;
    }
    if (n < most) part[n] = (CPart){at, c_size(a, t), is_float(t)};
    return n + 1;
}
