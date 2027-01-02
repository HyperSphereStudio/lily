/* Things: lists, values of a `mutable type`, and the texts in them. inside.h says what one looks like and who counts.

   There is no collector that stops the program to look at everything. A thing is gone the moment nobody has it any more. Only things that
   can be part of a circle, such as a node that knows its parent, are also watched: in a circle everyone has somebody, although nobody
   outside can reach them. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

/* ---- memory. Small ones are made and let go all the time, so each thread keeps some */
enum { SMALL = 256, STEP = 16, CLASSES = SMALL / STEP + 1, MOST_SPARE = 4096 };
static PER_THREAD struct { void *first; int n; } spare[CLASSES];
static inline void *inside(Thing *o) { return o + 1; }
static void run_circles(Run *);
static void run_pool_all(Run *, const Type *, Cell *);
static int cells_inside(const Type *t) { /* of a struct whose value is only where it is */
    int n = 0;
    for (int i = 0; i < t->nfield; i++) n += run_cells(t->ftype[i]);
    return n;
}
static void *none_left(Run *r) { run_stop(r, "the computer has run out of memory"); }
static void watch(Run *r, Thing *o) {
    if (r->nwatched >= r->look_at) run_circles(r);
    if (r->nwatched == r->watched_room) {
        size_t more = r->watched_room ? 2 * r->watched_room : 256;
        Thing **p = realloc(r->watched, more * sizeof *p);
        if (!p) none_left(r);
        r->watched = p;
        r->watched_room = more;
    }
    r->watched[r->nwatched++] = o;
    o->watch = (uint32_t)r->nwatched;
}
Thing *run_new(Run *r, const Type *t, long long n, long long bytes) {
    long long room = (bytes + STEP - 1) / STEP * STEP;
    run_count(r, room);
    Thing *o = NULL;
    if (room <= SMALL && (o = spare[room / STEP].first)) {
        memcpy(&spare[room / STEP].first, o, sizeof(void *));
        spare[room / STEP].n--;
    } else if (!(o = malloc(sizeof *o + (size_t)room))) none_left(r);
    *o = (Thing){.t = t, .count = 1, .owner = r->id, .at = inside(o), .n = n, .room = room};
    if (t->kind != T_ARRAY || (!t->words && core_holds(t->elem))) memset(o->at, 0, (size_t)bytes);
    run_pool(r, o);
    if (!t->words && core_rings(t)) watch(r, o);
    return o;
}
Thing *run_new_struct(Run *r, const Type *t) { return run_new(r, t, 1, cells_inside(t) * (long long)sizeof(Cell)); }
Thing *run_new_list(Run *r, const Type *t, long long n) {
    const long long each = run_each(t->elem);
    if (n < 0 || n > INT64_MAX / 16 / each) return NULL;
    return run_new(r, t, n, n * each);
}
static void unwatch(Run *r, Thing *o) {
    if (!o->watch) return;
    Thing *last = r->watched[--r->nwatched];
    r->watched[o->watch - 1] = last;
    last->watch = o->watch;
    o->watch = 0;
}
static void gone(Run *r, Thing *o) { /* what was in it has been let go already */
    unwatch(r, o);
    run_count(r, -o->room);
    long long room = o->room;
    if (o->at != inside(o)) {
        free(o->at);
        room = SMALL + 1;
    }
    if (room <= SMALL && spare[room / STEP].n < MOST_SPARE) {
#ifdef LILY_SPOIL
        memset(o, 0xBA, sizeof *o + (size_t)room);
#endif
        memcpy(o, &spare[room / STEP].first, sizeof(void *));
        spare[room / STEP].first = o;
        spare[room / STEP].n++;
    } else free(o);
}
static void spare_over(void) {
    for (int i = 0; i < CLASSES; i++)
        for (void *o = spare[i].first, *next; o; o = next) {
            memcpy(&next, o, sizeof next);
            free(o);
        }
    memset(spare, 0, sizeof spare);
}
void run_grow(Run *r, Thing *o, const Type *elem, long long n) {
    const long long each = run_each(elem);
    enum { MOST_LONG = 1 << 30 }; /* so 64-bit places of any element stay in reach */
    if (n > 8LL * MOST_LONG / each) run_stop(r, "no room left for lists");
    if (n * each <= o->room) return;
    long long room = 2 * o->room > n * each ? 2 * o->room : n * each;
    if (room < 32) room = 32;
    run_count(r, room - o->room);
    void *p = o->at == inside(o) ? malloc((size_t)room) : realloc(o->at, (size_t)room);
    if (!p) none_left(r);
    if (o->at == inside(o) && o->n) memcpy(p, o->at, (size_t)(o->n * each));
    o->at = p;
    o->room = room;
}

/* ---- going through a value, up to the things in it. What they hold is their own business */
typedef void Visit(Run *, Thing *, Cell *, void *);
static void each_part(Run *r, const Type *t, Cell *c, Visit *visit, void *with) {
    if (!core_holds(t)) return;
    if (is_text(t)) {
        if (c[0].p) visit(r, run_thing(c) - 1, c, with);
    } else if (core_thing(t)) {
        if (c[0].p) visit(r, run_thing(c), c, with);
    } else if (t->kind == T_CHOICE) each_part(r, t->ftype[c->i], c + 1, visit, with);
    else
        for (int i = 0; i < t->nfield; i++) {
            each_part(r, t->ftype[i], c, visit, with);
            c += run_cells(t->ftype[i]);
        }
}
static void each_inside(Run *r, Thing *o, Visit *visit, void *with) {
    const Type *t = o->t;
    if (t->words) return;
    if (t->kind == T_ARRAY) {
        if (!core_holds(t->elem)) return;
        const int each = run_cells(t->elem);
        for (long long i = 0; i < o->n; i++) each_part(r, t->elem, (Cell *)o->at + i * each, visit, with);
        return;
    }
    Cell *c = o->at;
    for (int i = 0; i < t->nfield; i++) {
        each_part(r, t->ftype[i], c, visit, with);
        c += run_cells(t->ftype[i]);
    }
}
static void keep_one(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner == r->id) o->count++, run_pool(r, o);
}
void run_keep_parts(Run *r, const Type *t, const Cell *c) { each_part(r, t, (Cell *)(uintptr_t)c, keep_one, NULL); }

/* Letting go. A thing can hold things that hold things, deeper than the stack of the computer allows, so they wait in a row: count is
   no longer needed then, and at the end of the row the fields are let go that the last one had. */
static PER_THREAD Thing **row;
static PER_THREAD size_t in_row, row_room;
static PER_THREAD bool letting_go;
static void let_go(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner != r->id || --o->count) return;
    if (!core_holds(o->t->kind == T_ARRAY ? o->t->elem : o->t) || o->t->words) {
        gone(r, o);
        return;
    }
    if (in_row == row_room) {
        size_t more = row_room ? 2 * row_room : 64;
        Thing **p = realloc(row, more * sizeof *p);
        if (!p) return; /* then this memory stays taken, which hurts nobody */
        row = p;
        row_room = more;
    }
    row[in_row++] = o;
    if (letting_go) return;
    letting_go = true;
    while (in_row) {
        Thing *one = row[--in_row];
        each_inside(r, one, let_go, NULL);
        gone(r, one);
    }
    letting_go = false;
}
void run_thread_things_over(void) { /* this thread ends */
    spare_over();
    free(row);
    row = NULL;
    in_row = row_room = 0;
}
void run_drop(Run *r, const Type *t, Cell *c) { each_part(r, t, c, let_go, NULL); }
void run_pool_down(Run *r, size_t to) {
    while (r->npool > to) let_go(r, r->pool[--r->npool], NULL, NULL);
}
void run_pool_more(Run *r) {
    size_t more = r->pool_room ? 2 * r->pool_room : 1024;
    Thing **p = realloc(r->pool, more * sizeof *p);
    if (!p) none_left(r);
    r->pool = p;
    r->pool_room = more;
}
/* ---- into a var or a thing */
void run_own(Run *r, const Type *t, Cell *c) {
    if (!core_holds(t)) return;
    if (is_text(t)) { /* its letters may lie on the list stack, so it gets its own */
        const size_t n = (size_t)c[1].i;
        if (!n) {
            c[0].p = NULL;
            return;
        }
        Thing *o = run_new(r, t, (long long)n, (long long)n);
        r->npool--;
        memcpy(o->at, c[0].p, n);
        c[0].p = o->at;
    } else if (core_thing(t)) {
        if (run_thing(c)->owner == r->id) run_thing(c)->count++;
    } else if (t->kind == T_CHOICE) run_own(r, t->ftype[c->i], c + 1);
    else
        for (int i = 0; i < t->nfield; i++) {
            run_own(r, t->ftype[i], c);
            c += run_cells(t->ftype[i]);
        }
}
static void hold_one(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner == r->id) o->count++;
}
void run_hold(Run *r, const Type *t, Cell *c) { each_part(r, t, c, hold_one, NULL); }
void run_hand_up(Run *r, const Type *t, Cell *c, bool pool) {
    if (!core_holds(t) || is_text(t)) return;
    if (core_thing(t)) {
        Thing *o = run_thing(c);
        if (o->owner != r->id) return;
        if (pool) run_pool(r, o);
        else o->count++;
    } else if (t->kind == T_CHOICE) run_hand_up(r, t->ftype[c->i], c + 1, pool);
    else
        for (int i = 0; i < t->nfield; i++) {
            run_hand_up(r, t->ftype[i], c, pool);
            c += run_cells(t->ftype[i]);
        }
}
void run_replace(Run *r, const Type *t, const Cell *v, Cell *at) { /* the new one is taken before the old one goes, since it may be a part of it */
    size_t n = (size_t)run_cells(t);
    if (!core_holds(t)) {
        memmove(at, v, n * sizeof *v);
        return;
    }
    Cell few[2 * 16], *mark = r->top, *was = n <= 16 ? few : run_aside(r, 2 * (long long)n), *now = was + n;
    memcpy(was, at, n * sizeof *was);
    memcpy(now, v, n * sizeof *now);
    run_own(r, t, now);
    memcpy(at, now, n * sizeof *now);
    run_drop(r, t, was);
    r->top = mark;
}
void run_change(Run *r, const Type *t, const Cell *v, Spot to) {
    if (to.tight) run_put(t, v, to.at);
    else run_replace(r, t, v, to.at);
}

/* ---- a copy that shares nothing. What is in it twice is in the copy twice too, so a circle stays a circle */
typedef struct Copied { const Thing *from; Thing *to; struct Copied *next; } Copied;
typedef struct Memo { Copied **at; size_t n, room; } Memo;
static Copied **copied(Memo *m, const Thing *o) {
    Copied **p = &m->at[((uintptr_t)o >> 4) * 0x9E3779B1u % m->room];
    while (*p && (*p)->from != o) p = &(*p)->next;
    return p;
}
static void note_copy(Run *r, Memo *m, const Thing *o, Thing *q) {
    if (m->n >= m->room) {
        Memo more = {arena_get(r->memo, 4 * m->room * sizeof *more.at), m->n, 4 * m->room};
        for (size_t i = 0; i < m->room; i++)
            for (Copied *c = m->at[i], *next; c; c = next) {
                next = c->next;
                c->next = NULL;
                *copied(&more, c->from) = c;
            }
        *m = more;
    }
    Copied *c = arena_get(r->memo, sizeof *c);
    *c = (Copied){.from = o, .to = q};
    *copied(m, o) = c;
    m->n++;
}
typedef struct { Memo *m; bool frozen; } How;
static void copy_into(Run *, const Type *, const Cell *from, Cell *to, How);
static void copy_part(Run *r, const Type *t, Cell *c, How how) { /* c: taken over as it was, and then its things are replaced */
    if (!core_holds(t)) return;
    if (run_low(r)) run_too_deep(r, NULL, 0);
    if (is_text(t)) run_own(r, t, c);
    else if (core_thing(t)) {
        const Thing *o = run_thing(c);
        if (how.frozen && (o->frozen || o->owner == CONSTANT)) {
            run_own(r, t, c);
            return;
        }
        Copied *had = how.m ? *copied(how.m, o) : NULL;
        if (had) {
            c->p = (Cell *)(void *)had->to;
            had->to->count++;
            return;
        }
        if (sys_stopped) run_stop(r, "stopped, because you pressed Ctrl+C");
        const long long bytes = o->n * (t->kind == T_ARRAY ? run_each(t->elem) : (long long)sizeof(Cell) * cells_inside(t));
        Thing *q = run_new(r, t, o->n, bytes);
        q->count++;
        q->frozen = how.frozen;
        c->p = (Cell *)(void *)q;
        if (how.m) note_copy(r, how.m, o, q);
        const Type *w = t->kind == T_ARRAY ? t->elem : t;
        if (!core_holds(w)) {
            if (bytes) memcpy(q->at, o->at, (size_t)bytes);
            return;
        }
        Cell *to = q->at; /* all 0, so if this stops halfway, nothing is let go that nobody has */
        const Cell *from = o->at;
        if (t->kind == T_ARRAY)
            for (long long i = 0, k = run_cells(w); i < o->n; i++) copy_into(r, w, from + i * k, to + i * k, how);
        else
            for (int i = 0; i < t->nfield; i++) {
                copy_into(r, t->ftype[i], from, to, how);
                from += run_cells(t->ftype[i]);
                to += run_cells(t->ftype[i]);
            }
    } else if (t->kind == T_CHOICE) copy_part(r, t->ftype[c->i], c + 1, how);
    else
        for (int i = 0; i < t->nfield; i++) {
            copy_part(r, t->ftype[i], c, how);
            c += run_cells(t->ftype[i]);
        }
}
static void copy_into(Run *r, const Type *t, const Cell *from, Cell *to, How how) {
    const size_t n = (size_t)run_cells(t);
    Cell few[16], *mark = r->top, *c = n <= 16 ? few : run_aside(r, (long long)n);
    memcpy(c, from, n * sizeof *c);
    copy_part(r, t, c, how);
    memcpy(to, c, n * sizeof *c);
    r->top = mark;
}
static bool things_in(const Type *t) { /* does a thing of this type hold other things? */
    const Type *w = t->kind == T_ARRAY ? t->elem : t;
    if (t->words || is_text(w)) return false;
    return core_holds(w);
}
static bool needs_memo(const Type *t) {
    if (!core_holds(t) || is_text(t)) return false;
    if (core_thing(t)) return things_in(t);
    return true;
}
void run_copy(Run *r, const Type *t, const Cell *v, Cell *out, bool frozen) {
    Memo m = {0};
    memmove(out, v, (size_t)run_cells(t) * sizeof *v);
    if (is_text(t)) return; /* nobody can change it */
    const bool many = needs_memo(t);
    if (many) {
        r->memo = arena_new();
        m = (Memo){arena_get(r->memo, 64 * sizeof *m.at), 0, 64};
    }
    copy_part(r, t, out, (How){many ? &m : NULL, frozen});
    if (many) {
        arena_free(r->memo);
        r->memo = NULL;
    }
    run_pool_all(r, t, out);
}
static void pool_one(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner == r->id) run_pool(r, o);
}
static void run_pool_all(Run *r, const Type *t, Cell *c) { each_part(r, t, c, pool_one, NULL); } /* whoever counted it now leaves that to the pool */
void run_single(Run *r, Cell *c) {
    Thing *o = run_thing(c);
    if (o->count == 1 && o->owner == r->id && !o->frozen) return;
    const Type *t = o->t->elem;
    Thing *q = run_new(r, o->t, o->n, o->n * run_each(t));
    if (!core_holds(t)) memcpy(q->at, o->at, (size_t)(o->n * run_each(t)));
    else
        for (long long i = 0, k = run_cells(t); i < o->n; i++) run_replace(r, t, (Cell *)o->at + i * k, (Cell *)q->at + i * k);
    r->npool--;
    c->p = (Cell *)(void *)q;
    let_go(r, o, NULL, NULL);
}

/* ---- circles. Each count says how many have a thing. Take away those that are in watched things themselves: whoever still has one left is
   known outside, and so is everything that can be reached from there. The others only have each other. */
typedef struct { uint32_t *left; size_t *todo, ntodo; } Look;
static void one_less(Run *r, Thing *o, Cell *c, void *with) {
    (void)c;
    if (o->owner == r->id && o->watch) ((Look *)with)->left[o->watch - 1]--;
}
static void reached(Run *r, Thing *o, Cell *c, void *with) {
    (void)c;
    Look *k = with;
    if (o->owner != r->id || !o->watch || k->left[o->watch - 1]) return;
    k->left[o->watch - 1] = 1;
    k->todo[k->ntodo++] = o->watch - 1;
}
static void run_circles(Run *r) {
    const size_t n = r->nwatched;
    Look k = {n ? malloc(n * sizeof *k.left) : NULL, n ? malloc(n * sizeof *k.todo) : NULL, 0};
    if (k.left && k.todo) {
        for (size_t i = 0; i < n; i++) k.left[i] = r->watched[i]->count;
        for (size_t i = 0; i < n; i++) each_inside(r, r->watched[i], one_less, &k);
        for (size_t i = 0; i < n; i++)
            if (k.left[i]) k.todo[k.ntodo++] = i;
        while (k.ntodo) each_inside(r, r->watched[k.todo[--k.ntodo]], reached, &k);
        size_t lost = 0;
        Thing **const only = (Thing **)(void *)k.todo;
        _Static_assert(sizeof(Thing *) <= sizeof(size_t), "they go into the same room");
        for (size_t i = 0; i < n; i++)
            if (!k.left[i]) only[lost++] = r->watched[i];
        for (size_t i = 0; i < lost; i++) only[i]->count++; /* so that none goes before its turn */
        for (size_t i = 0; i < lost; i++) {
            Thing *o = only[i];
            each_inside(r, o, let_go, NULL);
            if (o->t->kind == T_ARRAY) o->n = 0;
            else memset(o->at, 0, (size_t)o->room);
        }
        for (size_t i = 0; i < lost; i++) let_go(r, only[i], NULL, NULL);
    }
    free(k.left);
    free(k.todo);
    r->look_at = r->nwatched < 5000 ? 10000 : 2 * r->nwatched;
}

/* ---- what another run made, and this one takes over. First everything that comes is marked: a thing from there that is met again was counted
   there, and one that belongs here was not, because nobody else may touch its count. */
static void arrive(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner == r->id) o->count++;
    if (o->owner == r->id || o->owner <= ON_ITS_WAY) return;
    o->owner = ON_ITS_WAY;
    o->watch = 0;
    if (run_low(r)) run_too_deep(r, NULL, 0);
    each_inside(r, o, arrive, NULL);
}
static void settle(Run *r, Thing *o, Cell *c, void *with) {
    (void)c, (void)with;
    if (o->owner != ON_ITS_WAY) return;
    o->owner = r->id;
    r->own += o->room;
    if (!o->t->words && core_rings(o->t)) watch(r, o);
    each_inside(r, o, settle, NULL);
}
void run_arrive(Run *r, const Type *t, Cell *c) { each_part(r, t, c, arrive, NULL); }
void run_settle(Run *r, const Type *t, Cell *c) { each_part(r, t, c, settle, NULL); }

void run_begin_things(Run *r) {
    static uint32_t runs = FIRST_RUN;
    do r->id = __atomic_fetch_add(&runs, 1, __ATOMIC_RELAXED);
    while (r->id < FIRST_RUN);
    r->look_at = 10000;
}
void run_end_things(Run *r) {
    run_pool_down(r, 0);
    if (r->nwatched) run_circles(r);
    run_counted(r);
    free(r->pool);
    free(r->watched);
    if (r->memo) arena_free(r->memo);
}
