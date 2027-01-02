/* A part of lower.c. Tuples: (1, "a") and NTuple[Int, 3]. And whole numbers as a part of a type, such as the 3 in there.

   A tuple is a type with fields like any other, so it lives in registers and never needs memory of its own. The compiler writes one down for
   each length, the first time that somebody uses it. If all parts have one type, (Int, Int, Int) is also an NTuple[Int, 3], which can be
   indexed with a place that is only known while the program runs. How long it is, is always known while compiling. */

static const char *const tuple_field[] = {"first", "second", "third"};
static Node *word_at(Ly *ly, const Node *at, const char *s) { return node_new(ly, N_NAME, at->line, at->col, 1, node_str(ly, s, at->line, at->col)); }
/* type Tuple2[part0, part1]: first: part0, second: part1. Nobody can write these names, and nobody has to */
static TypeDef *tuple_def(G *g, const Node *at, int n) {
    Ly *ly = g->ly;
    if (n < 1) AT(&(L){.ly = ly}, at, "there is nothing between these parentheses; 'none' stands for nothing");
    if (n > MOST_CELLS) AT(&(L){.ly = ly}, at, "a tuple can have at most %d parts; for more, use a list", MOST_CELLS);
    for (TypeDef *d = g->tuples; d; d = d->next)
        if (d->nparam == n) return d;
    Arena *was = ly->arena;
    ly->arena = g->keep;
    const Node here = {.line = 1, .col = 1};
    at = &here;
    Node *none = node_new(ly, N_LIST, 1, 1, 0), *fields = node_new(ly, N_LIST, 1, 1, 0), *params = node_new(ly, N_LIST, 1, 1, 0);
    TypeDef *d = arena_get(g->keep, sizeof *d);
    d->param = arena_get(g->keep, (size_t)n * sizeof *d->param);
    for (int i = 0; i < n; i++) {
        d->param[i] = arena_fmt(g->keep, "part%d", i);
        node_add(ly, params, word_at(ly, at, d->param[i]));
        node_add(ly, fields, node_new(ly, N_DECLARE, 1, 1, 5, none, node_str(ly, i < 3 ? tuple_field[i] : arena_fmt(g->keep, "part%d", i), 1, 1),
                                      word_at(ly, at, d->param[i]), none, node_new(ly, N_NONE, 1, 1, 0)));
    }
    d->name = arena_fmt(g->keep, "Tuple%d", n);
    d->node = node_new(ly, N_TYPE, 1, 1, 4, none, node_new(ly, N_INDEX, 1, 1, 2, word_at(ly, at, d->name), params), none, node_new(ly, N_BLOCK, 1, 1, 1, fields));
    d->nparam = n;
    d->from = g->base ? g->base : &g->space[0];
    d->tuple = d->shared = true;
    d->next = g->tuples;
    g->tuples = d;
    ly->arena = was;
    return d;
}
static bool array_name(const char *);
static bool is_tuple(const Type *t) { return t && t->tuple; }
static bool all_one(const Type *t) { /* is it an NTuple? */
    for (int i = 1; i < t->nfield; i++)
        if (t->ftype[i] != t->ftype[0]) return false;
    return true;
}
/* a whole number as a part of a type. Each exists once, so types can still be compared by address */
static Type *count_type(G *g, long long n) {
    for (Type *t = g->counts; t; t = t->next_choice)
        if (t->count == n) return t;
    Type *t = arena_get(g->keep, sizeof *t);
    *t = (Type){.kind = T_STRUCT, .name = arena_fmt(g->keep, "%lld", n), .counts = true, .count = n, .next_choice = g->counts};
    return g->counts = t;
}
/* N, 3, N + 1: a number in a type. Is it known? */
static bool count_of(L *l, const Node *n, const TypeBind *env, long long *out) {
    if (n->kind == N_NUM) return plain_int(n, out);
    if (n->kind == N_NAME) {
        const Type *t = lookup_type((TypeBind *)env, str(n));
        if (t && !t->counts) AT(l, n, "'%s' is the type %s here, and a whole number is needed", str(n), type_text(l, t));
        if (t) *out = t->count;
        return t != NULL;
    }
    if (n->kind != N_BINARY) return false;
    const char *o = n->kid[0]->text;
    long long a, b;
    if (o[1] || !strchr("+-*", *o) || !count_of(l, n->kid[1], env, &a) || !count_of(l, n->kid[2], env, &b)) return false;
    if (a > 1 << 20 || a < -(1 << 20) || b > 1 << 20 || b < -(1 << 20)) AT(l, n, "this number is too large to be a part of a type");
    *out = *o == '+' ? a + b : *o == '-' ? a - b : a * b;
    return true;
}
static bool is_count(const Node *n) {
    return n->kind == N_NUM || (n->kind == N_BINARY && !n->kid[0]->text[1] && strchr("+-*", n->kid[0]->text[0]));
}
static bool is_ntuple(const Node *n) { return n->kind == N_INDEX && is_name(n->kid[0], "NTuple"); }
static Type *resolve_ntuple(L *l, const Node *n, bool must) {
    if (n->kid[1]->n != 2) AT(l, n, "NTuple takes the type of its parts, and how many there are, as in NTuple[Int, 3]");
    long long many;
    if (!count_of(l, n->kid[1]->kid[1], l->types, &many)) {
        if (must) AT(l, n->kid[1]->kid[1], "I can't work out how many parts '%s' is", show(l, n->kid[1]->kid[1]));
        return NULL;
    }
    Type *e = resolve(l, n->kid[1]->kid[0], must);
    if (!e) return NULL;
    TypeDef *d = tuple_def(l->g, n, (int)(many < 0 ? 0 : many > INT32_MAX ? INT32_MAX : many));
    Type **arg = arena_get(l->ly->arena, (size_t)many * sizeof *arg);
    for (long long i = 0; i < many; i++) arg[i] = e;
    return make_struct(l, d, arg, n);
}
static int fits_count(L *l, const Node *p, Type *t, TypeBind **env) { /* N against the 3 of a type */
    long long n;
    if (!t->counts) return -1;
    if (count_of(l, p, *env, &n)) return n == t->count ? 3 : -1;
    if (p->kind != N_NAME) return 1; /* N + 1, and nobody has said yet what N is */
    *env = bind_type(l->g->keep, *env, str(p), t);
    return 1;
}
static int fits_ntuple(L *l, const Node *p, Type *t, TypeBind **env) {
    if (!is_tuple(t) || p->kid[1]->n != 2) return -1;
    for (int i = 0; i < t->nfield; i++)
        if (fits(l, p->kid[1]->kid[0], t->arg[i], env) < 0) return -1;
    const bool sure = !has_letter(l, p);
    const int k = fits_count(l, p->kid[1]->kid[1], count_type(l->g, t->nfield), env);
    return k < 0 ? -1 : sure ? 3 : 2;
}
/* is parameter number k of this type a number, as the N of Array[T, N]? */
static bool counts_in(const Node *n, const char *s) {
    if (is_ntuple(n) && n->kid[1]->n == 2 && is_name(n->kid[1]->kid[1], s)) return true;
    for (int i = 0; i < n->n; i++)
        if (counts_in(n->kid[i], s)) return true;
    return false;
}
static bool is_counting_place(L *l, const Node *n, int k) {
    if (is_ntuple(n) || (n->kid[0]->kind == N_NAME && array_name(str(n->kid[0])))) return k == 1;
    const TypeDef *d = n->kid[0]->kind == N_NAME || n->kid[0]->kind == N_FIELD ? named_type(l, n->kid[0]) : NULL;
    return d && k < d->nparam && counts_in(d->node->kid[3], d->param[k]);
}
