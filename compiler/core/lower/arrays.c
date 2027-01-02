/* A part of lower.c. Arrays: [1, 2] and [1 2; 3 4] as they are written, a[0, ..] and a[1..2, [0, 2]] for several places at once, and giving
   those places new values. The work is done by functions of the base library; here it is found out which one is meant. */

/* ---- lists and the values in them */
/* The values v, which were written at these places, as one list */
static Atom gather(L *l, const Node *n, const Node *const *at, Atom *v, int many, Type *t) {
    Type *fixed = t;
    bool real = false;
    for (int i = 0; i < many; i++) real |= v[i].kind == A_FLOAT;
    for (int i = 0; i < many && !t; i++) t = v[i].type;
    if (!t) t = real ? REAL : INT;
    for (int i = 0; i < many && !fixed; i++) {
        Type *more = v[i].type ? both_are(l, t, v[i].type, n) : t;
        if (more) t = more;
    }
    if (real && !fixed && is_int(t) && promotes(l)) t = REAL;
    if (t->kind == T_NOTHING) AT(l, n, "'%s' gives no value to put in a list", show(l, at[0]));
    for (int i = 0; i < many; i++) v[i] = apart(l, at[i], coerce(l, at[i], v[i], t));
    Arena *was = l->ly->arena;
    l->ly->arena = l->g->keep;
    Type *a = type_array(l->ly, t);
    l->ly->arena = was;
    Instr *x = let(l, n, O_LIST, a, a, 0);
    x->arg = v;
    x->narg = many;
    return of(x->out);
}
static Node *number_node(L *l, const Node *at, long long k) {
    return node_new(l->ly, N_NUM, at->line, at->col, 1, node_str(l->ly, arena_fmt(l->ly->arena, "%lld", k), at->line, at->col));
}
static Node *tuple_node(L *l, const Node *at, Node *parts) { return node_new(l->ly, N_TUPLE, at->line, at->col, 1, parts); }
static Node *ones(L *l, const Node *at, int n) { /* (1, 1, 1) tells a function of the library how many dimensions are meant */
    Node *all = node_new(l->ly, N_LIST, at->line, at->col, 0);
    while (n--) node_add(l->ly, all, number_node(l, at, 1));
    return tuple_node(l, at, all);
}
static int dims_in(const L *l, const Type *t) { return in_base(l, t, "Array") ? (int)t->arg[1]->count : 1; }
static Node *list_node(L *l, const Node *at, Node *values) { return node_new(l->ly, N_ARRAY, at->line, at->col, 1, values); }

/* ---- [1 2; 3 4] and [a b; c d], where a to d are single values or arrays */
enum { MOST_DIMS = 16 };
typedef struct {
    const Node **at;
    Atom *v;
    long long (*pos)[MOST_DIMS];
    int n, cap, next;
} Leaves;
static void find_leaves(L *l, const Node *n, Leaves *s, Type *like) { /* worked out in the order in which they are written */
    if (n->kind == N_GRID) {
        if (atoi(n->kid[0]->text) >= MOST_DIMS) AT(l, n, "an array can be written with up to %d dimensions", MOST_DIMS);
        for (int i = 0; i < n->kid[1]->n && !l->dead; i++) find_leaves(l, n->kid[1]->kid[i], s, like);
        return;
    }
    if (s->n == s->cap) {
        Leaves old = *s;
        s->cap = old.cap ? 2 * old.cap : 16;
        s->at = arena_get(l->ly->arena, (size_t)s->cap * sizeof *s->at);
        s->v = arena_get(l->ly->arena, (size_t)s->cap * sizeof *s->v);
        s->pos = arena_get(l->ly->arena, (size_t)s->cap * sizeof *s->pos);
        if (old.n) {
            memcpy(s->at, old.at, (size_t)old.n * sizeof *s->at);
            memcpy(s->v, old.v, (size_t)old.n * sizeof *s->v);
        }
    }
    Atom a = expr(l, n, like);
    if (l->dead) return;
    if (a.type == NOTHING) AT(l, n, "'%s' gives no value to put in an array", show(l, n));
    s->at[s->n] = n;
    s->v[s->n++] = a;
}
/* What is in an array or a range. NULL for a single value */
static Type *inside_of(L *l, const Type *t) {
    if (is_list(t)) return t->elem;
    return in_base(l, t, "Array") || in_base(l, t, "Range") || in_base(l, t, "Spaced") ? t->arg[0] : NULL;
}
static void measure(L *l, const Node *n, long long *len) { /* how long it is in each dimension, if it has only single values */
    for (int i = 0; i < MOST_DIMS; i++) len[i] = 1;
    if (n->kind != N_GRID) return;
    const int d = atoi(n->kid[0]->text);
    long long sum = 0, other[MOST_DIMS];
    for (int i = 0; i < n->kid[1]->n; i++) {
        const Node *p = n->kid[1]->kid[i];
        measure(l, p, i ? other : len);
        for (int k = 0; i && k < MOST_DIMS; k++) {
            if (k == d || other[k] == len[k]) continue;
            if (d == 0 && k == 1) AT(l, p, "this row has %lld value%s, and the first one has %lld", other[1], other[1] == 1 ? "" : "s", len[1]);
            AT(l, p, "this part has length %lld in dimension %d, and the first one has %lld", other[k], k, len[k]);
        }
        sum += i ? other[d] : len[d];
    }
    len[d] = sum;
}
static void lay_out(L *l, const Node *n, Leaves *s, const long long *from) { /* where each value belongs */
    if (n->kind != N_GRID) {
        memcpy(s->pos[s->next++], from, sizeof *s->pos);
        return;
    }
    const int d = atoi(n->kid[0]->text);
    long long at[MOST_DIMS], len[MOST_DIMS];
    memcpy(at, from, sizeof at);
    for (int i = 0; i < n->kid[1]->n; i++) {
        lay_out(l, n->kid[1]->kid[i], s, at);
        measure(l, n->kid[1]->kid[i], len);
        at[d] += len[d];
    }
}
static int dims_of(const Node *n) { /* how many dimensions the way it is written gives it */
    int most = n->kind == N_GRID ? atoi(n->kid[0]->text) + 1 : 0;
    for (int i = 0; n->kind == N_GRID && i < n->kid[1]->n; i++) {
        int k = dims_of(n->kid[1]->kid[i]);
        if (k > most) most = k;
    }
    return most;
}
static Node *put_together(L *l, const Node *n, Leaves *s, int dims) {
    if (n->kind != N_GRID) {
        const int k = s->next++;
        const Type *t = s->v[k].type;
        Node *x = word_node(l, n, arena_fmt(l->ly->arena, ".part %d", k));
        if (!inside_of(l, t)) x = list_node(l, n, node_new(l->ly, N_LIST, n->line, n->col, 1, x));
        return is_list(t) && dims == 1 ? x : from_base(l, n, "raised", node_new(l->ly, N_LIST, n->line, n->col, 2, x, ones(l, n, dims)));
    }
    Node *parts = node_new(l->ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < n->kid[1]->n; i++) node_add(l->ly, parts, put_together(l, n->kid[1]->kid[i], s, dims));
    return from_base(l, n, "catall", node_new(l->ly, N_LIST, n->line, n->col, 2, list_node(l, n, parts), number_node(l, n, atoi(n->kid[0]->text))));
}
static Atom grid_value(L *l, const Node *n, Type *want) {
    if (l->fn->proven) AT(l, n, "proven code can't use arrays of more than one dimension yet");
    if (can_fail(want)) want = want->ftype[0];
    Leaves s = {0};
    Atom out = {.type = NOTHING};
    find_leaves(l, n, &s, want ? inside_of(l, want) : NULL);
    if (l->dead) return out;
    int dims = dims_of(n);
    Type *in = NULL;
    bool single = true;
    for (int i = 0; i < s.n; i++) {
        Type *t = s.v[i].type ? inside_of(l, s.v[i].type) : NULL;
        if (t && !in) in = t;
        single = single && !t;
        if (dims_in(l, s.v[i].type) > dims) dims = dims_in(l, s.v[i].type);
    }
    Bind *env = l->env;
    if (!single) {
        for (int i = 0; i < s.n; i++) {
            if (!s.v[i].type) s.v[i] = coerce(l, s.at[i], s.v[i], in);
            bind_atom(l, arena_fmt(l->ly->arena, ".part %d", i), s.v[i]);
        }
        out = expr(l, put_together(l, n, &s, dims), NULL);
        l->env = env;
        return out;
    }
    long long len[MOST_DIMS], zero[MOST_DIMS] = {0};
    measure(l, n, len);
    lay_out(l, n, &s, zero);
    const Node **at = arena_get(l->ly->arena, (size_t)s.n * sizeof *at);
    Atom *v = arena_get(l->ly->arena, (size_t)s.n * sizeof *v);
    for (int i = 0; i < s.n; i++) { /* the first dimension lies together */
        long long p = 0;
        for (int d = dims; d--;) p = p * len[d] + s.pos[i][d];
        at[p] = s.at[i];
        v[p] = s.v[i];
    }
    Atom all = gather(l, n, at, v, s.n, want ? inside_of(l, want) : NULL);
    if (dims < 2) return all;
    Node *shape = node_new(l->ly, N_LIST, n->line, n->col, 0);
    for (int d = 0; d < dims; d++) node_add(l->ly, shape, number_node(l, n, len[d]));
    bind_atom(l, ".cells", all);
    out = expr(l, from_base(l, n, "shaped", node_new(l->ly, N_LIST, n->line, n->col, 2, word_node(l, n, ".cells"), tuple_node(l, n, shape))), NULL);
    l->env = env;
    return out;
}

/* ---- several places at once */
static bool is_position(const Type *t) { return is_tuple(t) && all_one(t) && t->ftype[0] == INT; } /* (1, 2): one place in all dimensions */
/* Is this one place, or are there several? A list of whole numbers says which, and a list of yes and no says so for every place. */
static bool many_places(L *l, const Node *n, const Type *t) {
    const Type *in = inside_of(l, t);
    if (!in) return false;
    if (in != INT && in != FLAG && !is_position(in))
        AT(l, n, "'%s' has values of type %s in it; places are whole numbers, or true and false for every place", show(l, n), type_text(l, in));
    return true;
}
static Atom place_atom(L *l, const Node *n, Atom xs, int i, int many) {
    Bind *env = l->env;
    say_last(l, n, xs, i, many);
    Atom a = settle(l, n, expr(l, n, INT), INT);
    l->env = env;
    if (!l->dead && a.type != INT && !(many == 1 && is_position(a.type)) && !inside_of(l, a.type))
        AT(l, n, "'%s' is %s, and a place is a whole number of type Int, a range or a list of them", show(l, n), type_text(l, a.type));
    return a;
}
/* One place counts through all values, and otherwise there is one for each dimension */
static void right_many(L *l, const Node *n, const Type *t, int places) {
    const int dims = dims_in(l, t);
    if (places != 1 && places != dims)
        AT(l, n, dims == 1 ? "a list has one dimension, and here are %d places" : "here are %d places for an array of %d dimensions; a[i, j] has one for each, and a[i] counts through all values", places, dims);
}
static Atom from_library(L *l, const Node *n, const char *s, Atom a, Atom b) {
    Atom v[2] = {a, b};
    l->via = l->g->base;
    return call(l, n, s, v, NULL, 2, NULL, true);
}
static Atom shape_of(L *l, const Node *n, Atom a) { return get(l, n, a, field_of(a.type, "shape")); }
static Atom cells_of(L *l, const Node *n, Atom a) { return is_list(a.type) ? a : get(l, n, a, field_of(a.type, "data")); }
/* Where in the values of this array is a[i, j], a[i] or a[(i, j)]? */
static Atom one_place(L *l, const Node *n, Atom a, Atom *v, int many) {
    right_many(l, n, a.type, many);
    if (many == 1 && v[0].type == INT) return from_library(l, n, "place", size_of(l, n, cells_of(l, n, a)), v[0]);
    Atom at = many == 1 ? v[0] : tuple_of(l, n, v, many);
    if (at.type->nfield != dims_in(l, a.type)) right_many(l, n, a.type, at.type->nfield > 1 ? at.type->nfield : 2);
    return from_library(l, n, "place", shape_of(l, n, a), at);
}
/* The places for a[.., [0, 2], 1], as four values that the library needs: how long each dimension is, where in each of them, and the
   shape of what is there, in which a dimension with a single place is gone. The lists of places get names, so they are worked out once. */
typedef struct { Node *space, *at, *shape; } Places;
static Places name_places(L *l, const Node *n, Atom a, Atom *v, const Node *at) {
    Node *space = node_new(l->ly, N_LIST, n->line, n->col, 0), *lists = node_new(l->ly, N_LIST, n->line, n->col, 0), *shape = node_new(l->ly, N_LIST, n->line, n->col, 0);
    right_many(l, n, a.type, at->n);
    for (int i = 0; i < at->n; i++) {
        const Type *in = inside_of(l, v[i].type);
        Atom long_ = at->n > 1 ? get(l, n, shape_of(l, n, a), i) : size_of(l, n, cells_of(l, n, a));
        Atom p = from_library(l, at->kid[i], "places", v[i], is_position(in) ? shape_of(l, n, a) : long_);
        const char *s = arena_fmt(l->ly->arena, ".places %d", i), *k = arena_fmt(l->ly->arena, ".length %d", i);
        bind_atom(l, s, p);
        bind_atom(l, k, long_);
        node_add(l->ly, space, word_node(l, n, k));
        node_add(l->ly, lists, word_node(l, n, s));
        if (many_places(l, at->kid[i], v[i].type)) node_add(l->ly, shape, from_base(l, n, "length", node_new(l->ly, N_LIST, n->line, n->col, 1, word_node(l, n, s))));
    }
    return (Places){tuple_node(l, n, space), tuple_node(l, n, lists), tuple_node(l, n, shape)};
}
static Node *part_node(L *l, const Node *n, const char *cells, Places p) {
    return from_base(l, n, "part", node_new(l->ly, N_LIST, n->line, n->col, 4, word_node(l, n, cells), p.space, p.at, p.shape));
}
/* a[i, j] on an array of several dimensions: one value, or a part of it */
static Atom array_index(L *l, const Node *n, Atom a, Type *want) {
    const Node *at = n->kid[1];
    Atom *v = arena_get(l->ly->arena, ((size_t)at->n + 1) * sizeof *v);
    bool part = false;
    right_many(l, n, a.type, at->n);
    for (int i = 0; i < at->n; i++) {
        v[i] = place_atom(l, at->kid[i], a, i, at->n);
        if (l->dead) return (Atom){.type = NOTHING};
        part = many_places(l, at->kid[i], v[i].type) || part;
    }
    Atom cells = cells_of(l, n, a);
    if (!part) {
        Atom got = op2(l, n, O_LOAD, NULL, cells.type->elem, cells, one_place(l, n, a, v, at->n));
        l->out->at[l->out->n - 1]->slot = 1; /* what the list inside has is not what the reader asked about */
        return got;
    }
    Bind *env = l->env;
    bind_atom(l, ".cells", cells);
    Atom out = expr(l, part_node(l, n, ".cells", name_places(l, n, a, v, at)), want);
    l->env = env;
    return out;
}
static Type *type_only(L *l, const Node *n, Atom xs, int i, int many) { /* xs: of no type if this is not an index */
    Block *now = l->out;
    const int before = now->n;
    Bind *env = l->env;
    if (xs.type) say_last(l, n, xs, i, many);
    Atom a = expr(l, n, xs.type ? INT : NULL);
    l->env = env;
    l->out = now;
    now->n = before;
    return a.type;
}
/* a[0, ..] = xs, xs[1..3] = ys, a .= 0 and a[0, ..] .+= 1. False if it is an ordinary assignment after all */
static bool put_several(L *l, const Node *n, const Node *t, const char *o, const Node *e) {
    const bool dot = o[0] == '.';
    if (l->fn->proven || l->dead) return false;
    if (t->kind != N_INDEX && (!dot || (t->kind != N_NAME && t->kind != N_FIELD))) return false;
    const Node *of_what = t->kind == N_INDEX ? t->kid[0] : t;
    const Node *r = root_of(t);
    if (r->kind != N_NAME || !find(l->env, str(r))) return false;
    Type *type = type_only(l, of_what, (Atom){0}, 0, 0);
    if (!is_list(type) && !in_base(l, type, "Array")) return false;
    Bind *env = l->env;
    Places p = {0};
    Atom xs;
    if (t->kind == N_INDEX) {
        const Node *at = t->kid[1];
        right_many(l, t, type, at->n);
        bool any = false, plain = true;
        for (int i = 0; i < at->n && !any; i++) any = is_range(at->kid[i], NULL);
        if (!any) {
            for (int i = 0; i < at->n; i++) plain = plain && written_down(at->kid[i]);
            if (plain) return false;
            Block *now = l->out;
            const int before = now->n;
            xs = expr(l, of_what, NULL);
            for (int i = 0; i < at->n && !any; i++) any = many_places(l, at->kid[i], type_only(l, at->kid[i], xs, i, at->n));
            l->out = now;
            now->n = before;
            if (!any) return false;
        }
        xs = expr(l, of_what, NULL);
        Atom *v = arena_get(l->ly->arena, (size_t)at->n * sizeof *v);
        for (int i = 0; i < at->n; i++) v[i] = place_atom(l, at->kid[i], xs, i, at->n);
        p = name_places(l, n, xs, v, at);
    } else xs = expr(l, of_what, NULL);
    bind_atom(l, ".cells", cells_of(l, n, xs));
    if (!is_same(o, "=") && !is_same(o, ".=")) /* xs[1..3] += ys, a .*= 2. The places are worked out once: a[next(var n), ..] .+= 1 */
        e = node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, arena_text(l->ly->arena, o, strlen(o) - 1), n->line, n->col), p.at ? part_node(l, t, ".cells", p) : (Node *)t, (Node *)e);
    Type *in = inside_of(l, type);
    Atom a = expr(l, e, e->kind == N_ARRAY ? list_of(l, e, in) : e->kind == N_GRID ? type : is_num(in) && !dotted(e) ? in : NULL);
    if (l->dead) return true;
    if (!a.type) a = coerce(l, e, a, in);
    if (!dot && !inside_of(l, a.type))
        AT(l, n, "'%s' is several places, and this is one value; to put it into each of them, write %s .= %s", show(l, t), show(l, t), show(l, e));
    bind_atom(l, ".new", a);
    Node *new = word_node(l, e, ".new"), *args = node_new(l->ly, N_LIST, n->line, n->col, 1, word_node(l, n, ".cells"));
    if (dot) /* a length of 1 is stretched, and a single value goes everywhere */
        new = from_base(l, n, "spreadover", node_new(l->ly, N_LIST, n->line, n->col, 2, new, p.at ? p.shape : from_base(l, n, "size", node_new(l->ly, N_LIST, n->line, n->col, 1, (Node *)t))));
    if (p.at) {
        node_add(l->ly, args, p.space);
        node_add(l->ly, args, p.at);
        if (!dot) node_add(l->ly, args, p.shape);
    }
    node_add(l->ly, args, new);
    call_with(l, n, !p.at ? "putall" : dot ? "putvalues" : "putpart", l->g->base, args, NULL, true);
    l->env = env;
    return true;
}
