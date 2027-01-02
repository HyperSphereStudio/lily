/* A part of lower.c. Every loop becomes one kind: count from a to b. */

/* ---- loops */
typedef void (*Each)(L *, void *);
typedef struct Nest Nest;
static void nest(L *l, const Node *loop, int gi, int ni, Each each, void *data, bool many);
static bool defined(G *g, const char *s);
static bool walks(L *l, const Node *loop, const Node *name, const Node *over, struct Nest *next, const Node *where, bool many);
static void walk_value(L *l, const Node *at, const Node *name, Atom r, struct Nest *next, const Node *where, bool many);
static bool in_base(const L *l, const Type *t, const char *s);
static void say_last(L *l, const Node *n, Atom xs, int which, int many);
static bool says_last(const Node *n);
struct Nest {
    const Node *loop;
    int gi, ni;
    Each each;
    void *data;
    bool many;
};

static void step(L *l, const Node *at, Counter *c) {
    if (l->dead) return;
    if (c->reached) leave_if(l, at, op2(l, at, O_EQ, c->i->type, FLAG, of(c->i), c->last));
    set(l, at, c->i, op2(l, at, c->down ? O_SUB : O_ADD, c->i->type, c->i->type, of(c->i), c->by));
}
static Node *spec(L *l, const Node *n, const char **hide,
                  int nhide) { /* a condition, with source names replaced by Core names */
    if (n->kind == N_NAME) {
        for (int i = 0; i < nhide; i++)
            if (is_same(hide[i], str(n))) return (Node *)n;
        Bind *b = find(l->env, str(n));
        if (!b) return (Node *)n;
        if (!b->v) return node_new(l->ly, N_NUM, n->line, n->col, 1, node_str(l->ly, b->lit.text, n->line, n->col));
        return node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, b->v->name, n->line, n->col));
    }
    if (n->kind == N_FOR_ALL) {
        const char **h = arena_get(l->ly->arena, ((size_t)nhide + 32) * sizeof *h);
        int k = nhide;
        if (nhide) memcpy(h, hide, (size_t)nhide * sizeof *h);
        for (int g = 0; g < n->kid[0]->n; g++)
            for (int i = 0; i < n->kid[0]->kid[g]->kid[0]->n; i++) {
                const Node *x = n->kid[0]->kid[g]->kid[0]->kid[i];
                if (x->kind != N_NAME || k >= nhide + 32) AT(l, x, "too many names here");
                h[k++] = str(x);
            }
        hide = h;
        nhide = k;
    }
    Node *c = arena_get(l->ly->arena, sizeof *c);
    *c = *n;
    c->kid = arena_get(l->ly->arena, ((size_t)n->n + 1) * sizeof(Node *));
    for (int i = 0; i < n->n; i++) c->kid[i] = spec(l, n->kid[i], hide, nhide);
    return c;
}
static bool shrinks(const Node *n) { return n->kind == N_CALL && is_name(n->kid[0], "shrinks"); }
static void add_where(L *l, Instr *x, Node *n) {
    int cap = x->nwhere;
    Node **w = arena_grow(l->ly->arena, x->where, x->nwhere, &cap, sizeof *w);
    w[x->nwhere++] = n;
    x->where = w;
}
/* Facts that hold on every pass: kept for the prover in proven code, checked while running elsewhere. */
static void facts(L *l, Instr *loop, const Node *where) {
    for (int i = 0; i < where->n; i++) {
        const Node *w = where->kid[i];
        if (l->fn->proven) add_where(l, loop, spec(l, w, NULL, 0));
        else if (!shrinks(w))
            act(l, w, I_CHECK, arena_fmt(l->ly->arena, "'%s' is not true on this pass", show(l, w)), 1,
                condition(l, w));
    }
}
static Node *mk_name(L *l, const Node *at, Atom a) {
    return node_new(l->ly, a.kind == A_VALUE ? N_NAME : N_NUM, at->line, at->col, 1,
                    node_str(l->ly, a.kind == A_VALUE ? a.v->name : a.text, at->line, at->col));
}
static Node *mk_compare(L *l, const Node *at, Atom a, const char *op, Atom b) {
    Node *o = node_new(l->ly, N_LIST, at->line, at->col, 0), *x = node_new(l->ly, N_LIST, at->line, at->col, 0);
    node_add(l->ly, o, node_str(l->ly, op, at->line, at->col));
    node_add(l->ly, x, mk_name(l, at, a));
    node_add(l->ly, x, mk_name(l, at, b));
    return node_new(l->ly, N_COMPARE, at->line, at->col, 2, o, x);
}
/* The loop that most others become: count from a up to b, without b, and do `each` on every pass. */
static void counted(L *l, const Node *at, const char *s, Atom a, Atom b, const Node *where, bool many,
                    Each each, void *data) {
    Type *t = join(l, at, a, b, NULL);
    if (!is_int(t)) AT(l, at, "a loop counts with whole numbers, not %s", t->name);
    a = coerce(l, at, a, t);
    b = coerce(l, at, b, t);
    if (b.kind == A_VALUE && b.v->var) {
        Instr *x = let(l, at, O_COPY, t, t, 1, b);
        b = of(x->out);
    } /* the range is fixed before the loop starts */
    if (a.kind == A_VALUE && a.v->var) {
        Instr *x = let(l, at, O_COPY, t, t, 1, a);
        a = of(x->out);
    }
    Bind *env = l->env;
    Instr *first = let(l, at, O_COPY, t, t, 1, a);
    Value *i = first->out;
    i->var = true;
    if (s) {
        rename_value(l, i, s);
        bind(l, s, i, true);
    }
    Instr *x = emit(l, at, I_LOOP);
    x->yes = new_block(l);
    Block *o = l->out;
    l->out = x->yes;
    Counter c = {l->loop, i, b, coerce(l, at, whole(l, 1), t), false, false, many};
    l->loop = &c;
    if (l->fn->proven) {
        Node *le = mk_compare(l, at, of(i), "<=", b), *eq = mk_compare(l, at, of(i), "==", a);
        add_where(l, x, mk_compare(l, at, a, "<=", of(i)));
        add_where(l, x,
                  node_new(l->ly, N_BINARY, at->line, at->col, 3, node_str(l->ly, "or", at->line, at->col), le, eq));
    }
    leave_if(l, at, op2(l, at, O_GE, t, FLAG, of(i), b));
    if (where) facts(l, x, where);
    if (l->fn->proven) {
        Node *args = node_new(l->ly, N_LIST, at->line, at->col, 1,
                              node_new(l->ly, N_BINARY, at->line, at->col, 3, node_str(l->ly, "-", at->line, at->col),
                                       mk_name(l, at, b), mk_name(l, at, of(i))));
        add_where(l, x,
                  node_new(l->ly, N_CALL, at->line, at->col, 2,
                           node_new(l->ly, N_NAME, at->line, at->col, 1, node_str(l->ly, "shrinks", at->line, at->col)),
                           args));
    }
    each(l, data);
    step(l, at, &c);
    l->loop = c.up;
    l->out = o;
    l->dead = false;
    l->env = env;
}
static Atom size_of(L *l, const Node *at, Atom xs) {
    Type *t = l->fn->proven ? &ly_type[T_I32] : INT;
    return op1(l, at, O_SIZE, t, t, xs);
}
static int field_of(const Type *t, const char *s);
static Atom array(L *l, const Node *n) {
    Atom a = expr(l, n, NULL);
    sure(l, n, a);
    if (is_text(a.type)) AT(l, n, "'%s' is text; letters(%s) gives its letters as a list", show(l, n), show(l, n));
    if (!is_list(a.type))
        AT(l, n,
           a.type && a.type->kind == T_STRUCT && field_of(a.type, "shape") >= 0
               ? "'%s' is a Grid, not a list; for a list of rows, write its type, as in rows: Array[Array[Int]] = ..."
               : "'%s' is not a list, and only a list works here",
           show(l, n));
    return a;
}
static Atom get(L *, const Node *, Atom, int);
static void inner(L *l, void *p) {
    Nest *n = p;
    nest(l, n->loop, n->gi, n->ni + 1, n->each, n->data, n->many);
}
typedef struct {
    Nest *next;
    const Node *names, *at;
    Atom *xs;
    int n;
    const Node *where;
    bool apart; /* for (k, v) in d: the names are for the parts of each element */
} Elements;
/* (q, r) = divide(7, 2): a name for each part */
static void take_apart(L *l, const Node *at, const Node *names, Atom v, bool var) {
    sure(l, at, v);
    const bool list = is_list(v.type); /* (rows, columns) = size(g) */
    if (list && !l->fn->proven)
        act(l, at, I_CHECK, arena_fmt(l->ly->arena, "there are %d names here, and the list has more or fewer values", names->n), 1,
            op2(l, at, O_EQ, INT, FLAG, op1(l, at, O_SIZE, INT, INT, v), coerce(l, at, whole(l, names->n), INT)));
    else if (!v.type || v.type->kind != T_STRUCT || v.type->calls || v.type->nfield != names->n)
        AT(l, at,
           v.type && v.type->kind == T_STRUCT ? "%s has %d parts, but there are %d names"
                                              : "%s has no parts to give %d%d names to",
           type_text(l, natural(v)), v.type && v.type->kind == T_STRUCT ? v.type->nfield : names->n, names->n);
    for (int k = 0; k < names->n; k++) {
        const Node *m = names->kid[k];
        if (m->kind != N_NAME) AT(l, m, "names go here");
        if (is_name(m, "_")) continue;
        if (find(l->env, str(m))) AT(l, m, "there is already a '%s' here; please pick another name", str(m));
        define(l, m, str(m), list ? op2(l, m, O_LOAD, NULL, v.type->elem, v, coerce(l, m, whole(l, k), INT)) : get(l, m, v, k), var);
    }
}
/* what a loop goes through: a list, or whatever the type of a container says is in it */
static Atom gone_through(L *l, const Node *n, Atom a) {
    Atom xs;
    sure(l, n, a);
    if (is_list(a.type)) return a;
    if (asked(l, n, "items", &a, 1, NULL, &xs) && is_list(xs.type)) return xs;
    if (is_text(a.type)) AT(l, n, "'%s' is text; letters(%s) gives its letters as a list", show(l, n), show(l, n));
    AT(l, n, "'%s' is %s, and I don't know what is in it. Its file can say so: extend items(x: %s) = ...", show(l, n),
       type_text(l, natural(a)), type_text(l, natural(a)));
}
/* number i of what a loop goes through */
static Atom element(L *l, const Node *at, Atom xs, Atom i) {
    if (is_list(xs.type)) return op2(l, at, O_LOAD, NULL, xs.type->elem, xs, i);
    const bool was = l->within_bounds;
    l->within_bounds = true;
    Atom a = part_at(l, at, xs, i);
    l->within_bounds = was;
    return a;
}
static void elements(L *l, void *p) {
    Elements *e = p;
    Atom i = of(l->loop->i);
    if (e->apart) {
        const Node *nm = e->names->kid[0];
        take_apart(l, e->names, nm, element(l, e->at, e->xs[0], i), false);
    }
    for (int k = 0; k < e->n && !e->apart; k++) {
        const Node *nm = e->names->kind == N_TUPLE ? e->names->kid[0]->kid[k] : e->names;
        Atom v = element(l, e->at, e->xs[k], i);
        define(l, nm, str(nm), v, false);
        Bind *b = find(l->env, str(nm));
        if (b && b->v) b->v->element = true;
    }
    if (e->where) facts(l, NULL, e->where); /* a fact may speak of the element, so it comes after it */
    inner(l, e->next);
}
/* Arrays indexed directly by `i`, so that a loop can find its own range. */
static void indexed(const Node *n, const char *i, const Node **found, int *count, int most) {
    if (n->kind == N_INDEX && n->kid[0]->kind == N_NAME && n->kid[1]->n == 1 && is_name(n->kid[1]->kid[0], i)) {
        for (int k = 0; k < *count; k++)
            if (is_same(str(found[k]), str(n->kid[0]))) return;
        if (*count < most) found[(*count)++] = n->kid[0];
    }
    for (int k = 0; k < n->n; k++) indexed(n->kid[k], i, found, count, most);
}
static void nest(L *l, const Node *loop, int gi, int ni, Each each, void *data, bool many) {
    const Node *groups = loop->kid[0];
    if (gi == groups->n) {
        each(l, data);
        return;
    }
    const Node *names = groups->kid[gi]->kid[0], *over = groups->kid[gi]->kid[1];
    if (ni == names->n) {
        nest(l, loop, gi + 1, 0, each, data, many);
        return;
    }
    const Node *nm = names->kid[ni];
    Nest next = {loop, gi, ni, each, data, many};
    bool last = gi == groups->n - 1 && ni == names->n - 1;
    const Node *where = last ? loop->kid[2] : NULL;
    Ly *ly = l->ly;
    if (++ly->depth > 2 * LILY_DEEPEST)
        AT(l, loop, "this is nested deeper than I can follow; giving a part of it its own name will help");
    if (over->kind == N_CALL && is_name(over->kid[0], "zip") && nm->kind == N_TUPLE) {
        const Node *a = over->kid[1];
        if (a->n != nm->kid[0]->n || !a->n)
            AT(l, nm, "zip joins %d arrays, but there are %d names", a->n, nm->kid[0]->n);
        Elements e = {
            &next, nm, over, arena_get(ly->arena, (size_t)a->n * sizeof(Atom)), a->n, l->fn->proven ? NULL : where,
            false};
        Atom size = {0};
        for (int k = 0; k < a->n; k++) {
            if (nm->kid[0]->kid[k]->kind != N_NAME) AT(l, nm, "names go here");
            e.xs[k] = array(l, a->kid[k]);
            Atom z = size_of(l, a->kid[k], e.xs[k]);
            if (!k) size = z;
            else
                act(l, over, I_CHECK, "zip needs arrays of the same length", 1,
                    op2(l, over, O_EQ, size.type, FLAG, size, z));
        }
        counted(l, loop, NULL, coerce(l, over, whole(l, 0), size.type), size, l->fn->proven ? where : NULL, many,
                elements, &e);
    } else if (nm->kind != N_NAME && nm->kind != N_TUPLE) AT(l, nm, "names go here");
    else if (over->kind == N_NONE && nm->kind == N_TUPLE) AT(l, nm, "say what to go through, as in for (k, v) in d");
    else if (over->kind == N_NONE) {
        const Node *found[32];
        int n = 0;
        indexed(loop->kid[1], str(nm), found, &n, 32);
        if (!n) AT(l, nm, "I can't tell how far '%s' should go: say 'in ...', or use it to index a list", str(nm));
        Atom size = size_of(l, found[0], array(l, found[0]));
        for (int k = 1; k < n; k++)
            act(l, nm, I_CHECK,
                arena_fmt(ly->arena, "'%s' and '%s' have different lengths", str(found[0]), str(found[k])), 1,
                op2(l, nm, O_EQ, size.type, FLAG, size, size_of(l, found[k], array(l, found[k]))));
        counted(l, loop, str(nm), coerce(l, nm, whole(l, 0), size.type), size, where, many, inner, &next);
    } else if (walks(l, loop, nm, over, &next, where, many)) {
    } else if (nm->kind == N_NAME && over->kind == N_CALL && is_name(over->kid[0], "eachindex") && over->kid[1]->n == 1 &&
               !defined(l->g, "eachindex")) {
        const Node *what = over->kid[1]->kid[0];
        Atom xs = l->fn->proven ? array(l, what) : expr(l, what, NULL), size;
        sure(l, what, xs);
        if (is_list(xs.type)) size = size_of(l, over, xs);
        else {
            l->via = l->g->base;
            size = call(l, over, "length", &xs, NULL, 1, INT, true);
        }
        counted(l, loop, str(nm), coerce(l, over, whole(l, 0), size.type), size, where, many, inner, &next);
    } else {
        Atom a = l->fn->proven ? array(l, over) : expr(l, over, NULL);
        sure(l, over, a);
        if (in_base(l, a.type, "Range") || in_base(l, a.type, "Spaced")) {
            walk_value(l, over, nm, a, &next, where, many);
            ly->depth--;
            return;
        }
        Atom xs = is_tuple(a.type) ? a : gone_through(l, over, a);
        Elements e = {&next, nm, over, &xs, 1, l->fn->proven ? NULL : where, nm->kind == N_TUPLE};
        Atom size = is_tuple(xs.type) ? coerce(l, over, whole(l, xs.type->nfield), INT) : size_of(l, over, xs);
        counted(l, loop, NULL, coerce(l, over, whole(l, 0), size.type), size, l->fn->proven ? where : NULL, many,
                elements, &e);
    }
    ly->depth--;
}
static bool defines(const G *g, const Space *home, const char *s, bool outside) {
    for (Def *d = defs_of(g, s); d; d = d->next)
        if (d->home == home && (!outside || d->shared)) return true;
    return false;
}
static bool defined(G *g, const char *s) { return defines(g, g->now, s, false); }
static bool sees(const Space *a, const Space *b) {
    for (int i = 0; i < a->unit->nuse; i++)
        if (a->use[i] == b) return true;
    return b->unit->base;
}
static bool is_operator(const char *s) { return (strchr("+-*/%", *s) && !s[1]) || is_same(s, "negative"); }
/* What the compiler itself knows, without a definition in the library */
static bool knows(const char *s) {
    static const char *const f[] = {"print", "pass",   "write",   "check",    "hash",      "before", "same",
                                    "add",   "fill", "sizeof", "alignof", "offsetof", "layout", "ntuple", "div"};
    for (size_t i = 0; i < sizeof f / sizeof *f; i++)
        if (is_same(f[i], s)) return true;
    return yields(s);
}
static bool is_builtin(const G *g, const char *s) { return !no_base(g) && knows(s); } /* they come with base, so a context without it does not have them either */
/* Which function a name means. A name can have many definitions, in many files, and the values decide (see call, in calls.c):

       1. the definitions of this very file, if one fits
       2. all others that can be seen, in the files it uses and in Lily's library: the one whose types say most
       3. if two say equally much, nobody can know, so Lily asks

   These give the file to look in: this one, the only other one that has the name, or `every` for all of them. */
static const Space *elsewhere_named(const G *g, const char *s) {
    const Space *home = NULL;
    for (int i = 0; i < g->now->unit->nuse; i++) {
        const Space *u = g->now->use[i];
        if (!defines(g, u, s, true) || (home && home->unit->std && u->unit->std))
            continue; /* Lily's own library is one */
        if (home) return g->every;
        home = u;
    }
    bool ours = g->base != g->now && (defines(g, g->base, s, true) || is_builtin(g, s));
    if (home && !home->unit->std && ours) return g->every;
    return home ? home : defines(g, g->base, s, true) && g->base != g->now ? g->base : NULL;
}
static const Space *whose(L *l, const Node *at, const char *s) {
    (void)at;
    return is_operator(s) || defined(l->g, s) ? l->g->now : elsewhere_named(l->g, s);
}
/* The same for a call, which may say itself where the name comes from: code from a package does, and so does base.sum(...) */
static const Space *meant(L *l, const Node *call, const char *s) {
    const Node *f = call->kind == N_CALL ? call->kid[0] : NULL;
    Space *from = f && f->kind == N_NAME && f->n > 1 ? space_named(l->g, f->kid[1]->text) : NULL;
    if (!from) return whose(l, call, s);
    Space *was = enter(l->g, from);
    const Space *home = whose(l, call, s);
    enter(l->g, was);
    return home;
}
/* Is d one of the definitions that a name of `home` means here? Everything in Lily's own library counts as one: reading a file, reading
   an address and reading a number are all called read, whichever of its modules you use. */
static bool among(const G *g, const Space *home, const Def *d) {
    if (d->home == home) return true;
    if (home == g->every && home) return d->shared && sees(g->now, d->home);
    return home && home->unit->std && d->home->unit->std && d->shared && d->home != g->now && sees(g->now, d->home);
}
static bool several(const Node *loop) { return loop->kid[0]->n > 1 || loop->kid[0]->kid[0]->kid[0]->n > 1; }
static void run_body(L *l, void *b) { block(l, b, DROP, NULL); }
typedef struct {
    const Node *body;
    Instr *start;
    Type *want;
    bool product, other; /* other: these are no numbers, so the library does it */
    Op best;
} Total;
static void add_up(L *l, void *p) {
    Total *t = p;
    Atom a = settle(l, t->body, block(l, t->body, VALUE, t->want), t->want);
    if (l->dead) return;
    if (!is_num(a.type)) {
        if (l->fn->proven) AT(l, t->body, "I can only add up numbers in proven code, not %s", type_text(l, a.type));
        t->other = true;
        return;
    }
    Value *v = t->start->out;
    v->type = t->start->type = t->start->arg[0].type = a.type;
    set(l, t->body, v, op2(l, t->body, t->best ? t->best : t->product ? O_MUL : O_ADD, a.type, a.type, of(v), a));
}
typedef struct {
    const Node *body;
    Instr *list;
    Type *want;
} Made;
static void add_to_list(L *l, const Node *at, Value *xs, Atom a) { act(l, at, I_ADD, NULL, 2, of(xs), a); }
static Instr *new_list(L *l, const Node *at, Type *t) {
    Instr *x = let(l, at, O_ROOM, t, t, 0);
    x->out->var = x->out->grows = true;
    return x;
}
static Type *list_of(L *l, const Node *at, Type *elem) {
    (void)at;
    Arena *was = l->ly->arena;
    l->ly->arena = l->g->keep;
    Type *t = type_array(l->ly, elem);
    l->ly->arena = was;
    return t;
}
static void keep_one(L *l, void *p) { /* squares = for x in xs: x * x */
    Made *m = p;
    Atom a = block(l, m->body, VALUE, m->want);
    if (l->dead) return;
    a = m->want ? coerce(l, m->body, a, m->want) : settle(l, m->body, a, NULL);
    if (!m->want || a.type != m->want) sure(l, m->body, a); /* a list of Int? may hold none */
    if (a.type == NOTHING) AT(l, m->body, "nothing here gives a value to put in the list");
    Value *v = m->list->out;
    v->type = m->list->type = list_of(l, m->body, a.type);
    add_to_list(l, m->body, v, a);
}
typedef struct {
    const Node *body;
    Value *ok;
} Law;
static void hold(L *l, void *p) {
    Law *w = p;
    Atom c = block(l, w->body, VALUE, FLAG);
    if (l->dead) return;
    if (c.type != FLAG) AT(l, w->body, "a law must be a yes-or-no condition");
    set(l, w->body, w->ok, op2(l, w->body, O_AND, FLAG, FLAG, of(w->ok), c));
}
