/* A part of lower.c. A failure is an ordinary value on its way out. */

/* ---- failing. A failure is an ordinary value on its way out: to the nearest 'catch' that knows it, or out of
   the function. On its way it may cross a 'finally', which runs first and then sends it on. */
typedef struct Slot {
    struct Slot *next;
    int kind;
    Type *type;
    Value *v;
    Instr *to;
    const Node *at;
} Slot;
enum { GO_RETURN, GO_FAIL, GO_BREAK, GO_CONTINUE };
typedef enum {
    CATCH,
    ASKING,
    FINALLY,
    WITHIN_FINALLY
} RegionKind; /* ASKING: if try f(x, var y), where any failure means no */
#define HOLDS(r) ((r)->kind == CATCH || (r)->kind == ASKING) /* a return goes past these */
struct Region {
    struct Region *up;
    RegionKind kind;
    const Node *arms;
    Counter *loop;
    Slot *slot, **last;
    Instr *missed; /* of ASKING: where a failure goes */
    bool failed;
};
static bool touches(L *, const Node *arm, Type *);
static void step(L *, const Node *, Counter *);
static void write_text(L *, const Node *, const char *);
static void write_value(L *, const Node *, Atom);

static Instr *exit_block(L *l, const Node *at, const char *name) {
    Instr *x = arena_get(l->ly->arena, sizeof *x);
    x->kind = I_BLOCK;
    x->line = at->line;
    x->text = unique(l->ly->arena, &l->names, name);
    return x;
}
static void go(L *l, const Node *at, Instr *to) {
    Instr *x = emit(l, at, I_LEAVE);
    x->to = to;
    l->dead = true;
}
static Slot *slot_for(L *l, struct Region *r, const Node *at, int kind, Type *t) {
    for (Slot *s = r->slot; s; s = s->next)
        if (s->kind == kind && s->type == t) return s;
    Slot *s = arena_get(l->ly->arena, sizeof *s);
    s->kind = kind;
    s->type = t;
    s->at = at;
    if (t && t != NOTHING) s->v = temp(l, t, true);
    if (!r->last) r->last = &r->slot;
    *r->last = s;
    r->last = &s->next;
    return s;
}
static void leave_through(L *l, struct Region *r, const Node *at, int kind,
                          Atom a) { /* out of a 'try' that has a 'finally' */
    if (r->kind == WITHIN_FINALLY)
        AT(l, at,
           kind == GO_FAIL ? "'finally' must not fail; deal with it here, using 'catch'"
                           : "'finally' always runs to its end, so nothing in it can leave early");
    Slot *s = slot_for(l, r, at, kind, kind == GO_RETURN || kind == GO_FAIL ? a.type : NULL);
    if (!s->to) s->to = exit_block(l, at, "leaving");
    if (s->v) set(l, at, s->v, a);
    go(l, at, s->to);
}
static void give_back(L *l, const Node *at, Atom a) { /* a: the result, or NOTHING */
    for (struct Region *r = l->region; r; r = r->up)
        if (!HOLDS(r)) {
            leave_through(l, r, at, GO_RETURN, a);
            return;
        }
    if (a.type == NOTHING) act(l, at, I_RETURN, NULL, 0);
    else act(l, at, I_RETURN, NULL, 1, a);
    l->dead = true;
}
static void go_around(L *l, const Node *at, bool stop) { /* break or continue */
    for (struct Region *r = l->region; r && r->loop == l->loop; r = r->up)
        if (!HOLDS(r)) {
            leave_through(l, r, at, stop ? GO_BREAK : GO_CONTINUE, (Atom){0});
            return;
        }
    if (!stop && l->loop->i) step(l, at, l->loop);
    emit(l, at, stop ? I_BREAK : I_CONTINUE);
    l->dead = true;
}
static void add_type(L *l, Type ***list, int *n, int *cap, Type *t) {
    for (int i = 0; i < *n; i++)
        if ((*list)[i] == t) return;
    PUSH(l->g->keep, *list, *n, *cap, t);
}
static void trail(L *l, const Node *at, int how) {
    Instr *x = emit(l, at, I_TRAIL);
    x->slot = how;
    x->text = "";
    if (how < TRAIL_HOLD)
        x->text =
            arena_fmt(l->ly->arena, "%s %s, line %d", how ? "passed on by" : "failed in",
                      l->script               ? "the script"
                      : l->g->now->unit->root ? l->fn->name
                                              : arena_fmt(l->ly->arena, "%s.%s", l->g->now->unit->name, l->fn->name),
                      at->line);
}
static void fail_with(L *l, const Node *at, Atom e, int how) { /* how: a step of the trail, or -1 for none */
    struct Region *r = l->region;
    if (r && r->kind == ASKING) { /* nobody asks why, so nothing is kept */
        r->failed = true;
        go(l, at, r->missed);
        return;
    }
    while (r && r->kind == CATCH) {
        bool known = false;
        for (int i = 0; i < r->arms->n; i++) known |= touches(l, r->arms->kid[i], e.type);
        if (known) break;
        r = r->up;
        if (r && r->kind == ASKING) {
            r->failed = true;
            go(l, at, r->missed);
            return;
        }
    }
    if (how >= 0 && e.type != &ly_none && (r || !l->script)) trail(l, at, how);
    if (r && r->kind != CATCH) {
        leave_through(l, r, at, GO_FAIL, e);
        return;
    }
    if (r) {
        Slot *s = slot_for(l, r, at, GO_FAIL, e.type);
        if (!s->to) s->to = exit_block(l, at, "caught");
        set(l, at, s->v, e);
        go(l, at, s->to);
        return;
    }
    if (l->script) { /* nobody dealt with it: say so and stop */
        emit(l, at, I_DIVERT);
        write_plain(l, at, arena_fmt(l->ly->arena, "%s:%d: ", l->ly->file, at->line));
        if (e.type == &ly_none) {
            trail(l, at, TRAIL_START);
            l->out->at[l->out->n - 1]->text = "nothing here deals with that";
            write_text(l, at, "a value goes here, but nothing gives one");
        } else write_value(l, at, e);
        emit(l, at, I_STOP);
        l->dead = true;
        return;
    }
    if (l->open_ret) {
        add_type(l, &l->fails, &l->nfail, &l->cfail, e.type);
        emit(l, at, I_RETURN);
        l->dead = true;
        return;
    }
    Type *t = l->fn->ret;
    bool ok = false;
    if (can_fail(t))
        for (int i = 1; i < t->nfield; i++) ok |= accepts(t->ftype[i], e.type);
    if (!ok)
        AT(l, at, "%s can fail with %s here, but does not say so; write -> %s or %s, or deal with it using 'catch'",
           l->fn->name, type_text(l, e.type), type_text(l, t), type_text(l, e.type));
    act(l, at, I_RETURN, NULL, 1, either(l, at, e, t));
    l->dead = true;
}
static Atom unwrap(L *l, const Node *at, Atom a) { /* go on with the result, or pass the failure on */
    if (l->fn->proven) AT(l, at, "'try' can't be used in proven code yet");
    Type *t = a.type->ftype[0];
    Atom r = t == NOTHING ? (Atom){.type = NOTHING} : later(l, at, t);
    Instr *x = match_on(l, at, a);
    Block *o = l->out;
    l->peeled++;
    for (int i = 0; i < x->narm; i++) {
        Atom v = arm_begin(l, x, i);
        if (i) fail_with(l, at, v, TRAIL_PASS);
        else if (r.v) set(l, at, r.v, v);
    }
    l->out = o;
    l->dead = false;
    return r;
}
