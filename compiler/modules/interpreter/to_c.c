/* Lily calls C: what happens when a program calls a function written with foreign("library", "name").

       1. find it      once, and then it is remembered                     how_to_get_there()
       2. pack         give C its own copy of every value                  hand_over()
       3. call         over a bridge, or directly with c_calls.c           run_foreign()
       4. bring back   what was a var, and the result                      bring_back(), take_result()

   How a value looks in C's memory is the business of c_memory.c. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

PER_THREAD int64_t run_last_error;

/* ---- what never changes from one call to the next, so it is worked out once for each function */
enum { AS_NUMBER, AS_STRUCT, AS_TEXT, AS_LIST, AS_ADDRESS }; /* AS_ADDRESS: a var, so C gets to know where it is */
typedef struct Crossing {
    int as;
    const Type *type; /* of the value, or of one element of a list */
    int size, align;  /* of one of those in C's memory */
    Handed
        handed; /* all that is known beforehand. A call fills in a copy, because C may call Lily again before it is over */
} Crossing;
typedef struct Way {
    LilyBridge bridge; /* one of these two */
    void *direct;
    Crossing *takes, gives;
    bool maybe; /* Text?: NULL becomes none */
} Way;
/* type Window: handle: u64 goes over as the number in it, and so does a type such as Clong */
static const Type *number_in(const Type *t) {
    while (t->kind == T_STRUCT && t->nfield == 1) t = t->ftype[0];
    return t;
}
static Crossing crossing(Arena *a, const Type *t, bool var) {
    Crossing c = {.as = AS_NUMBER, .type = t};
    const Type *n = number_in(t);
    if (is_text(n)) c.as = AS_TEXT, c.type = n;
    else if (is_list(t)) c.as = AS_LIST, c.type = t->elem;
    else if (is_list(n) && !is_num(t))
        c.as = t->layout && t->layout->count[0] >= 0 ? AS_STRUCT : AS_LIST, c.type = c.as == AS_LIST ? n->elem : t;
    else if (var) c.as = AS_ADDRESS;
    else if (is_num(n)) { /* Clong stays Clong, because it has a size of its own in C */
        while (!core_narrow(c.type) && !is_num(c.type)) c.type = c.type->ftype[0];
    } else if (t->kind != T_NOTHING) c.as = AS_STRUCT;
    const char *wrong;
    c.size = c.align = 1;
    if (c.as != AS_TEXT && t->kind != T_NOTHING) core_in_c(a, c.type, &c.size, &c.align, &wrong);
    Handed *h = &c.handed;
    h->kind = c.as == AS_STRUCT                                          ? HANDED_STRUCT
              : c.as == AS_NUMBER && t->kind != T_NOTHING && is_float(n) ? HANDED_REAL
                                                                         : HANDED_WHOLE;
    h->size = h->align = c.as == AS_NUMBER && t->kind != T_NOTHING ? c.size : 8;
    if (c.as == AS_STRUCT) {
        h->size = c.size;
        h->align = c.align;
        if (h->size <= 32) { /* only these can go into registers */
            CPart *part = arena_get(a, 32 * sizeof *part);
            h->nparts = c_parts(a, t, 0, part, 0, 32);
            h->part = part;
        }
    }
    return c;
}
/* A bridge is known by its name and its types, since a program may use one C function in two ways:
   memcpy(Address, Array[u8], u64) -> nothing. One that was registered by its name alone serves every use. */
static LilyBridge bridge_for(const Function *g) {
    Buf b = {0};
    buf_fmt(&b, "%s(", g->symbol);
    for (int i = 0; i < g->nparam; i++) {
        buf_fmt(&b, "%s%s", i ? ", " : "", g->param[i].v->var ? "var " : "");
        core_print_type(&b, g->param[i].v->type);
    }
    buf_fmt(&b, ") -> ");
    core_print_type(&b, g->ret);
    LilyBridge found = c_bridge(b.data);
    buf_free(&b);
    return found ? found : c_bridge(g->symbol);
}
/* library blas(find_blas()): the program itself says where the library is. It is asked once, and only if the library is needed. */
static const char *where_it_is(Run *r, const Function *g) {
    Function *f = g->finder;
    if (!f) return g->library;
    if (f->answer) return f->answer;
    if (f->asking)
        run_stop_in(r, g, "%s:%d: to find the library '%s', this needs the library '%s' itself", f->file, f->line,
                    g->library, g->library);
    Cell *top = r->top, text[2] = {{0}, {0}};
    f->asking = true;
    run_invoke(r, f, NULL, NULL, text);
    f->asking = false;
    const char *s = run_letters(r->m->ly->arena, text);
    if (!*s || strlen(s) != (size_t)text[1].i)
        run_stop_in(r, g, "%s:%d: this should say where the library '%s' is, and it gave %s", f->file, f->line,
                    g->library, *s ? "a text with a zero byte in it" : "an empty text");
    r->top = top;
    return f->answer = s;
}
static const Way *how_to_get_there(Run *r, Function *g) {
    if (g->plan) return g->plan;
    Arena *keep = r->m->ly->arena;
    Way w = {.bridge = bridge_for(g)};
    bool library;
    const char *where = g->library;
    if (!w.bridge && !c_direct)
        run_stop_in(r, g, "%s:%d: '%s' needs a bridge to '%s', and none was built in; the module export-c writes them",
                    g->file, g->line, g->name, g->symbol);
    if (!w.bridge && !(w.direct = c_find(where = where_it_is(r, g), g->symbol, &library)))
        run_stop_in(r, g,
                    library ? "%s:%d: the library '%s' has nothing called '%s'"
                            : "%s:%d: I can't find the library '%s' here, which has '%s'; is it installed?",
                    g->file, g->line, where, g->symbol);
    w.takes = arena_get(keep, ((size_t)g->nparam + 1) * sizeof *w.takes);
    for (int i = 0; i < g->nparam; i++) w.takes[i] = crossing(keep, g->param[i].v->type, g->param[i].v->var);
    w.maybe = g->ret->kind == T_CHOICE;
    w.gives = crossing(keep, w.maybe ? ly_text : g->ret, false);
    Way *way = g->plan = arena_get(keep, sizeof *way);
    *way = w;
    return way;
}

enum { MOST_TO_C = 1 << 30 };
/* room for C's copy, at an address that C expects for such a value */
static char *room_for(const Trip *trip, Arena *a, long long many, int size, int align) {
    if (many > MOST_TO_C / size)
        run_stop_in(trip->r, trip->f, "%s:%d: this is more than %d MB, and that is the most that goes to C at once",
                    trip->f->file, trip->line, MOST_TO_C >> 20);
    uintptr_t at = (uintptr_t)arena_get(a, (size_t)many * (size_t)size + (size_t)align + 8), step = (uintptr_t)align;
    return (char *)((at + step - 1) / step * step);
}
/* ---- step 2: C's own copy of a value. a holds the copies until the call is over */
static Handed hand_over(const Trip *trip, Arena *a, const Crossing *k, const Cell *c, bool after_dots) {
    Handed copy = k->handed, *h = &copy;
    if (k->as == AS_NUMBER) {
        h->bits = 0;
        if (k->type->kind == T_F32 && after_dots) { /* after a ... C always widens a float to a double */
            double wide = (double)c->f;
            memcpy(&h->bits, &wide, 8);
            h->size = 8;
        } else if (k->type->kind == T_F32) memcpy(&h->bits, &c->f, 4);
        else h->bits = c->u;
        if (k->type->kind == T_STRUCT) { /* does it fit into what C has for it here? */
            unsigned char there[8];
            c_store(trip, k->type, c, there, 0);
        }
        return copy;
    }
    if (k->as == AS_TEXT) {
        h->at = run_letters(a, c);
        if (strlen(h->at) != (size_t)c[1].i)
            run_stop_in(trip->r, trip->f,
                        "%s:%d: this text has a zero byte in it, and C would think that it ends there", trip->f->file,
                        trip->line);
    } else if (k->as == AS_LIST) {
        int each = k->size;
        Cell few[MOST_TIGHT];
        const long long many = run_thing(c)->n;
        h->at = room_for(trip, a, many, each, k->align);
        for (long long i = 0; i < many; i++)
            c_store(trip, k->type, run_look(k->type, c, i, few), (unsigned char *)h->at + i * each, 0);
    } else {
        h->at = room_for(trip, a, 1, k->size, k->align);
        c_store(trip, k->type, c, (unsigned char *)h->at, 0);
    }
    h->bits = (uint64_t)(uintptr_t)h->at;
    return copy;
}
/* ---- step 4 */
static void bring_back(const Trip *trip, const Crossing *k, const Handed *h, Cell *c) {
    const unsigned char *at = (const unsigned char *)h->at;
    if (k->as != AS_LIST) {
        c_load(trip, k->type, at, c, 0, false);
        return;
    }
    for (long long i = 0; i < run_thing(c)->n; i++) c_load_nth(trip, k->type, at + i * k->size, c, i, 0, false);
}
static void take_result(const Trip *trip, const Way *way, const Handed *got, Cell *result) {
    const Crossing *k = &way->gives;
    if (k->as == AS_STRUCT) {
        c_load(trip, k->type, (const unsigned char *)got->at, result, 0, true);
        return;
    }
    if (k->as == AS_TEXT) {
        const char *s = (const char *)(uintptr_t)got->bits;
        if (way->maybe) {
            result->i = s ? 0 : 1;
            if (!s) return;
            result++;
        }
        long long n = s ? (long long)strlen(s) : 0;
        long long many = run_as_text((const unsigned char *)s, n, NULL);
        Cell *to = run_take_text(trip->r, many);
        if (!to) run_stop(trip->r, "%s:%d: no room left for lists", trip->f->file, trip->line);
        run_as_text((const unsigned char *)s, n, (unsigned char *)to);
        n = many;
        result[0].p = to;
        result[1].i = n;
        return;
    }
    if (k->type->kind == T_NOTHING) return;
    result->u = got->bits;
    if (k->type->kind == T_F32) {
        result->u = 0;
        memcpy(&result->f, &got->bits, 4);
    } else if (k->type->kind != T_F64) { /* above a small number, C may leave anything */
        int bits = 8 * k->size;
        if (is_signed(number_in(k->type))) result->u = c_widen(got->bits, bits);
        else if (bits < 64) result->u = got->bits & (((uint64_t)1 << bits) - 1);
    }
}

/* ---- step 3, over a bridge: it takes LilyValues, as everything in lily.h does */
static void over_bridge(const Function *g, const Way *way, const Handed *v, Cell *const *at, Handed *got) {
    LilyValue in[MOST_HANDED], out = {0};
    for (int i = 0; i < g->nparam; i++) {
        const Crossing *k = &way->takes[i];
        if (k->as != AS_NUMBER) in[i].list.at = v[i].at, in[i].list.n = k->as == AS_LIST ? run_thing(at[i])->n : 1;
        else if (k->type->kind == T_F32) in[i].d = (double)at[i]->f;
        else in[i].u = at[i]->u;
    }
    if (way->gives.as == AS_STRUCT) out.list.at = got->at;
    way->bridge(in, &out);
    if (way->gives.as == AS_TEXT) got->bits = (uint64_t)(uintptr_t)out.list.at;
    else if (way->gives.as == AS_NUMBER && way->gives.type->kind == T_F32) {
        float f = (float)out.d;
        memcpy(&got->bits, &f, 4);
    } else if (way->gives.as == AS_NUMBER) got->bits = out.u;
}
void run_foreign(Run *r, Function *g, const Instr *x, Frame *from, Cell *result) {
    if (r->m->only_computes || run_meter)
        run_stop_in(r, g, "%s:%d: '%s' calls another library, which is only possible while the program runs", g->file,
                    g->line, g->name);
    if (ly_target != target_here())
        run_stop_in(r, g, "%s:%d: '%s' belongs to another library, and this computer only acts as if it were %s; it has none of its libraries",
                    g->file, g->line, g->name, ly_target->about);
    const Way *way = how_to_get_there(r, g);
    Trip trip = {r, g, g->line};
    Arena *a = run_borrow(r);
    Cell *at[MOST_HANDED], room;
    Spot place[MOST_HANDED];
    Handed v[MOST_HANDED];
    for (int i = 0; i < g->nparam; i++) {
        const Atom *given = &x->arg[i];
        place[i] = g->param[i].v->lent
                       ? run_reach(from, x, given->v, x->in ? x->in[i].path : NULL, x->in ? x->in[i].npath : 0)
                       : (Spot){(Cell *)(uintptr_t)run_value(from, given, &room), false};
        at[i] = place[i].at;
        if (place[i].tight) {
            at[i] = arena_get(a, MOST_TIGHT * sizeof room);
            run_get(g->param[i].v->type, place[i].at, at[i]);
        }
        if (at[i] == &room) { /* the next value would take its place */
            at[i] = arena_get(a, sizeof room);
            *at[i] = room;
        }
        if (g->param[i].v->var && way->takes[i].as == AS_LIST) run_may_change(from, x, run_thing(at[i]));
        v[i] = hand_over(&trip, a, &way->takes[i], at[i], i >= g->before_dots);
    }
    Handed back = way->gives.handed, *got = &back;
    if (way->gives.as == AS_STRUCT) got->at = room_for(&trip, a, 1, got->size, got->align);
    fflush(stdout); /* what C prints should come after what Lily has printed */
    const char *wrong = NULL;
    if (way->bridge) over_bridge(g, way, v, at, got);
    else wrong = c_call(way->direct, v, g->nparam, g->before_dots, got);
    run_last_error = sys_last_error();
    if (wrong) run_stop_in(r, g, "%s:%d: '%s' %s", g->file, g->line, g->name, wrong);
    for (int i = 0; i < g->nparam; i++)
        if (g->param[i].v->var) {
            bring_back(&trip, &way->takes[i], &v[i], at[i]);
            if (place[i].tight) run_put(g->param[i].v->type, at[i], place[i].at);
        }
    take_result(&trip, way, got, result);
    run_give_back(r);
}
