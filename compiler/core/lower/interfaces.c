/* A part of lower.c. A concept as an interface: its name can stand where a type stands.

       concept Shape:
           area(s: Shape) -> Real                         every Shape must have this
           describe(s: Shape) = "it covers {area(s)}"     and gets this, unless it has one of its own
       claim Shape[Circle]

   describe(s: Shape)      takes anything that claims Shape. It is short for describe(s: T) where Shape[T], so each type gets its own copy.
   Array[Shape]            holds values of all types that claim Shape, mixed. It is a choice of exactly those types, like any other.

   A call with a value that can be several things goes to the definition that fits the thing it is. */

/* the concept that n names, if it is about one type and nothing else, and no type has that name */
static Concept *about_one(L *l, const Node *n) {
    if (n->kind != N_NAME && n->kind != N_FIELD) return NULL;
    if (n->kind == N_NAME && (lookup_type(l->types, str(n)) || type_base(str(n)))) return NULL;
    Concept *c = named_type(l, n) ? NULL : concept_of(l, n);
    return c && c->n == 1 && !c->is_op[0] ? c : NULL;
}
static Type *any_of(L *l, Concept *c, const Node *at) {
    G *g = l->g;
    if (c->any) return c->any;
    const Node *b = c->node->kid[3]->kind == N_BLOCK ? c->node->kid[3]->kid[0] : NULL;
    for (int i = 0; b && i < b->n; i++)
        if (b->kid[i]->kind == N_DECLARE || (b->kid[i]->kind == N_DEFINE && b->kid[i]->kid[1]->kind == N_BINARY))
            AT(l, at,
               "%s speaks of two values of the same type, or of a value that belongs to the type, so it cannot stand "
               "for a mix of types; write T, and where %s[T]",
               c->name, c->name);
    Arena *was = l->ly->arena;
    l->ly->arena = g->keep;
    TypeBind *env = l->types;
    l->types = NULL;
    Type *t = c->any = arena_get(g->keep, sizeof *t);
    *t = (Type){.kind = T_CHOICE, .def = (Node *)c->node, .home = c->from, .nfield = -1, .id = g->m->nstruct};
    t->name = unique(g->keep, &g->type_names, c->name);
    t->arg = arena_get(g->keep, sizeof(Type *));
    Type *alt[200];
    int n = 0;
    Space *here = g->now;
    for (int u = 0; u < g->nspace; u++) {
        enter(g, &g->space[u]);
        const Node *xs = g->space[u].unit->tree->kid[0];
        for (int i = 0; i < xs->n; i++) {
            const Node *h = xs->kid[i]->kind == N_CLAIM ? xs->kid[i]->kid[1] : NULL;
            if (!h || h->kind != N_INDEX || h->kid[1]->n != 1 || concept_of(l, h->kid[0]) != c ||
                open_type(l, h->kid[1]->kid[0], NULL))
                continue;
            if (n == 200) AT(l, h, "more than 200 types claim %s, and a mix of them can have at most 200", c->name);
            alt[n++] = resolve(l, h->kid[1]->kid[0], true);
        }
    }
    enter(g, here);
    if (!n)
        AT(l, at,
           "no type claims %s yet, so there is no value that could go here; write claim %s[...] for each type that is "
           "one",
           c->name, c->name);
    make_choice(l, at, alt, n, t->name, t);
    l->types = env;
    l->ly->arena = was;
    return t;
}
/* a choice fits a concept if everything it can be does */
static bool all_claim(G *g, const Concept *c, const Type *t) {
    if (c->n != 1 || c->is_op[0] || t->kind != T_CHOICE || !t->named || t->arrow) return false;
    if (t == c->any) return true;
    const char *no_op[1] = {NULL};
    for (int i = 0; i < t->nfield; i++) {
        Type *one[1] = {t->ftype[i]};
        if (!claimed(g, c, one, no_op)) return false;
    }
    return t->nfield > 0;
}

/* Parameters: area(s: Shape) becomes area(s: some Shape) where Shape[some Shape]. A name with a space in it cannot be written, so it is free. */
static Node *opened(L *l, const Node *n, Node *where, int *count) {
    Ly *ly = l->ly;
    Concept *c = about_one(l, n);
    if (c) {
        const char *s = arena_fmt(ly->arena, *count ? "some %s %d" : "some %s", c->name, *count + 1);
        ++*count;
        Node *letter = node_new(ly, N_NAME, n->line, n->col, 1, node_str(ly, s, n->line, n->col));
        node_add(
            ly, where,
            node_new(ly, N_INDEX, n->line, n->col, 2, (Node *)n, node_new(ly, N_LIST, n->line, n->col, 1, letter)));
        return letter;
    }
    if (n->kind != N_INDEX && n->kind != N_LIST && n->kind != N_MAYBE && n->kind != N_TUPLE && n->kind != N_UNARY &&
        n->kind != N_NAMED)
        return (Node *)n;
    Node *m = arena_get(ly->arena, sizeof *m);
    *m = *n;
    m->kid = arena_get(ly->arena, ((size_t)n->n + 1) * sizeof(Node *));
    for (int i = 0; i < n->n; i++)
        m->kid[i] = (n->kind == N_NAMED || n->kind == N_INDEX || n->kind == N_UNARY) && !i
                        ? n->kid[0]
                        : opened(l, n->kid[i], where, count);
    return m;
}
static void open_params(G *g, Def *d) {
    L l0 = {.g = g, .ly = g->ly}, *l = &l0;
    enter(g, d->from);
    const Node *n = d->node;
    Node *where = node_new(g->ly, N_LIST, n->line, n->col, 0),
         *params = node_new(g->ly, N_LIST, d->params->line, d->params->col, 0);
    int count = 0;
    for (int i = 0; i < d->params->n; i++)
        node_add(g->ly, params,
                 d->params->kid[i]->kind == N_NAMED ? opened(l, d->params->kid[i], where, &count) : d->params->kid[i]);
    if (!count) return;
    for (int i = 0; i < n->kid[3]->n; i++) node_add(g->ly, where, n->kid[3]->kid[i]);
    d->params = params;
    d->node = node_new(g->ly, N_DEFINE, n->line, n->col, 5, n->kid[0], n->kid[1], n->kid[2], where, n->kid[4]);
}
/* What a concept says its types must have becomes a function that they can add to; what it gives them, one that they can replace. */
static void open_concept(G *g, Concept *c) {
    const Node *b = c->node->kid[3]->kind == N_BLOCK ? c->node->kid[3]->kid[0] : NULL;
    Ly *ly = g->ly;
    enter(g, c->from);
    L l0 = {.g = g, .ly = ly}, *l = &l0;
    for (int i = 0; b && i < b->n; i++) {
        const Node *n = b->kid[i], *h = n->kind == N_DEFINE ? n->kid[1] : NULL;
        if (!h || h->kind != N_CALL || h->kid[0]->kind != N_NAME) continue;
        const char *s = str(h->kid[0]);
        bool gives = n->kid[4]->kind != N_NONE;
        const Space *there = is_builtin(l->g, s) ? NULL : whose(l, n, s);
        bool opened = is_builtin(l->g, s) || (there && there != g->now);
        for (const Def *d = defs_of(g, s); d && !opened; d = d->next)
            opened = d->home == g->now && marked(d->node->kid[0], "open");
        if (!gives && opened) continue;
        int line = n->line, col = n->col;
        Node *marks = node_new(ly, N_LIST, line, col, 0), *params = h->kid[1], *where = n->kid[3];
        if (c->shared) node_add(ly, marks, node_str(ly, "public", line, col));
        if (!gives) { /* only its name and how many values it takes */
            node_add(ly, marks, node_str(ly, "open", line, col));
            params = node_new(ly, N_LIST, line, col, 0);
            for (int k = 0; k < h->kid[1]->n; k++)
                node_add(
                    ly, params,
                    node_new(ly, N_NAME, line, col, 1, node_str(ly, arena_fmt(ly->arena, "x%d", k + 1), line, col)));
            where = node_new(ly, N_LIST, line, col, 0);
        } else if (c->n != 1 || c->is_op[0])
            ly_fail(ly, line, col, "only a concept about one type can bring a function along");
        else if (!is_same(c->param[0], c->name)) { /* concept Shape[T]: T is a Shape */
            where =
                node_new(ly, N_LIST, line, col, 1,
                         node_new(ly, N_INDEX, line, col, 2,
                                  node_new(ly, N_NAME, line, col, 1, node_str(ly, c->name, line, col)),
                                  node_new(ly, N_LIST, line, col, 1,
                                           node_new(ly, N_NAME, line, col, 1, node_str(ly, c->param[0], line, col)))));
            for (int k = 0; k < n->kid[3]->n; k++) node_add(ly, where, n->kid[3]->kid[k]);
        }
        add_def(g, node_new(ly, N_DEFINE, line, col, 5, marks, node_new(ly, N_CALL, line, col, 2, h->kid[0], params),
                            gives ? n->kid[2] : node_new(ly, N_NONE, line, col, 0), where, n->kid[4]));
        if (gives) { /* and others may have their own */
            Def *d = g->order[g->norder - 1];
            Node *open = node_new(ly, N_LIST, line, col, 1, node_str(ly, "open", line, col));
            for (int k = 0; k < marks->n; k++) node_add(ly, open, marks->kid[k]);
            d->node->kid[0] = open;
        }
    }
}

/* ---- a call with a value that can be several things */
static bool tries(L *l, const Def *d,
                  int k) { /* does d ask for one exact thing in place k, and not for anything at all? */
    bool var;
    const Node *p = k < d->nparam ? pattern(d->params->kid[k], &var) : NULL;
    return p && !(p->kind == N_NAME && unknown_letter(l, str(p)));
}
/* Is there a definition for only one of the things it can be? Then the thing that is really there decides. */
static bool has_special(L *l, const char *s, const Space *home, int n, int k, const Type *t) {
    for (const Def *d = defs_of(l->g, s); d; d = d->next) {
        if (!among(l->g, home, d) || d->nparam != n || d->node->kid[4]->kind == N_NONE || !tries(l, d, k)) continue;
        bool var;
        const Node *p = pattern(d->params->kid[k], &var);
        Space *here = enter(l->g, d->from);
        TypeBind *env = d->types;
        bool whole = fits(l, p, (Type *)t, &env) >= 0, one = false;
        for (int i = 0; i < t->nfield && !one && !whole; i++) {
            env = d->types;
            one = t->ftype[i]->kind != T_NOTHING && fits(l, p, t->ftype[i], &env) >= 0;
        }
        enter(l->g, here);
        if (one) return true;
    }
    return false;
}
static bool defines_for_one(L *l, const char *s, const Space *home, bool op, int n, int k, const Type *t) {
    if (!op) return has_special(l, s, home, n, k, t);
    for (int i = 0; i < t->nfield; i++) /* an operator belongs to the file of its type */
        if (t->ftype[i]->home && has_special(l, s, t->ftype[i]->home, n, k, t)) return true;
    return false;
}
static bool can_be_several(const Type *t) { return t && t->kind == T_CHOICE && t->named && !t->arrow; }
static Atom jump(L *l, const Node *at, const char *s, const Space *home, Atom *v, const char **label, int n, int k,
                 Type *want) {
    Choice c = {.e = at, .mode = VALUE, .want = want};
    Block *o = l->out, *mine = new_block(l);
    if (++l->ly->depth > LILY_DEEPEST) AT(l, at, "this is nested deeper than I can follow");
    l->out = mine;
    Instr *x = match_on(l, at, v[k]);
    bool alive = false;
    for (int i = 0; i < x->narm; i++) {
        Atom *w = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof *w);
        memcpy(w, v, (size_t)n * sizeof *w);
        w[k] = arm_begin(l, x, i);
        l->via = home;
        Atom a = call(l, at, s, w, label, n, want, true);
        if (l->dead) continue;
        alive = true;
        Result r = {l->out, a, at};
        PUSH(l->ly->arena, c.r, c.n, c.cap, r);
    }
    l->out = o;
    l->dead = false;
    Atom r = {.type = NOTHING};
    bool value = false;
    for (int i = 0; i < c.n; i++) value |= c.r[i].a.type != NOTHING;
    if (value) r = merge(l, at, &c, want);
    for (int i = 0; i < mine->n; i++) PUSH(l->ly->arena, o->at, o->n, o->cap, mine->at[i]);
    l->dead = !alive;
    l->ly->depth--;
    return r;
}
/* The same jump is needed wherever the function is called with such values, so it is a function of its own: each_area(s: Shape). */
static Atom call_each(L *l, const Node *at, const char *s, const Space *home, Atom *v, const char **label, int n, int k,
                      Type *want) {
    G *g = l->g;
    bool plain = !l->fn->proven && !(want && want->kind == T_CHOICE);
    for (int i = 0; i < n; i++) plain &= !(label && label[i]) && v[i].type != NOTHING;
    if (!plain) return jump(l, at, s, home, v, label, n, k, want);
    Def *d = g->eaches;
    while (d &&
           !(is_same(d->each, s) && d->each_home == home && d->from == g->now && d->nparam == n && d->each_at == k))
        d = d->next;
    if (!d) {
        Ly *ly = g->ly;
        Arena *was = ly->arena;
        ly->arena = g->keep;
        int line = at->line, col = at->col;
        Node *none = node_new(ly, N_LIST, line, col, 0), *params = node_new(ly, N_LIST, line, col, 0);
        for (int i = 0; i < n; i++)
            node_add(ly, params,
                     node_new(ly, N_NAME, line, col, 1, node_str(ly, arena_fmt(g->keep, "x%d", i + 1), line, col)));
        d = arena_get(g->keep, sizeof *d);
        *d = (Def){.name = arena_fmt(g->keep, "each_%s", is_operator(s) ? "operator" : s),
                   .each = s,
                   .each_home = home,
                   .each_at = k,
                   .from = g->now,
                   .home = g->now,
                   .params = params,
                   .nparam = n,
                   .next = g->eaches};
        d->node = node_new(ly, N_DEFINE, line, col, 5, none,
                           node_new(ly, N_CALL, line, col, 2,
                                    node_new(ly, N_NAME, line, col, 1, node_str(ly, d->name, line, col)), params),
                           node_new(ly, N_NONE, line, col, 0), none, params);
        g->eaches = d;
        ly->arena = was;
    }
    Type **types = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof *types);
    Atom *arg = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof *arg);
    for (int i = 0; i < n; i++) {
        arg[i] = settle(l, at, v[i], NULL);
        types[i] = arg[i].type;
    }
    Function *f = instance(g, d, types, NULL, at, l);
    l->calls++;
    bool none = f->ret->kind == T_NOTHING;
    Instr *x = none ? emit(l, at, I_CALL) : let(l, at, O_CALL, NULL, f->ret, 0);
    x->op = O_CALL;
    x->callee = f;
    x->arg = arg;
    x->narg = n;
    if (none) return (Atom){.type = NOTHING};
    return l->trying && can_fail(f->ret) ? unwrap(l, at, of(x->out)) : of(x->out);
}
/* Anything with items can go where a list is wanted: sum(hand), filter(good, hand), sort(hand) */
static bool as_lists(L *l, const Node *at, const char *s, const Space *home, Atom *v, int n, Atom *w) {
    bool any = false;
    for (int i = 0; i < n; i++) {
        w[i] = v[i];
        const Type *t = v[i].type;
        if (!t || (t->kind != T_STRUCT && t->kind != T_CHOICE) || t->calls || t->arrow || can_fail(t) ||
            t == &ly_none || t->stands)
            continue;
        bool some = false;
        for (const Def *d = defs_of(l->g, s); d && !some; d = d->next) {
            bool var;
            const Node *p = among(l->g, home, d) && d->nparam == n ? pattern(d->params->kid[i], &var) : NULL;
            some = p && !var && p->kind == N_INDEX && p->kid[0]->kind == N_NAME && array_name(str(p->kid[0]));
        }
        Atom xs;
        if (some && asked(l, at, "items", &v[i], 1, NULL, &xs) && is_list(xs.type)) {
            w[i] = xs;
            any = true;
        }
    }
    return any;
}
