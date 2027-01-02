/* A part of lower.c. t[i], t[1..] and ntuple(f, 3): working with the parts of a tuple. */

static bool known_place(L *l, const Node *n, Atom a, int many, int *out) { /* is it clear while compiling which part this is? */
    if (a.kind != A_INT || (a.type && a.type != INT && a.type->kind != T_I32)) return false;
    if (a.i < 0 || a.i >= many) AT(l, n, "there is no part %lld here: a tuple of %d has the parts 0 to %d", (long long)a.i, many, many - 1);
    *out = (int)a.i;
    return true;
}
/* a number that is worked out from numbers that are known: last, N - 1, 2. No instruction is made for it */
static bool known_number(L *l, const Node *n, Atom *out) {
    if (n->kind == N_BINARY && !n->kid[0]->text[1] && strchr("+-*", n->kid[0]->text[0])) {
        Atom a, b;
        if (!known_number(l, n->kid[1], &a) || !known_number(l, n->kid[2], &b) || llabs(a.i) > INT32_MAX || llabs(b.i) > INT32_MAX) return false;
        const char o = n->kid[0]->text[0];
        *out = coerce(l, n, whole(l, o == '+' ? a.i + b.i : o == '-' ? a.i - b.i : a.i * b.i), INT);
        return true;
    }
    if (n->kind == N_NUM) {
        long long k;
        if (!plain_int(n, &k)) return false;
        *out = coerce(l, n, whole(l, k), INT);
        return true;
    }
    if (n->kind != N_NAME) return false;
    const Bind *b = find(l->env, str(n));
    if (b) *out = b->lit;
    else {
        const Type *t = lookup_type(l->types, str(n));
        if (!t || !t->counts) return false;
        *out = coerce(l, n, whole(l, t->count), INT);
    }
    return b ? !b->v && b->lit.kind == A_INT : true;
}
/* Part number i, where i is only known while the program runs: one comparison for each part, which a C compiler turns into a move or
   drops if it unrolls the loop around it. */
static Atom part_at(L *l, const Node *n, Atom t, Atom i) {
    int k;
    if (known_place(l, n, i, t.type->nfield, &k)) return get(l, n, t, k);
    if (!all_one(t.type))
        AT(l, n, "the parts of %s have different types, so which one this is has to be known before the program runs, as in t[0] or t[last]",
           type_text(l, t.type));
    const int many = t.type->nfield;
    Node *arms = node_new(l->ly, N_LIST, n->line, n->col, 0);
    Bind *env = l->env;
    bind_atom(l, ".tuple", t);
    bind_atom(l, ".place", i);
    if (!l->within_bounds)
        act(l, n, I_CHECK, arena_fmt(l->ly->arena, "this tuple has the parts 0 to %d, and the place lies outside", many - 1), 1,
            op2(l, n, O_AND, FLAG, FLAG, op2(l, n, O_GE, i.type, FLAG, i, coerce(l, n, whole(l, 0), i.type)),
                op2(l, n, O_LT, i.type, FLAG, i, coerce(l, n, whole(l, many), i.type))));
    Node *other = NULL;
    for (int p = 0; p < many; p++) {
        Node *part = node_new(l->ly, N_BLOCK, n->line, n->col, 1, node_new(l->ly, N_LIST, n->line, n->col, 1,
            node_new(l->ly, N_EXPR, n->line, n->col, 1, node_new(l->ly, N_FIELD, n->line, n->col, 2, word_node(l, n, ".tuple"), node_str(l->ly, t.type->field[p], n->line, n->col)))));
        if (p == many - 1) other = part;
        else
            node_add(l->ly, arms, node_new(l->ly, N_PAIR, n->line, n->col, 2,
                node_new(l->ly, N_COMPARE, n->line, n->col, 2, node_new(l->ly, N_LIST, n->line, n->col, 1, node_str(l->ly, "==", n->line, n->col)),
                         node_new(l->ly, N_LIST, n->line, n->col, 2, word_node(l, n, ".place"), number_node(l, n, p))), part));
    }
    Atom a = many == 1 ? get(l, n, t, 0) : expr(l, node_new(l->ly, N_IF, n->line, n->col, 2, arms, other), NULL);
    l->env = env;
    return a;
}
static Atom tuple_of(L *l, const Node *n, Atom *v, int many) {
    Type **arg = arena_get(l->ly->arena, ((size_t)many + 1) * sizeof *arg);
    TypeDef *d = tuple_def(l->g, n, many);
    for (int i = 0; i < many; i++) {
        v[i] = settle(l, n, v[i], NULL);
        arg[i] = v[i].type;
    }
    return make(l, n, make_struct(l, d, arg, n), v);
}
static Atom tuple_index(L *l, const Node *n, Atom t) {
    const Node *at = n->kid[1];
    if (at->n != 1) AT(l, n, "a tuple has one place for each part, as in t[0]");
    Bind *env = l->env;
    say_last(l, at->kid[0], t, 0, 1);
    Span s;
    if (is_range(at->kid[0], &s)) { /* t[1..]: a shorter tuple */
        Atom a, b;
        int from, to;
        if (s.by || !known_number(l, s.from, &a) || !known_number(l, s.to, &b))
            AT(l, at->kid[0], "which parts of a tuple these are has to be known before the program runs, as in t[1..] or t[0..<2]; items(t) makes a list of them");
        if (!s.with) b.i--;
        if (b.i < a.i) AT(l, at->kid[0], "there is nothing in '%s', and a tuple has at least one part", show(l, at->kid[0]));
        known_place(l, at->kid[0], a, t.type->nfield, &from);
        known_place(l, at->kid[0], b, t.type->nfield, &to);
        Atom *v = arena_get(l->ly->arena, (size_t)(to - from + 1) * sizeof *v);
        for (int i = from; i <= to; i++) v[i - from] = get(l, n, t, i);
        l->env = env;
        return tuple_of(l, n, v, to - from + 1);
    }
    Atom i;
    if (!known_number(l, at->kid[0], &i)) i = settle(l, at->kid[0], expr(l, at->kid[0], INT), INT);
    l->env = env;
    if (i.type != INT && i.type->kind != T_I32)
        AT(l, at->kid[0], "'%s' is %s, and a place in a tuple is a whole number of type Int", show(l, at->kid[0]), type_text(l, i.type));
    return part_at(l, n, t, i);
}
/* ntuple(i => xs[i] + 1, 3): the tuple (f(0), f(1), f(2)) */
static Atom ntuple(L *l, const Node *n, const Node *args) {
    Atom many, f = expr(l, args->kid[0], NULL);
    if (!known_number(l, args->kid[1], &many))
        AT(l, args->kid[1], "how many parts a tuple has must be known before the program runs, as in ntuple(f, 3); for other lengths, make a list: for i in 0..<n: f(i)");
    if (many.i < 1 || many.i > MOST_CELLS) AT(l, args->kid[1], "a tuple has 1 to %d parts, not %lld", MOST_CELLS, (long long)many.i);
    Atom *v = arena_get(l->ly->arena, (size_t)many.i * sizeof *v);
    for (int i = 0; i < (int)many.i; i++) v[i] = call_value(l, n, f, node_new(l->ly, N_LIST, n->line, n->col, 1, number_node(l, n, i)), NULL);
    return l->dead ? (Atom){.type = NOTHING} : tuple_of(l, n, v, (int)many.i);
}
