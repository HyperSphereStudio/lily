/* A part of lower.c. Grids: [1 2; 3 4] as it is written, g[0, ..] and g[1..2, [0, 2]] for several places at once, and giving those
   places new values. The work is done by functions of the base library; here it is found out which one is meant. */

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
static Node *list_node(L *l, const Node *at, Node *values) { return node_new(l->ly, N_ARRAY, at->line, at->col, 1, values); }

/* ---- [1 2; 3 4] and [a b; c d], where a to d are single values, lists or grids */
enum { MOST_DIMS = 16 };
typedef struct {
    const Node **at;
    Atom *v;
    long long (*pos)[MOST_DIMS];
    int n, cap, next;
} Leaves;
static void find_leaves(L *l, const Node *n, Leaves *s, Type *like) { /* worked out in the order in which they are written */
    if (n->kind == N_GRID) {
        if (atoi(n->kid[0]->text) >= MOST_DIMS) AT(l, n, "a grid can be written with up to %d dimensions", MOST_DIMS);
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
    if (a.type == NOTHING) AT(l, n, "'%s' gives no value to put in a grid", show(l, n));
    s->at[s->n] = n;
    s->v[s->n++] = a;
}
/* What is in a list, a range or a grid. NULL for a single value */
static Type *inside_of(L *l, const Type *t) {
    if (is_list(t)) return t->elem;
    return in_base(l, t, "Grid") || in_base(l, t, "Range") || in_base(l, t, "Spaced") ? t->arg[0] : NULL;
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
static Node *put_together(L *l, const Node *n, Leaves *s, bool list) {
    if (n->kind != N_GRID) {
        const int k = s->next++;
        const Type *t = s->v[k].type;
        Node *x = word_node(l, n, arena_fmt(l->ly->arena, ".part %d", k));
        if (in_base(l, t, "Grid")) return x;
        if (!inside_of(l, t)) x = list_node(l, n, node_new(l->ly, N_LIST, n->line, n->col, 1, x));
        else if (!is_list(t)) x = from_base(l, n, "items", node_new(l->ly, N_LIST, n->line, n->col, 1, x));
        return list ? x : from_base(l, n, "grid", node_new(l->ly, N_LIST, n->line, n->col, 1, x));
    }
    Node *parts = node_new(l->ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < n->kid[1]->n; i++) node_add(l->ly, parts, put_together(l, n->kid[1]->kid[i], s, list));
    Node *args = node_new(l->ly, N_LIST, n->line, n->col, 1, list_node(l, n, parts));
    if (!list) node_add(l->ly, args, number_node(l, n, atoi(n->kid[0]->text)));
    return from_base(l, n, list ? "joined" : "catall", args);
}
static Atom grid_value(L *l, const Node *n, Type *want) {
    if (l->fn->proven) AT(l, n, "proven code can't use grids yet");
    if (can_fail(want)) want = want->ftype[0];
    Leaves s = {0};
    Atom out = {.type = NOTHING};
    find_leaves(l, n, &s, want ? inside_of(l, want) : NULL);
    if (l->dead) return out;
    const int dims = dims_of(n);
    Type *in = NULL;
    bool grid = dims > 1, single = true;
    for (int i = 0; i < s.n; i++) {
        Type *t = s.v[i].type ? inside_of(l, s.v[i].type) : NULL;
        if (t && !in) in = t;
        single = single && !t;
        grid = grid || in_base(l, s.v[i].type, "Grid");
    }
    Bind *env = l->env;
    if (!single) {
        for (int i = 0; i < s.n; i++) {
            if (!s.v[i].type) s.v[i] = coerce(l, s.at[i], s.v[i], in);
            bind_atom(l, arena_fmt(l->ly->arena, ".part %d", i), s.v[i]);
        }
        out = expr(l, put_together(l, n, &s, !grid), NULL);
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
    if (!grid) return all;
    Node *shape = node_new(l->ly, N_LIST, n->line, n->col, 0);
    for (int d = 0; d < dims; d++) node_add(l->ly, shape, number_node(l, n, len[d]));
    bind_atom(l, ".cells", all);
    out = expr(l, from_base(l, n, "Grid", node_new(l->ly, N_LIST, n->line, n->col, 2, word_node(l, n, ".cells"), list_node(l, n, shape))), NULL);
    l->env = env;
    return out;
}

/* ---- several places at once */
/* Is this one place, or are there several? A list of whole numbers says which, and a list of yes and no says so for every place. */
static bool many_places(L *l, const Node *n, const Type *t) {
    const Type *in = inside_of(l, t);
    if (!in) return false;
    if (in != INT && in != FLAG && !in_base(l, in, "CartesianIndex"))
        AT(l, n, "'%s' has values of type %s in it; places are whole numbers, or true and false for every place", show(l, n), type_text(l, in));
    return true;
}
static Atom place_atom(L *l, const Node *n, Atom xs, int i, int many) {
    Bind *env = l->env;
    say_last(l, n, xs, i, many);
    Atom a = settle(l, n, expr(l, n, INT), INT);
    l->env = env;
    if (!l->dead && a.type != INT && !in_base(l, a.type, "CartesianIndex") && !inside_of(l, a.type))
        AT(l, n, "'%s' is %s, and a place is a whole number of type Int, a range or a list of them", show(l, n), type_text(l, a.type));
    return a;
}
/* The lists of places for [..., ..., ...], and which of the dimensions stay: one with a single place goes away. They get names, and
   args the nodes that stand for them. */
static int name_places(L *l, const Node *n, Atom g, Atom *v, const Node *at, Node *args) {
    Node *lists = node_new(l->ly, N_LIST, n->line, n->col, 0), *stay = node_new(l->ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < at->n; i++) {
        if (many_places(l, at->kid[i], v[i].type)) node_add(l->ly, stay, number_node(l, n, i));
        Atom w[3] = {v[i], g, coerce(l, n, whole(l, i), INT)};
        l->via = l->g->base;
        Atom p = call(l, at->kid[i], at->n == 1 ? "places" : "placesin", w, NULL, at->n == 1 ? 2 : 3, NULL, true);
        const char *s = arena_fmt(l->ly->arena, ".places %d", i);
        bind_atom(l, s, p);
        node_add(l->ly, lists, word_node(l, n, s));
    }
    if (at->n == 1) node_add(l->ly, args, lists->kid[0]);
    else {
        node_add(l->ly, args, list_node(l, n, lists));
        node_add(l->ly, args, list_node(l, n, stay));
    }
    return stay->n;
}
/* g[i, j] on a grid: one value, or a part of it */
static Atom grid_index(L *l, const Node *n, Atom g, Type *want) {
    const Node *at = n->kid[1];
    Atom *v = arena_get(l->ly->arena, ((size_t)at->n + 1) * sizeof *v);
    bool part = false;
    v[0] = g;
    for (int i = 0; i < at->n; i++) {
        v[i + 1] = place_atom(l, at->kid[i], g, i, at->n);
        part = many_places(l, at->kid[i], v[i + 1].type) || part;
    }
    if (!part) {
        l->via = l->g->base;
        Atom i = call(l, n, "place", v, NULL, at->n + 1, INT, true), data = get(l, n, g, field_of(g.type, "data"));
        Atom got = op2(l, n, O_LOAD, NULL, data.type->elem, data, i);
        l->out->at[l->out->n - 1]->slot = 1; /* what the list inside has is not what the reader asked about */
        return got;
    }
    Bind *env = l->env;
    bind_atom(l, ".grid", g);
    Node *args = node_new(l->ly, N_LIST, n->line, n->col, 1, word_node(l, n, ".grid"));
    const int stay = name_places(l, n, g, v + 1, at, args);
    Atom out = expr(l, from_base(l, n, at->n == 1 ? "pick" : "part", args), at->n == 1 || stay > 1 ? want : NULL);
    l->env = env;
    return at->n > 1 && stay == 1 ? get(l, n, out, field_of(out.type, "data")) : out;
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
/* g[0, ..] = xs, xs[1..3] = ys, g .= 0 and g[0, ..] .+= 1. False if it is an ordinary assignment after all */
static bool put_several(L *l, const Node *n, const Node *t, const char *o, const Node *e) {
    const bool dot = o[0] == '.';
    if (l->fn->proven || l->dead) return false;
    if (t->kind != N_INDEX && (!dot || (t->kind != N_NAME && t->kind != N_FIELD))) return false;
    const Node *of_what = t->kind == N_INDEX ? t->kid[0] : t;
    const Node *r = root_of(t);
    if (r->kind != N_NAME || !find(l->env, str(r))) return false;
    Type *type = type_only(l, of_what, (Atom){0}, 0, 0);
    const bool grid = in_base(l, type, "Grid");
    if (!grid && !is_list(type)) return false;
    Node *args = node_new(l->ly, N_LIST, n->line, n->col, 1, node_new(l->ly, N_UNARY, t->line, t->col, 2, node_str(l->ly, "var", t->line, t->col), (Node *)of_what));
    Bind *env = l->env;
    const char *say = o;
    const Node *now_there = t; /* what is there now, for .+= */
    if (t->kind == N_INDEX) {
        const Node *at = t->kid[1];
        if (!grid && at->n != 1) return false;
        bool any = false;
        for (int i = 0; i < at->n && !any; i++) any = is_range(at->kid[i], NULL);
        Atom xs = {0};
        if (!any) {
            bool plain = true;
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
        const int stay = name_places(l, n, xs, v, at, args);
        if (grid && at->n == 1)
            args->kid[0]->kid[1] = node_new(l->ly, N_FIELD, t->line, t->col, 2, (Node *)of_what, node_str(l->ly, "data", t->line, t->col));
        Node *same_places = node_new(l->ly, N_LIST, n->line, n->col, 1, args->kid[0]->kid[1]); /* g[next(var n), ..] .+= 1 asks for the place once */
        for (int i = 1; i < args->n; i++) node_add(l->ly, same_places, args->kid[i]);
        now_there = from_base(l, t, at->n == 1 ? "pick" : "part", same_places);
        if (at->n > 1 && stay == 1) now_there = node_new(l->ly, N_FIELD, t->line, t->col, 2, (Node *)now_there, node_str(l->ly, "data", t->line, t->col));
    }
    if (!is_same(say, "=") && !is_same(say, ".=")) /* xs[1..3] += ys, g .*= 2 */
        e = node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, arena_text(l->ly->arena, say, strlen(say) - 1), n->line, n->col), (Node *)now_there, (Node *)e);
    Type *in = inside_of(l, type);
    Atom a = expr(l, e, e->kind == N_ARRAY ? list_of(l, e, in) : e->kind == N_GRID ? type : is_num(in) && !dotted(e) ? in : NULL);
    if (l->dead) return true;
    if (!a.type) a = coerce(l, e, a, in);
    if (!dot && !inside_of(l, a.type))
        AT(l, n, "'%s' is several places, and this is one value; to put it into each of them, write %s .= %s", show(l, t), show(l, t), show(l, e));
    bind_atom(l, ".new", a);
    Node *new = word_node(l, e, ".new");
    if (dot) { /* a length of 1 is stretched, and a single value goes everywhere */
        Node *shape = node_new(l->ly, N_LIST, n->line, n->col, 0);
        if (t->kind != N_INDEX) node_add(l->ly, shape, (Node *)t);
        for (int i = 1; i < args->n; i++) node_add(l->ly, shape, args->kid[i]);
        new = from_base(l, n, "spreadover", node_new(l->ly, N_LIST, n->line, n->col, 2, new, from_base(l, n, t->kind != N_INDEX ? "size" : "partshape", shape)));
    }
    node_add(l->ly, args, new);
    call_with(l, n, !dot ? "putpart" : t->kind == N_INDEX ? "putvalues" : "putall", l->g->base, args, NULL, true);
    l->env = env;
    return true;
}
