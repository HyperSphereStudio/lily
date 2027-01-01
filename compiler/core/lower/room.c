/* A part of lower.c. Is there room for it? A context can say how much memory there is: memory = 2048, constants = 32768.

   Lists whose length is written in the program are added up here, along the worst way through every function and everything it calls.
   So a program that can never fit is refused before it runs. Lists whose length is only known later are counted by whatever runs it.
   Numbers on their way are not counted, because nobody knows yet which of them a machine keeps in registers. */
static long long room_for(const Type *t) { /* the bytes that one takes on that machine, in a list */
    if (t->kind == T_ARRAY) return 2 * ly_target->pointer;
    if (t->kind == T_NOTHING) return 0;
    if (t->kind != T_STRUCT && t->kind != T_CHOICE) return t->kind == T_BOOL ? 1 : type_bytes(t);
    long long all = 0, most = 0;
    for (int i = 0; i < t->nfield; i++) {
        long long k = room_for(t->ftype[i]);
        all += k;
        if (k > most) most = k;
    }
    return t->kind == T_CHOICE ? most + 1 : all;
}
static long long needs(G *g, Function *f);
typedef struct { long long now, most; int line; } Room; /* line: where it was the most */
static void room_in(G *g, const Function *f, const Block *b, Room *r) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        long long more = 0, for_a_while = 0;
        if (x->kind == I_LET && (x->op == O_LIST || (x->op == O_FILL && x->arg[0].kind == A_INT && x->arg[0].i > 0))) {
            const long long n = x->op == O_LIST ? x->narg : x->arg[0].i, each = room_for(x->type->elem);
            more = each && n > INT32_MAX / each ? INT32_MAX : n * each;
        }
        if ((x->kind == I_LET || x->kind == I_CALL) && (x->op == O_CALL || x->op == O_EACH)) for_a_while = needs(g, x->callee);
        r->now += more;
        if (r->now + for_a_while > r->most) r->most = r->now + for_a_while, r->line = x->line;
        if (x->kind == I_LOOP) { /* what a pass makes is gone when it ends */
            Room one = *r;
            room_in(g, f, x->yes, &one);
            one.now = r->now;
            *r = one;
            continue;
        }
        long long longest = r->now;
        const Block *way[2] = {x->yes, x->no};
        for (int k = 0; k < 2 + x->narm; k++) {
            Room one = {r->now, r->most, r->line};
            room_in(g, f, k < 2 ? way[k] : x->arm[k - 2], &one);
            if (one.now > longest) longest = one.now;
            r->most = one.most;
            r->line = one.line;
        }
        r->now = longest;
    }
}
static void too_much(G *g, const Function *f, int line, long long n, const char *what, long long most) {
    for (int k = 0; k < g->nspace; k++)
        if (is_same(g->space[k].unit->file, f->file)) enter(g, &g->space[k]);
    ly_fail(g->ly, line, 0, "%s take %s%lld bytes, and the context '%s' has room for %lld", what, n >= INT32_MAX ? "more than " : "", n, ly_target->name, most);
}
static long long needs(G *g, Function *f) {
    if (f->mark == g->marks + 1) return f->room; /* known, or 0 if it is calling itself */
    f->mark = g->marks + 1;
    f->room = 0;
    Room r = {0, 0, f->line};
    room_in(g, f, f->body, &r);
    if (ly_target->memory && r.most > ly_target->memory) too_much(g, f, r.line, r.most, "the lists that are alive here at the same time", ly_target->memory);
    return f->room = r.most;
}
static long long fixed_room(const Data *d) {
    if (is_text(d->type)) return d->n;
    if (d->type->kind == T_ARRAY && d->n && !core_holds(d->type->elem)) return d->n * room_for(d->type->elem);
    long long n = d->type->kind == T_ARRAY || d->type->kind == T_CHOICE || d->type->kind == T_STRUCT ? 0 : room_for(d->type);
    for (long long i = 0; d->kid && i < d->n; i++) n += fixed_room(d->kid[i]) + (d->type->kind == T_ARRAY ? room_for(d->type->elem) : 0);
    return n;
}
static long long fixed_in(const Block *b, int *line) {
    long long n = 0;
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        long long k = x->kind == I_LET && x->op == O_DATA ? fixed_room(x->data) : 0;
        for (int j = 0; j < x->narg; j++)
            if (x->arg[j].kind == A_TEXT) k += (long long)strlen(x->arg[j].text);
        if (k) *line = x->line;
        n += k + fixed_in(x->yes, line) + fixed_in(x->no, line);
        for (int j = 0; j < x->narm; j++) n += fixed_in(x->arm[j], line);
    }
    return n;
}
static void room_enough(G *g) {
    const Target *t = ly_target;
    if (!t->memory && !t->constants) return;
    g->marks += 2;
    long long n = 0;
    for (int i = 0; i < g->m->nfn; i++) {
        Function *f = g->m->fn[i];
        if (!f->body) continue;
        int line = f->line;
        if (t->memory) needs(g, f);
        n += fixed_in(f->body, &line);
        if (t->constants && n > t->constants) too_much(g, f, line, n, "the texts and tables that never change, up to here,", t->constants);
    }
}
