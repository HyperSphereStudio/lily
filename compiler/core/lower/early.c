/* A part of lower.c. Functions as values, and running things while compiling. */

/* ---- functions as values. Each function is a type of its own with one value, so which function runs is always known while compiling.
   One written in place, x => a * x, is that plus a copy of the nearby values it uses. */
static Atom function_value(L *l, const Node *at, const char *s, const Space *home) {
    if (l->fn->proven) AT(l, at, "proven code can't hand functions around yet");
    G *g = l->g;
    for (int i = 0; i < g->m->nstruct; i++) {
        Type *t = g->m->structs[i];
        if (t->calls && !t->nfield && t->home == home && is_same(t->calls, s))
            return of(let(l, at, O_MAKE, t, t, 0)->out);
    }
    Type *t = arena_get(g->keep, sizeof *t);
    t->kind = T_STRUCT;
    t->name = unique(g->keep, &g->type_names, arena_fmt(g->keep, "function_%s", s));
    t->calls = s;
    t->home = (void *)home;
    t->def = at_type(g, at, t->name);
    t->field = arena_get(g->keep, sizeof(char *));
    t->ftype = arena_get(g->keep, sizeof(Type *));
    t->id = g->m->nstruct;
    PUSH(g->keep, g->m->structs, g->m->nstruct, g->m->capstruct, t);
    return of(let(l, at, O_MAKE, t, t, 0)->out);
}
static void nearby(L *l, const Node *n, const Node *params, Names *seen, Bind **found,
                   int *count) { /* the values around it that it uses */
    if (n->kind == N_TEXT) {
        const char *s = str(n);
        for (const char *c = s; *c; c++)
            if (*c == '{' && (c == s || c[-1] != '\\')) {
                const char *e = ly_value_end(c, c + strlen(c), 0);
                if (e) e--;
                if (e && e > c + 1)
                    nearby(l,
                           ly_parse_expr(l->ly, arena_text(l->ly->arena, c + 1, (size_t)(e - c - 1)),
                                         (size_t)(e - c - 1), n->line, n->col + (int)(c - s)),
                           params, seen, found, count);
                if (e) c = e;
            }
        return;
    }
    if (n->kind == N_NAME) {
        for (int i = 0; i < params->n; i++)
            if (is_same(param_name(l, params->kid[i]), str(n))) return;
        Bind *b = find(l->env, str(n));
        if (!b || !names_add(l->ly->arena, seen, str(n))) return;
        if (*count == 64) AT(l, n, "this uses more values from around it than I can keep track of");
        found[(*count)++] = b;
        return;
    }
    for (int i = n->kind == N_NAMED; i < n->n; i++) nearby(l, n->kid[i], params, seen, found, count);
}
static Atom in_place(L *l, const Node *n) { /* x => a * x */
    if (l->fn->proven) AT(l, n, "proven code can't hand functions around yet");
    G *g = l->g;
    const Node *ps = n->kid[0];
    Names seen = {0};
    Bind *b[64];
    int k = 0;
    nearby(l, n->kid[1], ps, &seen, b, &k);
    Type *t = arena_get(g->keep, sizeof *t);
    t->kind = T_STRUCT;
    t->name = unique(g->keep, &g->type_names, "in_place");
    t->calls = arena_fmt(g->keep, "_%s", t->name);
    t->home = g->now;
    t->def = at_type(g, n, t->name);
    t->nfield = k;
    t->field = arena_get(g->keep, ((size_t)k + 1) * sizeof(char *));
    t->ftype = arena_get(g->keep, ((size_t)k + 1) * sizeof(Type *));
    Ly *ly = l->ly;
    Arena *was = ly->arena;
    Atom *v = arena_get(was, ((size_t)k + 1) * sizeof *v);
    for (int i = 0; i < k; i++) {
        v[i] = b[i]->v ? apart(l, n, of(b[i]->v)) : settle(l, n, b[i]->lit, NULL);
        t->field[i] = arena_text(g->keep, b[i]->name, strlen(b[i]->name));
        t->ftype[i] = v[i].type;
    }
    ly->arena = g->keep;
    Node *all = node_new(ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < k; i++)
        node_add(ly, all, node_new(ly, N_NAME, n->line, n->col, 1, node_str(ly, t->field[i], n->line, n->col)));
    for (int i = 0; i < ps->n; i++) node_add(ly, all, ps->kid[i]);
    Node *none = node_new(ly, N_LIST, n->line, n->col, 0),
         *head = node_new(ly, N_CALL, n->line, n->col, 2,
                          node_new(ly, N_NAME, n->line, n->col, 1, node_str(ly, t->calls, n->line, n->col)), all);
    Def *d = arena_get(g->keep, sizeof *d);
    d->name = t->calls;
    d->node = node_new(ly, N_DEFINE, n->line, n->col, 5, none, head, NULL, none, n->kid[1]);
    d->from = d->home = g->now;
    d->params = all;
    d->nparam = all->n;
    d->types = l->types;
    Def **at = place_of_defs(g, d->name);
    d->next = *at;
    *at = d;
    t->id = g->m->nstruct;
    PUSH(g->keep, g->m->structs, g->m->nstruct, g->m->capstruct, t);
    ly->arena = was;
    Instr *x = let(l, n, O_MAKE, t, t, 0);
    x->arg = v;
    x->narg = k;
    return of(x->out);
}
/* a function becomes one of the functions that a T -> Bool can be */
static Atom as_arrow(L *l, const Node *at, Atom a, Type *t) {
    sure(l, at, a);
    if (!a.type || a.type->kind != T_STRUCT || !a.type->calls)
        AT(l, at, "'%s' is %s, but a function is needed here: %s", show(l, at), type_text(l, natural(a)),
           type_text(l, t));
    if (l->g->general) return made_up(l, at, t); /* only its type matters there */
    Atom v = apart(l, at, a);
    Arrow *w = t->arrow;
    int which = function_in(l, at, w, a.type);
    Instr *one = let(l, at, O_LIST, w->type->ftype[which], w->type->ftype[which], 1, v);
    Instr *x = let(l, at, O_EITHER, t, t, 1, of(one->out));
    x->slot = which;
    return of(x->out);
}
static Function *caller(G *g, Arrow *a,
                        const Node *at) { /* call_function(f, x): its body is written when all are known */
    if (a->fn) return a->fn;
    Arena *was = g->ly->arena;
    g->ly->arena = g->keep;
    Function *f = a->fn = new_function(g, arena_fmt(g->keep, "call_%s", a->type->name), a->n + 1, at->line);
    for (int i = 0; i <= a->n; i++) {
        f->param[i].v = arena_get(g->keep, sizeof(Value));
        *f->param[i].v =
            (Value){.name = i ? arena_fmt(g->keep, "x%d", i) : "f", .type = i ? a->takes[i - 1] : a->type, .id = i};
    }
    f->nvalue = a->n + 1;
    f->ret = a->gives;
    f->called = f->name;
    f->away = true;
    g->ly->arena = was;
    return f;
}
static Atom call_arrow(L *l, const Node *n, Atom f, const Node *args) {
    Arrow *a = f.type->arrow;
    if (args->n != a->n)
        AT(l, n, "'%s' takes %d value%s, not %d", show(l, n->kid[0]), a->n, a->n == 1 ? "" : "s", args->n);
    Atom *v = arena_get(l->ly->arena, ((size_t)a->n + 1) * sizeof *v);
    v[0] = f;
    for (int i = 0; i < a->n; i++) {
        if (args->kid[i]->kind == N_NAMED)
            AT(l, args->kid[i], "a function handed over is called with plain values, without names");
        v[i + 1] = coerce(l, args->kid[i], expr(l, args->kid[i], a->takes[i]), a->takes[i]);
    }
    l->calls++;
    if (l->g->general) return a->gives == NOTHING ? (Atom){.type = NOTHING} : made_up(l, n, a->gives);
    Instr *x = a->gives == NOTHING ? emit(l, n, I_CALL) : let(l, n, O_CALL, NULL, a->gives, 0);
    x->op = O_CALL;
    x->callee = caller(l->g, a, n);
    x->arg = v;
    x->narg = a->n + 1;
    if (a->gives == NOTHING) return (Atom){.type = NOTHING};
    return l->trying && can_fail(a->gives) ? unwrap(l, n, of(x->out)) : of(x->out);
}
static void write_caller(G *g, Arrow *a) { /* which one is it? Then call exactly that one */
    Ly *ly = g->ly;
    Function *f = a->fn;
    Arena *was = ly->arena;
    core_forget(f);
    f->plan = NULL;
    f->nvalue = a->n + 1;
    f->arena = arena_new();
    ly->arena = f->arena;
    Space *here = enter(g, a->from[0]);
    L l0 = {.g = g, .ly = ly, .fn = f}, *l = &l0;
    l->out = f->body = new_block(l);
    Node *args = node_new(ly, N_LIST, f->line, 1, 0);
    for (int i = 0; i <= a->n; i++) {
        names_add(ly->arena, &l->names, f->param[i].v->name);
        bind(l, f->param[i].v->name, f->param[i].v, false);
        if (i) node_add(ly, args, node_new(ly, N_NAME, f->line, 1, 1, node_str(ly, f->param[i].v->name, f->line, 1)));
    }
    a->built = a->type->nfield;
    Instr *x = match_on(l, a->at[0], of(f->param[0].v));
    for (int i = 0; i < x->narm; i++) {
        const Node *at = a->at[i];
        enter(g, a->from[i]);
        Atom one = arm_begin(l, x, i);
        if (!i) {
            emit(l, at, I_STOP);
            continue;
        }
        Atom fn = op2(l, at, O_LOAD, NULL, one.type->elem, one, coerce(l, at, whole(l, 0), INT));
        Atom v = call_value(l, node_new(ly, N_CALL, at->line, at->col, 2, (Node *)at, args), fn, args, a->gives);
        if (a->gives == NOTHING) v = (Atom){.type = NOTHING};
        else if (v.type == NOTHING)
            AT(l, at, "this function gives nothing, but %s is needed: %s", type_text(l, a->gives),
               type_text(l, a->type));
        else v = coerce(l, at, v, a->gives);
        give_back(l, at, v);
    }
    l->out = f->body;
    ly->arena = was;
    f->done = true;
    core_check(ly, f);
    enter(g, here);
}
/* Once everything has been read: new callers can need new functions, and those can put more functions into arrows. */
/* Can the bodies that nobody has got to yet stay syntax trees? Not if something has to be known about all of them: who can be in a
   function value, whether a pass only computes, or how much memory the worst way through takes. */
static bool can_wait(const G *g) { return g->m->lazily && !g->arrows && !g->passes; }
static void make_bodies(G *g) {
    for (int q = 0; q < g->nq && !can_wait(g); q++)
        if (g->queue[q]->state == 0) body(g, g->queue[q]);
}
static void write_callers(G *g, bool last) {
    for (bool more = !can_wait(g); more;) {
        more = false;
        for (Arrow *a = g->arrows; a; a = a->next)
            if (a->fn && a->built != a->type->nfield) {
                write_caller(g, a);
                more = true;
            }
        for (int q = 0; q < g->nq; q++)
            if (g->queue[q]->state == 0) {
                body(g, g->queue[q]);
                more = true;
            }
    }
    for (Arrow *a = g->arrows; a && last; a = a->next)
        if (a->fn && g->m->finished) g->m->finished(g->m, a->fn);
}
static Atom call_value(L *l, const Node *n, Atom f, const Node *args, Type *want) {
    Type *t = f.type;
    Atom out;
    if (t && t->arrow) return call_arrow(l, n, f, args);
    if (!t || t->kind != T_STRUCT || !t->calls)
        AT(l, n, "'%s' is %s, so it cannot be called", show(l, n->kid[0]), type_text(l, natural(f)));
    if (!t->home) {
        if (known_or_open(l, n, t->calls, args, want, &out)) return out;
        AT(l, n, "%s does not fit these values", t->calls);
    }
    int k = t->nfield;
    Atom *v = arena_get(l->ly->arena, ((size_t)(k + args->n) + 1) * sizeof *v);
    for (int i = 0; i < k; i++) v[i] = get(l, n, f, i);
    for (int i = 0; i < args->n; i++) {
        if (args->kid[i]->kind == N_NAMED)
            AT(l, args->kid[i], "a function handed over is called with plain values, without names");
        v[k + i] = expr(l, args->kid[i], NULL);
        if (v[k + i].type == NOTHING) AT(l, args->kid[i], "nothing here gives a value to hand over");
    }
    l->via = t->home;
    return call(l, n, t->calls, v, NULL, k + args->n, want, true);
}

static bool has_place(const L *l, const Type *t) {
    const int d = field_of(t, "data");
    return d >= 0 && t->ftype[d]->kind == T_ARRAY && t->home && defines(l->g, t->home, "place", false);
}
/* m[i, j] on a type of someone's own: the function place(m, i, j) of the file that made the type says where in m.data it is. */
static Atom placed(L *l, const Node *n, Atom m, const Node *args) {
    if (in_base(l, m.type, "Array")) {
        Atom *v = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *v);
        right_many(l, n, m.type, args->n);
        for (int i = 0; i < args->n; i++) v[i] = place_atom(l, args->kid[i], m, i, args->n);
        return one_place(l, n, m, v, args->n);
    }
    if (!has_place(l, m.type))
        AT(l, n,
           "%s cannot be indexed yet. Its file can say what that means: extend at(x: %s, i) = ..., and extend put(x: %s, i, value) for a new value",
           type_text(l, m.type), type_text(l, m.type), type_text(l, m.type));
    Atom *v = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *v);
    v[0] = m;
    Bind *env = l->env;
    for (int i = 0; i < args->n; i++) {
        say_last(l, args->kid[i], m, i, args->n);
        v[i + 1] =
            expr(l, args->kid[i], arg_wanted(l, "place", m.type->home, v, i + 1, args->n + 1, args->kid[i], NULL));
        l->env = env;
        sure(l, args->kid[i], v[i + 1]);
    }
    l->via = m.type->home;
    Atom i = call(l, n, "place", v, NULL, args->n + 1, INT, true);
    if (i.type != INT) AT(l, n, "place must give an Int");
    return i;
}

/* ---- while compiling. Any function that only computes can run here, in the same interpreter and with the same checks as `lily run`,
   and what it gives becomes part of the program. It cannot read, print or change anything outside, and it must end in time. */
enum { EARLY_STEPS = 50000000 };
/* Before a function can run while compiling, everything it calls has to be there, and only that: another function that is waiting
   may need the very value that is being worked out. */
typedef struct {
    Function **at;
    int n, cap;
} Seen;
static void complete(G *g, Function *f, Seen *seen);
static void complete_in(G *g, const Block *b, Seen *seen) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        if ((x->kind == I_LET || x->kind == I_CALL) && (x->op == O_CALL || x->op == O_EACH)) complete(g, x->callee, seen);
        complete_in(g, x->yes, seen);
        complete_in(g, x->no, seen);
        for (int k = 0; k < x->narm; k++) complete_in(g, x->arm[k], seen);
    }
}
static void complete(G *g, Function *f, Seen *seen) {
    for (int i = 0; i < seen->n; i++)
        if (seen->at[i] == f) return;
    PUSH(g->keep, seen->at, seen->n, seen->cap, f);
    for (int q = 0; q < g->nq; q++)
        if (g->queue[q]->fn == f && g->queue[q]->state == 0) body(g, g->queue[q]);
    for (Arrow *a = g->arrows; a; a = a->next)
        if (a->fn == f && a->built != a->type->nfield) write_caller(g, a);
    if (f->body && f->done) complete_in(g, f->body, seen);
}
static Data *work_out(L *l, const Node *at, const Node *e, TypeBind *types, Type *want) {
    G *g = l->g;
    Ly *ly = l->ly;
    Arena *was = ly->arena;
    ly->arena = g->keep;
    Node *none = node_new(ly, N_LIST, at->line, at->col, 0),
         *head = node_new(
             ly, N_CALL, at->line, at->col, 2,
             node_new(ly, N_NAME, at->line, at->col, 1, node_str(ly, "while_compiling", at->line, at->col)), none);
    Def *d = arena_get(g->keep, sizeof *d);
    d->name = "while_compiling";
    d->node = node_new(ly, N_DEFINE, at->line, at->col, 5, none, head, NULL, none, (Node *)e);
    d->from = d->home = g->now;
    d->params = none;
    d->types = types;
    d->early = true;
    d->gives = want;
    d->outer = l->script ? NULL : l->env;
    ly->arena = was;
    const Def *general = g->general;
    g->general = NULL;
    bool script = l->script;
    l->script = false;
    Function *f = instance(g, d, NULL, types, at, l);
    l->script = script;
    complete(g, f, &(Seen){0});
    g->general = general;
    if (f->ret == NOTHING) AT(l, at, "nothing here gives a value to work out");
    ly->arena = g->keep;
    Buf why = {0};
    if (!g->started) {
        g->started = true;
        g->early_left = EARLY_STEPS;
    }
    if (!g->m->runner) AT(l, at, "I need to know this while compiling, and nothing here can run programs");
    Data *r = g->m->runner->value(g->m, f, &why, &g->early_left);
    ly->arena = was;
    if (!r) {
        const char *s = arena_text(l->ly->arena, why.data ? why.data : "", why.len);
        buf_free(&why);
        AT(l, at, "I need to know this while compiling, but %s%s", s,
           d->outer || !strstr(s, "too long") ? "" : "; hand it to the function as a value instead");
    }
    return r;
}
static Atom as_core(L *l, const Node *at, Data *d) { /* a value that is known, in the function being made */
    Type *t = d->type;
    Arena *a = l->ly->arena;
    if (t->kind == T_BOOL) return truth(d->i);
    if (is_int(t)) {
        Atom k = whole(l, is_signed(t) ? d->i : (int64_t)d->u);
        k.type = t;
        if (!is_signed(t)) k.big = k.i < 0, k.f = (double)d->u, k.text = arena_fmt(a, "%llu", (unsigned long long)d->u);
        return k;
    }
    if (is_float(t)) {
        if (!isfinite(d->f))
            AT(l, at, "this gives %s, which is not a number to keep", d->f != d->f ? "nan" : "infinity");
        char s[40];
        snprintf(s, sizeof s, "%.17g", d->f);
        return (Atom){.kind = A_FLOAT, .type = t, .f = d->f, .text = arena_fmt(a, strpbrk(s, ".e") ? "%s" : "%s.0", s)};
    }
    if (is_text(t)) {
        Buf b = {0};
        core_quoted(&b, d->text, (size_t)d->n);
        Atom k = {.kind = A_TEXT, .type = t, .text = arena_text(a, b.data, b.len)};
        k.i = (intptr_t)core_words(a, d->text, (size_t)d->n);
        buf_free(&b);
        return k;
    }
    if (t->kind == T_ARRAY) {
        if (l->fn->proven) AT(l, at, "proven code can't use lists that were worked out while compiling yet");
        Instr *x = let(l, at, O_DATA, t, t, 0);
        x->data = d;
        return of(x->out);
    }
    Atom *v = arena_get(a, ((size_t)d->n + 1) * sizeof *v);
    for (long long i = 0; i < d->n; i++) v[i] = as_core(l, at, d->kid[i]);
    Instr *x = let(l, at, t->kind == T_CHOICE ? O_EITHER : O_MAKE, t, t, 0);
    x->arg = v;
    x->narg = (int)d->n;
    x->slot = d->which;
    return of(x->out);
}
static Atom known_value(L *l, const Node *at, Bind *b, Space *home) {
    if (!b->expr) return b->lit;
    if (b->state == 1)
        AT(l, at, "working out '%s' needs its own value first; one of the steps has to start from something known",
           b->name);
    if (!b->data) {
        b->state = 1;
        Space *was = enter(l->g, home);
        TypeBind *types = l->types;
        l->types = NULL;
        Data *d = work_out(l, b->expr, b->expr, NULL, b->type ? resolve(l, b->type, true) : NULL);
        l->types = types;
        enter(l->g, was);
        if (can_fail(d->type) && d->which)
            AT(l, at, "I could not work out '%s', because it fails with %s", b->name,
               type_text(l, d->type->ftype[d->which]));
        b->data = d;
        b->state = 2;
    }
    return as_core(l, at, b->data);
}
static void not_known(L *l, const Node *n) {
    if (n->kind == N_QUOTE) return;
    if (n->kind == N_NAME && find(l->env, str(n)))
        AT(l, n, "'%s' gets its value only when the program runs, so it cannot be used after @", str(n));
    for (int i = n->kind == N_NAMED; i < n->n; i++)
        if (n->kid[i]) not_known(l, n->kid[i]);
}
