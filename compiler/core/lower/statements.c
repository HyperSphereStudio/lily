/* A part of lower.c. One case for each kind of statement. */

/* ---- statements */
static void give(L *l, const Node *at, const Node *e, bool tail) { /* the result of the function */
    if (l->script) AT(l, at, "a script gives no result, so there is nothing to return here");
    Type *want = l->open_ret ? l->result : l->fn->ret;
    bool quiet = !l->open_ret && no_result(want);
    Atom a = {.type = NOTHING};
    if (!e && !l->open_ret && !quiet)
        AT(l, at, "%s promises a %s, and this is something else", l->fn->name, type_text(l, want));
    if (want == NOTHING && e && !tail && !l->open_ret)
        AT(l, at, "%s says it gives nothing back, so there is nothing to return here", l->fn->name);
    if (e) {
        a = expr(l, e, want);
        if (l->dead) return;
        if (a.type == NOTHING && !quiet) AT(l, e, "nothing here gives a value to return");
        if (tail && quiet && a.type != NOTHING && !(a.type && accepts(want, a.type))) {
            sure(l, e, a);
            if (e->kind != N_CALL) AT(l, e, "the value of '%s' is worked out here and then never used", show(l, e));
            return;
        }
    }
    if (l->open_ret) {
        if (e) a = !a.type && want ? coerce(l, e, a, want) : settle(l, e, a, NULL);
        if (is_num(a.type) && !l->result) l->result = a.type;
        add_type(l, &l->given, &l->ngiven, &l->cgiven, a.type);
    } else if (can_fail(want) && a.type && a.type != want && !can_fail(a.type) &&
               !accepts(want->ftype[0], a.type)) { /* a way to fail */
        int how = TRAIL_START;
        for (Caught *c = l->caught; c; c = c->next)
            if (a.kind == A_VALUE && a.v == c->v && c->calls == l->calls) how = TRAIL_PASS;
        if (a.type != &ly_none) trail(l, at, how);
        a = coerce(l, e ? e : at, a, want);
    } else if (want != NOTHING) a = coerce(l, e ? e : at, a, want);
    give_back(l, at, a);
}
/* A place that can change: a name, and the way to a part of it, as in world.bodies[i].at. If the way goes through something that is shared, a
   list or a `mutable type`, that changes. Otherwise it is the value of the name itself, so it has to be a var. */
static Atom value_at(L *l, const Node *n, const Where *w) {
    Atom a = of(w->v);
    for (int i = 0; i < w->n; i++)
        if (w->path[i] < 0) a = op2(l, n, O_LOAD, NULL, a.type->elem, a, w->step[-w->path[i] - 1]);
        else {
            Instr *x = let(l, n, O_GET, NULL, a.type->ftype[w->path[i]], 1, a);
            x->path = arena_get(l->ly->arena, sizeof(int));
            x->path[0] = w->path[i];
            x->npath = 1;
            a = of(x->out);
        }
    return a;
}
static void go_field(L *l, const Node *n, Where *w, int f) {
    if (w->n == PLACES) AT(l, n, "this is nested deeper than I can follow; giving a part of it its own name will help");
    w->path[w->n++] = f;
    w->shared |= w->type->mutable;
    w->type = w->type->ftype[f];
}
static void go_element(L *l, const Node *n, Where *w, Atom i, bool boxed) { /* boxed: a part of the value that is kept as a list of one */
    if (w->n == PLACES || w->nstep == PLACES)
        AT(l, n, "this is nested deeper than I can follow; giving a part of it its own name will help");
    w->step[w->nstep++] = i;
    w->path[w->n++] = -w->nstep;
    w->shared |= !boxed;
    w->type = w->type->elem;
}
static void not_in_a_pass(L *l, const Node *name) {
    if (l->self && l->self->pass)
        AT(l, name, "'%s' belongs to all passes of this parallel loop, and they run at the same time, so none of them can change it. Let each pass give its "
                    "own value, and join them afterwards, as in sum(parallel for ...)",
           str(name));
}
static bool handed_over(const L *l, const Value *v) { /* is it a parameter? */
    for (int i = 0; i < l->fn->nparam; i++)
        if (l->fn->param[i].v == v) return true;
    return false;
}
static void may_change(L *l, const Node *n, const Where *w) { /* n: the name that the way begins with */
    const Bind *b = find(l->env, str(n));
    if (w->shared && !l->fn->proven) {
        if (l->self && l->self->pass && handed_over(l, w->v)) not_in_a_pass(l, n);
        if (l->self && l->self->over && handed_over(l, w->v))
            AT(l, n, "'%s' is a copy in this context, so changing it would change nothing outside; give the new value back instead, as in %s = in context ...",
               str(n), str(n));
        return;
    }
    if (w->v && w->v->element && !w->v->var)
        AT(l, n,
           "'%s' is a copy of what is in the list, so the list would stay as it is; go through the places instead, "
           "as in for i in eachindex(xs), and change xs[i]",
           str(n));
    if (l->self && l->self->over && !w->v->var)
        AT(l, n, "'%s' is a copy in this context, so changing it would change nothing outside; give the new value back instead, as in %s = in context ...",
           str(n), str(n));
    if (!w->v->var) not_in_a_pass(l, n);
    if (!w->v->var || b->fixed)
        AT(l, n, "'%s' stays as it is, because it is not marked var%s", str(n),
           !b->fixed ? arena_fmt(l->ly->arena, "; to let it change, write var %s = ... where it first gets its value", str(n)) : "");
}
static void way_to(L *l, const Node *n, Where *w) {
    if (n->kind == N_NAME) {
        Bind *b = find(l->env, str(n));
        if (!b) AT(l, n, "'%s' is not defined here", str(n));
        if (!b->v)
            AT(l, n, "'%s' stays as it is, because it is not marked var%s", str(n),
               b->lit.kind == A_TEXT ? arena_fmt(l->ly->arena, "; to let it change, write var %s = ... where it first gets its value", str(n)) : "");
        *w = (Where){.v = b->v, .type = b->v->type};
        return;
    }
    if (n->kind != N_FIELD && n->kind != N_INDEX)
        AT(l, n, "'%s' cannot be changed here; only a name can, or a part of what it means", show(l, n));
    way_to(l, n->kid[0], w);
    Type *t = w->type;
    if (n->kind == N_FIELD) {
        if (t->rules)
            AT(l, n,
               "%s has conditions that must always hold, so its parts cannot change one by one; make a new one instead",
               type_text(l, t));
        int f = field_of(t, n->kid[1]->text);
        if (f < 0)
            AT(l, n, "%s has no field named '%s'%s", type_text(l, t), n->kid[1]->text,
               field_hint(l, t, n->kid[1]->text));
        go_field(l, n, w, f);
        if (t->boxed && t->boxed[f]) go_element(l, n, w, coerce(l, n, whole(l, 0), INT), true);
        return;
    }
    const Node *args = n->kid[1];
    if (t->kind == T_STRUCT) {
        if (t->rules)
            AT(l, n,
               "%s has conditions that must always hold, so its values cannot change one by one; make a new one "
               "instead",
               type_text(l, t));
        Atom i = placed(l, n, value_at(l, n, w), args);
        go_field(l, n, w, field_of(t, "data"));
        go_element(l, n, w, i, false);
        return;
    }
    if (!is_list(t))
        AT(l, n,
           is_text(t) ? "'%s' is text, and its letters cannot be changed one by one; build a new one instead"
                        : "'%s' is not a list, and only a list works here",
           show(l, n->kid[0]));
    if (args->n != 1) AT(l, n, "a list has one dimension; a Grid can have more");
    Atom i = index_atom(l, args->kid[0], says_last(args->kid[0]) ? value_at(l, n, w) : of(w->v));
    if (i.type != INT && i.type->kind != T_I32) AT(l, args->kid[0], "one place gets a new value at a time; for several, write for i in %s: ...", show(l, args->kid[0]));
    go_element(l, n, w, i, false);
}
static void find_place(L *l, const Node *n, Where *w) {
    way_to(l, n, w);
    may_change(l, root_of(n), w);
}
static void find_list(L *l, const Node *n, Where *w) { /* one that gets longer or shorter: it is shared itself */
    way_to(l, n, w);
    w->shared |= is_list(w->type);
    may_change(l, root_of(n), w);
}
/* The instruction gets the way to the place, and the indexes on it after its own `have` values. */
static int *way(L *l, Instr *x, const Where *w, int have) {
    int *p = arena_get(l->ly->arena, ((size_t)w->n + 1) * sizeof *p);
    Atom *a = arena_get(l->ly->arena, (size_t)(have + w->nstep + 1) * sizeof *a);
    memcpy(a, x->arg, (size_t)have * sizeof *a);
    memcpy(a + have, w->step, (size_t)w->nstep * sizeof *a);
    for (int i = 0; i < w->n; i++) p[i] = w->path[i] < 0 ? w->path[i] - have : w->path[i];
    x->arg = a;
    x->narg = have + w->nstep;
    return p;
}
static void change(L *l, const Node *at, const Node *t, const Where *w, Atom a) { /* w = a */
    if (!w->n) {
        set(l, at, w->v, a);
        return;
    }
    if (w->path[w->n - 1] >= 0) {
        Instr *x = emit(l, at, I_SETFIELD);
        x->out = w->v;
        x->arg = &a;
        x->text = show(l, t);
        x->path = way(l, x, w, 1);
        x->npath = w->n;
        return;
    }
    Where to = *w;
    Atom i = to.step[--to.nstep];
    to.n--;
    act(l, at, I_STORE, show(l, t), 3, of(w->v), i, a);
    Instr *x = l->out->at[l->out->n - 1];
    x->path = way(l, x, &to, 3);
    x->npath = to.n;
}
/* A name for what is worked out once and needed twice */
static Node *once(L *l, const Node *n, int k) {
    Node *name = word_node(l, n, arena_fmt(l->ly->arena, "once %d %d %d", k, n->line, n->col));
    bind_atom(l, str(name), settle(l, n, expr(l, n, NULL), NULL));
    return name;
}
/* d[key] = x, where the file of d has a function put: put(d, key, x). And d[key] += x is put(d, key, d[key] + x) */
static bool put_in(L *l, const Node *n, const Node *t, const char *op, const Node *e) {
    const Node *r = root_of(t);
    Bind *b = r->kind == N_NAME ? find(l->env, str(r)) : NULL;
    if (!b || !b->v || l->fn->proven || (is_list(b->v->type) && t->kid[0]->kind == N_NAME)) return false;
    Block *now = l->out;
    int before = now->n;
    Type *w = expr(l, t->kid[0], NULL).type; /* only its type is wanted */
    l->out = now;
    now->n = before;
    if (!w || w->kind != T_STRUCT || !w->home) return false;
    bool takes = false, asks = false; /* asks: for a var */
    const Space *home = NULL;
    for (Def *d = defs_of(l->g, "put"); d && !takes; d = d->next) {
        bool var;
        if (!is_same(d->name, "put") || (d->home != w->home && d->home != l->g->base) || !d->nparam ||
            d->node->kid[4]->kind == N_NONE)
            continue;
        const Node *p = pattern(d->params->kid[0], &var);
        TypeBind *env = d->types;
        Space *here = enter(l->g, d->from);
        takes = p && fits(l, p, w, &env) >= 0;
        enter(l->g, here);
        if (takes) home = d->home, asks = var;
    }
    if (!takes || (*op != '=' && has_place(l, w))) return false;
    Ly *ly = l->ly;
    Bind *env = l->env;
    Node *of_it = *op != '=' && !asks && t->kid[0]->kind != N_NAME ? once(l, t->kid[0], -1) : t->kid[0];
    Node *args = node_new(ly, N_LIST, n->line, n->col, 1,
                          asks ? node_new(ly, N_UNARY, t->line, t->col, 2, node_str(ly, "var", t->line, t->col), of_it) : of_it);
    Node *places = node_new(ly, N_LIST, n->line, n->col, 0);
    bool last = false;
    for (int i = 0; i < t->kid[1]->n; i++) {
        const Node *p = t->kid[1]->kid[i];
        if (says_last(p) && !last) say_last(l, p, expr(l, of_it, NULL), i, t->kid[1]->n), last = true;
        Node *at = *op == '=' ? (Node *)p : once(l, p, i);
        node_add(ly, args, at);
        node_add(ly, places, at);
    }
    if (*op != '=')
        e = node_new(ly, N_BINARY, n->line, n->col, 3, node_str(ly, arena_text(ly->arena, op, 1), n->line, n->col),
                     node_new(ly, N_INDEX, t->line, t->col, 2, of_it, places), (Node *)e);
    node_add(ly, args, (Node *)e);
    call_with(l, n, "put", home, args, NULL, true);
    l->env = env;
    return true;
}
static void assign(L *l, const Node *n) {
    const Node *marks = n->kid[0], *t = n->kid[2], *e = n->kid[3];
    const char *o = n->kid[1]->text;
    bool var = false;
    if (marks->n) AT(l, n, "'%s' has no place here", marks->kid[0]->text);
    if (t->kind == N_UNARY && is_same(t->kid[0]->text, "var")) {
        var = true;
        t = t->kid[1];
        if (t->kind != N_NAME) AT(l, t, "'var' needs a name");
    }
    if (t->kind == N_NAME && (var || !find(l->env, str(t)))) {
        const Bind *top = l->script ? NULL : find(l->g->now->script, str(t));
        if (top && top->fixed && !var)
            AT(l, t, "'%s' belongs to the script, so a function cannot change it; give the new value back instead",
               str(t));
        if (*o != '=') AT(l, t, "'%s' has no value yet, so it cannot be used here", str(t));
        if (l->fn->proven)
            AT(l, t, "'%s' needs a type when it is first given a value; proven code leaves nothing out", str(t));
        if (find(l->env, str(t))) AT(l, t, "there is already a '%s' here; please pick another name", str(t));
        Atom a = settle(l, e, expr(l, e, NULL), NULL);
        if (l->dead) return;
        define(l, t, str(t), a, var);
        return;
    }
    if (t->kind == N_TUPLE) {
        if (*o != '=') AT(l, t, "several names can only be given their first values, with =");
        Atom v = expr(l, e, NULL);
        const Node *to = t->kid[0];
        bool fresh = true;
        for (int i = 0; i < to->n; i++) fresh = fresh && to->kid[i]->kind == N_NAME && !find(l->env, str(to->kid[i]));
        if (l->dead) return;
        if (fresh) {
            take_apart(l, t, to, v, false);
            return;
        }
        /* (a, b) = (b, a) and (xs[0], xs[1]) = ...: first all the parts, then each goes to its place by an = of its own */
        Node *parts = node_new(l->ly, N_LIST, t->line, t->col, 0);
        for (int i = 0; i < to->n; i++) {
            const Node *m = to->kid[i];
            node_add(l->ly, parts, is_name(m, "_") ? (Node *)m : word_node(l, m, arena_fmt(l->ly->arena, "part %d %d %d", i, m->line, m->col)));
        }
        take_apart(l, t, parts, v, false);
        for (int i = 0; i < to->n; i++) {
            const Node *m = to->kid[i];
            if (is_name(m, "_")) continue;
            assign(l, node_new(l->ly, N_ASSIGN, m->line, m->col, 4, node_new(l->ly, N_LIST, m->line, m->col, 0), node_str(l->ly, "=", m->line, m->col), (Node *)m, parts->kid[i]));
        }
        return;
    }
    if (put_several(l, n, t, o, e)) return;
    if (*o == '.') { /* x .= 1 for a single value is x = 1 */
        if (o[1] != '=')
            e = node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, arena_text(l->ly->arena, o, 2), n->line, n->col), (Node *)t, (Node *)e);
        o = "=";
    }
    if (t->kind == N_INDEX && put_in(l, n, t, o, e)) return;
    Where w;
    find_place(l, t, &w);
    Atom a;
    if (!w.n && w.type->kind == T_ARRAY && l->fn->proven) AT(l, t, "in proven code '%s' stays the same list, so only its elements can be changed", str(t));
    if (*o == '=') a = expr(l, e, w.type);
    else {
        Atom was = value_at(l, t, &w);
        const char *op = arena_text(l->ly->arena, o, 1);
        a = arithmetic(l, node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, op, n->line, n->col), t, e), op,
                       was, expr(l, e, is_num(was.type) ? was.type : NULL), was.type);
    }
    if (l->dead) return;
    a = coerce(l, e, a, w.type);
    if (t->kind == N_FIELD && w.n && w.path[w.n - 1] >= 0) { /* name: Array[u8, 4] keeps its 4 */
        const Type *in = w.v->type;
        for (int i = 0; i + 1 < w.n; i++) in = w.path[i] < 0 ? in->elem : in->ftype[w.path[i]];
        if (fixed_length(l, in, w.path[w.n - 1]) >= 0) right_length(l, n, in, w.path[w.n - 1], a);
    }
    change(l, n, t, &w, a);
}
static void declare(L *l, const Node *n) {
    const char *s = n->kid[1]->text;
    const Node *v = n->kid[4];
    bool var = marked(n->kid[0], "var");
    Type *t = resolve(l, n->kid[2], true);
    if (n->kid[0]->n > var) AT(l, n, "'%s' has no place here", n->kid[0]->kid[0]->text);
    if (n->kid[3]->n) AT(l, n, "I can't check conditions on values yet");
    if (find(l->env, s)) AT(l, n, "there is already a '%s' here; please pick another name", s);
    if (v->kind == N_NONE) AT(l, n, "'%s' needs a first value", s);
    if (v->kind == N_CONST && var) {
        Instr *x = emit(l, n, I_LET);
        x->op = O_LATER;
        x->type = t;
        x->out = new_value(l, s, t, true);
        bind(l, s, x->out, false);
        return;
    }
    Atom a = expr(l, v, t);
    if (l->dead) return;
    define(l, n, s, coerce(l, v, a, t), var);
    if (is_list(t) && n->kid[2]->kind == N_INDEX && n->kid[2]->kid[1]->n == 2 &&
        n->kid[2]->kid[1]->kid[1]->kind == N_NUM) {
        Atom want = number(l, n->kid[2]->kid[1]->kid[1]);
        const Instr *x = l->out->at[l->out->n - 1];
        if ((x->op == O_LIST ? x->narg : x->op == O_FILL ? x->arg[0].i : want.i) != want.i)
            AT(l, n, "'%s' must have %s values", s, want.text);
    }
}
static void while_loop(L *l, const Node *n) {
    Bind *env = l->env;
    Instr *x = emit(l, n, I_LOOP);
    x->yes = new_block(l);
    Block *o = l->out;
    Counter *was = l->loop;
    Counter c = {.up = was};
    l->loop = &c;
    l->out = x->yes;
    if (l->fn->proven) {
        int k = 0;
        for (int i = 0; i < n->kid[2]->n; i++) k += shrinks(n->kid[2]->kid[i]);
        if (k != 1) AT(l, n, "this loop must say what shrinks on every pass, so that it always ends");
        facts(l, x, n->kid[2]);
    }
    if (asks_try(l, n->kid[0])) { /* while try next(var s, var line): */
        Instr *missed = exit_block(l, n, "missed");
        PUSH(l->ly->arena, l->out->at, l->out->n, l->out->cap, missed);
        l->out = missed->yes = new_block(l);
        all_of(l, n->kid[0], missed);
        facts(l, x, n->kid[2]);
        block(l, n->kid[1], DROP, NULL);
        if (!l->dead) emit(l, n, I_CONTINUE);
        l->dead = false;
        l->out = x->yes;
        emit(l, n, I_BREAK);
        l->loop = was;
        l->out = o;
        l->env = env;
        return;
    }
    if (!is_name(n->kid[0], "true")) leave_if(l, n, op1(l, n->kid[0], O_NOT, FLAG, FLAG, condition(l, n->kid[0])));
    if (!l->fn->proven) facts(l, x, n->kid[2]);
    block(l, n->kid[1], DROP, NULL);
    l->loop = was;
    l->out = o;
    l->env = env;
    l->dead = false;
}
/* `n + bump(var n)`: whether the first n is the old or the new one would depend on an order nobody can see. */
/* The other values of the same call are fine: they are worked out before the function starts. */
static bool plainly(const Node *n, const char *s, const Node *call) {
    if (n == call) return false;
    if (is_var(n) && is_name(root_of(n->kid[1]), s)) return false;
    if (is_name(n, s)) return true;
    for (int i = n->kind == N_NAMED; i < n->n; i++)
        if (n->kid[i]->kind != N_STR && plainly(n->kid[i], s, call)) return true;
    return false;
}
static void one_thing(L *l, const Node *n, const Node *all, const Node *call) {
    if (n->kind == N_BLOCK || n->kind == N_STR || n->kind == N_QUOTE || n->kind == N_LAMBDA) return;
    if (n->kind == N_IF || n->kind == N_MATCH || n->kind == N_FOR || n->kind == N_PAIR || n->kind == N_TRY ||
        n->kind == N_WHILE ||
        (n->kind == N_BINARY && (is_same(n->kid[0]->text, "and") || is_same(n->kid[0]->text, "or"))))
        all = NULL; /* these are done one after the other, so it is clear what comes first */
    if (all && is_var(n) && call) {
        const Node *r = root_of(n->kid[1]);
        if (r->kind == N_NAME && plainly(all, str(r), call))
            AT(l, n,
               "'%s' is changed here and also used in the same expression, so it is unclear which value you mean; give "
               "one of the two a line of its own",
               str(r));
    }
    for (int i = 0; i < n->n; i++)
        one_thing(l, n->kid[i], all ? all : n->kid[i],
                  n->kind == N_CALL                         ? n
                  : n->kind == N_LIST || n->kind == N_NAMED ? call
                                                            : NULL);
}
static Atom stmt(L *l, const Node *n, Mode mode, Type *want) {
    if (n->kind == N_EXPR) one_thing(l, n->kid[0], n->kid[0], NULL);
    else if (n->kind == N_ASSIGN) one_thing(l, n->kid[3], n->kid[2]->kind == N_INDEX ? n : n->kid[3], NULL);
    else if (n->kind == N_DECLARE) one_thing(l, n->kid[4], n->kid[4], NULL);
    else if (n->kind == N_RETURN) one_thing(l, n->kid[0], n->kid[0], NULL);
    Atom none = {.type = NOTHING};
    if (l->dead && l->elsewhere) {
        names_here(l, n);
        return none;
    }
    l->elsewhere = false;
    if (l->dead) AT(l, n, "nothing gets this far, because the lines above always leave first");
    if (++l->ly->depth > 2 * LILY_DEEPEST)
        AT(l, n, "this is nested deeper than I can follow; giving a part of it its own name will help");
    switch (n->kind) {
    case N_EXPR: {
        const Node *e = n->kid[0];
        if (e->kind == N_IF || e->kind == N_MATCH) none = choice(l, e, mode, want);
        else if (e->kind == N_TRY && (e->kid[0]->kind == N_BLOCK || mode == DROP)) none = attempt(l, e, mode, want);
        else if (e->kind == N_ON && (mode == DROP || (mode == RETURN && !l->open_ret && no_result(l->fn->ret)))) on_place(l, e, DROP);
        else if (e->kind == N_PARALLEL && (mode == DROP || (mode == RETURN && !l->open_ret && no_result(l->fn->ret))))
            AT(l, e, "a parallel loop is there for the list that it gives, as in ys = parallel for x in xs: work(x). Its passes cannot change anything else");
        else if (e->kind == N_WITH && e->kid[0]->n == 1 && is_same(e->kid[0]->kid[0]->kid[0]->text, "exit") &&
                 e->kid[0]->kid[0]->kid[1]->kind == N_NAME) { /* a block of Core that can be left */
            Exit x = {l->exits, str(e->kid[0]->kid[0]->kid[1]), exit_block(l, e, str(e->kid[0]->kid[0]->kid[1])),
                      false};
            PUSH(l->ly->arena, l->out->at, l->out->n, l->out->cap, x.x);
            Block *o = l->out;
            l->exits = &x;
            l->out = x.x->yes = new_block(l);
            block(l, e->kid[1], DROP, NULL);
            l->out = o;
            l->exits = x.next;
            l->dead = l->dead && !x.left;
        } else if (e->kind == N_FOR && mode != VALUE &&
                   !(mode == RETURN && !l->open_ret &&
                     (is_list(l->fn->ret) || (can_fail(l->fn->ret) && is_list(l->fn->ret->ftype[0]))))) {
            Counter *was = l->loop;
            nest(l, e, 0, 0, run_body, (void *)e->kid[1], several(e));
            l->loop = was;
        } else if (mode == VALUE) none = expr(l, e, want);
        else if (mode == RETURN && !l->open_ret && l->fn->ret->kind != T_NOTHING) give(l, e, e, true);
        else {
            Atom a = expr(l, e, NULL);
            if (mode == RETURN && l->open_ret && a.type != NOTHING && !l->dead) {
                a = !a.type && l->result ? coerce(l, e, a, l->result) : settle(l, e, a, NULL);
                if (is_num(a.type) && !l->result) l->result = a.type;
                add_type(l, &l->given, &l->ngiven, &l->cgiven, a.type);
                give_back(l, e, a);
                break;
            }
            sure(l, e, a);
            while (e->kind == N_UNARY && is_same(e->kid[0]->text, "try")) e = e->kid[1];
            if (a.type != NOTHING && e->kind != N_CALL)
                AT(l, e, "the value of '%s' is worked out here and then never used%s", show(l, e),
                   l->script ? "; print(...) will show it" : "");
        }
        break;
    }
    case N_ASSIGN: assign(l, n); break;
    case N_DECLARE: declare(l, n); break;
    case N_RETURN: give(l, n, n->kid[0]->kind == N_NONE ? NULL : n->kid[0], false); break;
    case N_WHILE: {
        while_loop(l, n);
        const Instr *x = l->out->at[l->out->n - 1];
        l->dead = !core_leaves(x->yes);
        break;
    }
    case N_BREAK:
    case N_CONTINUE:
        if (!l->loop) AT(l, n, "'%s' works only inside a loop", node_name[n->kind]);
        if (l->loop->whole)
            AT(l, n, "I can't tell which loop '%s' means here; separate loops will make it clear", node_name[n->kind]);
        go_around(l, n, n->kind == N_BREAK);
        break;
    default:
        AT(l, n,
           n->kind == N_DEFINE ? "a function can't be defined inside another; move it to the left edge, on its own"
                               : "I can't do '%s' yet",
           node_name[n->kind]);
    }
    l->ly->depth--;
    return none;
}
static Atom block(L *l, const Node *b, Mode mode, Type *want) {
    const Node *xs = b->kind == N_BLOCK ? b->kid[0] : NULL;
    Bind *env = l->env;
    Atom r = {.type = NOTHING};
    if (!xs) {
        if (mode == RETURN) {
            Node *e = node_new(l->ly, N_EXPR, b->line, b->col, 1, b);
            return stmt(l, e, RETURN, want);
        }
        return expr(l, b, want);
    }
    for (int i = 0; i < xs->n; i++) r = stmt(l, xs->kid[i], i == xs->n - 1 ? mode : DROP, want);
    if (mode == VALUE && !l->dead && r.type == NOTHING)
        AT(l, xs->n ? xs->kid[xs->n - 1] : b, "the last line of this block needs to give a value");
    l->env = env;
    return r;
}
