/* Part of core/lower.c: working on many values at once.

   sqrt.(xs .* 2 .+ 1) is an array of sqrt(x * 2 + 1). Whatever has a dot belongs to one loop, so nothing is stored on the way:
   the parts without a dot are worked out first, once, and then one pass after the other works out the whole expression.

   Lists and ranges have to be equally long. If something with more dimensions is among them, a length of 1 is stretched, and a list counts
   as a column. */
enum { MOST_PARTS = 64 };
typedef struct {
    const char *name, *data, *shape; /* data: what is indexed. NULL for a single value, which every pass uses */
    int dims;
} Part;
typedef struct {
    Part part[MOST_PARTS];
    int n, next;
    bool apart; /* each part has steps of its own, because some are stretched */
} Spread;
static bool dotted_word(const char *s) { return s[0] == '.' && s[1] && s[1] != '.'; }
static bool dotted(const Node *n) {
    if (n->kind == N_EACH) return true;
    if (n->kind == N_BINARY) return dotted_word(n->kid[0]->text);
    for (int i = 0; n->kind == N_COMPARE && i < n->kid[0]->n; i++)
        if (dotted_word(n->kid[0]->kid[i]->text)) return true;
    return false;
}
static Node *word_node(L *l, const Node *at, const char *s) {
    return node_new(l->ly, N_NAME, at->line, at->col, 1, node_str(l->ly, s, at->line, at->col));
}
static Node *from_base(L *l, const Node *at, const char *s, Node *args) {
    return node_new(l->ly, N_CALL, at->line, at->col, 2,
                    node_new(l->ly, N_NAME, at->line, at->col, 2, node_str(l->ly, s, at->line, at->col), node_str(l->ly, "base", at->line, at->col)), args);
}
/* A number that is written down becomes whatever the others are, and a type is no value: both stay as they are. */
static bool stays(L *l, const Node *n) {
    if (written_down(n) || n->kind == N_NUM || n->kind == N_CONST || n->kind == N_OPERATOR) return true;
    if (n->kind != N_NAME && n->kind != N_FIELD && n->kind != N_INDEX) return false;
    Block *now = l->out;
    const int before = now->n;
    Atom type;
    if (!type_value(l, n, &type)) return false;
    now->n = before;
    return true;
}
static void add_part(L *l, Spread *s, const Node *n) {
    if (n->kind == N_NAMED) n = n->kid[1];
    if (stays(l, n)) return;
    if (n->kind == N_UNARY && is_same(n->kid[0]->text, "var")) AT(l, n, "a function with a dot gives new values and cannot change '%s'; a for loop can", show(l, n->kid[1]));
    if (s->n == MOST_PARTS) AT(l, n, "this has too many parts for one expression");
    Atom a = expr(l, n, NULL);
    if (l->dead) return;
    if (a.type == NOTHING) AT(l, n, "'%s' gives no value", show(l, n));
    Part *p = &s->part[s->n];
    *p = (Part){.name = show(l, n)}; /* messages show it */
    if (p->name[0] == '_') p->name = arena_fmt(l->ly->arena, "%s ", p->name); /* _at is the counter's */
    for (int i = 0; i < s->n; i++)
        if (is_same(s->part[i].name, p->name)) p->name = arena_fmt(l->ly->arena, "%s (%d)", show(l, n), s->n);
    s->n++;
    bind_atom(l, p->name, a);
    if (is_list(a.type) || in_base(l, a.type, "Range") || in_base(l, a.type, "Spaced")) p->data = p->name, p->dims = 1;
    else if (in_base(l, a.type, "Array")) {
        p->dims = dims_in(l, a.type);
        bind_atom(l, p->data = arena_fmt(l->ly->arena, "%s.data", p->name), get(l, n, a, field_of(a.type, "data")));
        bind_atom(l, p->shape = arena_fmt(l->ly->arena, "%s.shape", p->name), get(l, n, a, field_of(a.type, "shape")));
    }
}
static bool named_function(const Node *f) { return f->kind == N_NAME || f->kind == N_FIELD; }
static void find_parts(L *l, Spread *s, const Node *n) { /* in the order in which they are written */
    if (!dotted(n)) {
        add_part(l, s, n);
        return;
    }
    if (n->kind == N_EACH) {
        if (is_name(n->kid[0], "print")) AT(l, n, "print gives no values to make a list of; write for x in %s: print(x)", n->kid[1]->n ? show(l, n->kid[1]->kid[0]) : "xs");
        if (!named_function(n->kid[0])) add_part(l, s, n->kid[0]);
    }
    const Node *xs = n->kind == N_BINARY ? n : n->kid[1];
    for (int i = n->kind == N_BINARY; i < xs->n && !l->dead; i++) find_parts(l, s, xs->kid[i]->kind == N_NAMED ? xs->kid[i]->kid[1] : xs->kid[i]);
}
static Node *one_part(L *l, Spread *s, const Node *n) { /* what a pass uses of it */
    if (stays(l, n)) return (Node *)n;
    const int k = s->next++;
    const Part *p = &s->part[k];
    if (!p->data) return word_node(l, n, p->name);
    Node *i = word_node(l, n, "_at");
    if (s->apart) /* where this line begins, and then on by 1, or by 0 if it is stretched */
        i = node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "+", n->line, n->col),
                     node_new(l->ly, N_INDEX, n->line, n->col, 2, word_node(l, n, arena_fmt(l->ly->arena, "_lines%d", k)),
                              node_new(l->ly, N_LIST, n->line, n->col, 1, word_node(l, n, "_line"))),
                     node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "*", n->line, n->col), i,
                              word_node(l, n, arena_fmt(l->ly->arena, "_width%d", k))));
    return node_new(l->ly, N_INDEX, n->line, n->col, 2, word_node(l, n, p->data), node_new(l->ly, N_LIST, n->line, n->col, 1, i));
}
static const char *undotted(const char *s) { return dotted_word(s) ? s + 1 : s; }
static Node *one_pass(L *l, Spread *s, const Node *n) { /* the same expression for single values, without dots */
    if (!dotted(n)) return one_part(l, s, n);
    Ly *ly = l->ly;
    if (n->kind == N_BINARY) {
        Node *a = one_pass(l, s, n->kid[1]), *b = one_pass(l, s, n->kid[2]);
        return node_new(ly, N_BINARY, n->line, n->col, 3, node_str(ly, undotted(n->kid[0]->text), n->line, n->col), a, b);
    }
    Node *f = n->kind == N_EACH ? named_function(n->kid[0]) ? n->kid[0] : one_part(l, s, n->kid[0]) : NULL,
         *xs = node_new(ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < n->kid[1]->n; i++) {
        const Node *x = n->kid[1]->kid[i];
        Node *one = one_pass(l, s, x->kind == N_NAMED ? x->kid[1] : x);
        node_add(ly, xs, x->kind == N_NAMED ? node_new(ly, N_NAMED, x->line, x->col, 2, x->kid[0], one) : one);
    }
    if (f) return node_new(ly, N_CALL, n->line, n->col, 2, f, xs);
    Node *ops = node_new(ly, N_LIST, n->line, n->col, 0);
    for (int i = 0; i < n->kid[0]->n; i++) {
        const char *o = n->kid[0]->kid[i]->text;
        if (!dotted_word(o)) AT(l, n, "in '%s' some comparisons have a dot and some have none; write all of them with one", show(l, n));
        node_add(ly, ops, node_str(ly, o + 1, n->line, n->col));
    }
    return node_new(ly, N_COMPARE, n->line, n->col, 2, ops, xs);
}
static Node *steps_node(L *l, const Node *n, Node *a, Node *b) { /* a block of one or two lines */
    Node *all = node_new(l->ly, N_LIST, n->line, n->col, 1, a);
    if (b) node_add(l->ly, all, b);
    return node_new(l->ly, N_BLOCK, n->line, n->col, 1, all);
}
static Node *as_step(L *l, const Node *n, Node *e) { return node_new(l->ly, N_EXPR, n->line, n->col, 1, e); }
static void count_to(L *l, const Node *n, Node *groups, const char *i, Node *end) {
    Node *zero = node_new(l->ly, N_NUM, n->line, n->col, 1, node_str(l->ly, "0", n->line, n->col));
    node_add(l->ly, groups, node_new(l->ly, N_PAIR, n->line, n->col, 2, node_new(l->ly, N_LIST, n->line, n->col, 1, word_node(l, n, i)),
                                     node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "..<", n->line, n->col), zero, end)));
}
static Node *pass_loop(L *l, Spread *s, const Node *n, Node *groups) {
    s->next = 0;
    return node_new(l->ly, N_FOR, n->line, n->col, 3, groups, steps_node(l, n, as_step(l, n, one_pass(l, s, n)), NULL), node_new(l->ly, N_LIST, n->line, n->col, 0));
}
static Atom ask_helper(L *l, const Node *n, const char *s, Atom a, Atom b, int k, Type *want) {
    Atom v[2] = {a, b};
    l->via = l->g->base;
    return call(l, n, s, v, NULL, k, want, true);
}
static Atom length_of(L *l, const Node *n, const Part *p) {
    Atom a = expr(l, word_node(l, n, p->data), NULL);
    return is_list(a.type) ? size_of(l, n, a) : ask_helper(l, n, "length", a, a, 1, INT);
}
static Atom broadcast(L *l, const Node *n, Type *want) {
    if (l->fn->proven) AT(l, n, "proven code can't work on many values at once yet; write a loop");
    Ly *ly = l->ly;
    Bind *env = l->env;
    Spread s = {0};
    find_parts(l, &s, n);
    Atom out = {.type = NOTHING};
    if (l->dead) return out;
    int many = 0, dims = 0;
    for (int i = 0; i < s.n; i++) {
        many += !!s.part[i].data;
        if (s.part[i].dims > dims) dims = s.part[i].dims;
    }
    if (!many) { /* only single values, so the dots change nothing */
        out = expr(l, one_pass(l, &s, n), want);
        l->env = env;
        return out;
    }
    Node *groups = node_new(ly, N_LIST, n->line, n->col, 0);
    if (dims == 1) {
        Atom size = {0};
        for (int i = 0, seen = 0; i < s.n; i++) {
            if (!s.part[i].data) continue;
            Atom k = length_of(l, n, &s.part[i]);
            if (seen++) ask_helper(l, n, "samelength", size, k, 2, NULL);
            else size = k;
        }
        bind_atom(l, ".size", size);
        count_to(l, n, groups, "_at", word_node(l, n, ".size"));
        out = expr(l, pass_loop(l, &s, n, groups), want);
        l->env = env;
        return out;
    }
    Atom shape = {0};
    Node *alike = NULL, *ready = node_new(ly, N_LIST, n->line, n->col, 0);
    for (int i = 0, seen = 0; i < s.n; i++) {
        Part *p = &s.part[i];
        if (!p->data) continue;
        if (!p->shape) { /* a list */
            Atom *only = arena_get(ly->arena, sizeof *only);
            *only = length_of(l, n, p);
            bind_atom(l, p->shape = arena_fmt(ly->arena, ".shape %d", i), tuple_of(l, n, only, 1));
        }
        if (p->dims < dims) {
            const char *longer = arena_fmt(ly->arena, ".widened %d", i);
            bind_atom(l, longer, ask_helper(l, n, "widened", expr(l, word_node(l, n, p->shape), NULL), expr(l, ones(l, n, dims), NULL), 2, NULL));
            p->shape = longer;
        }
        Atom its = expr(l, word_node(l, n, p->shape), NULL);
        shape = seen++ ? ask_helper(l, n, "commonshape", shape, its, 2, NULL) : its;
    }
    bind_atom(l, ".shape", shape);
    for (int i = 0; i < s.n; i++) {
        if (!s.part[i].data) continue;
        Node *ops = node_new(ly, N_LIST, n->line, n->col, 1, node_str(ly, "==", n->line, n->col)),
             *same = node_new(ly, N_COMPARE, n->line, n->col, 2, ops, node_new(ly, N_LIST, n->line, n->col, 2, word_node(l, n, s.part[i].shape), word_node(l, n, ".shape")));
        alike = alike ? node_new(ly, N_BINARY, n->line, n->col, 3, node_str(ly, "and", n->line, n->col), alike, same) : same;
        static const char *const what[] = {"lines", "width"};
        for (int k = 0; k < 2; k++) {
            Node *args = node_new(ly, N_LIST, n->line, n->col, 2, word_node(l, n, s.part[i].shape), word_node(l, n, ".shape"));
            node_add(ly, ready, node_new(ly, N_ASSIGN, n->line, n->col, 4, node_new(ly, N_LIST, n->line, n->col, 0), node_str(ly, "=", n->line, n->col),
                                         word_node(l, n, arena_fmt(ly->arena, "_%s%d", what[k], i)), from_base(l, n, k ? "widthin" : "linesin", args)));
        }
    }
    count_to(l, n, groups, "_at", from_base(l, n, "cells", node_new(ly, N_LIST, n->line, n->col, 1, word_node(l, n, ".shape"))));
    Node *data = pass_loop(l, &s, n, groups);
    if (many > 1) { /* all of one shape is the usual case, and needs no more than one counter */
        Node *at = node_new(ly, N_LIST, n->line, n->col, 0);
        count_to(l, n, at, "_line", from_base(l, n, "linesof", node_new(ly, N_LIST, n->line, n->col, 1, word_node(l, n, ".shape"))));
        count_to(l, n, at, "_at", node_new(ly, N_INDEX, n->line, n->col, 2, word_node(l, n, ".shape"),
                                         node_new(ly, N_LIST, n->line, n->col, 1, node_new(ly, N_NUM, n->line, n->col, 1, node_str(ly, "0", n->line, n->col)))));
        s.apart = true;
        node_add(ly, ready, as_step(l, n, pass_loop(l, &s, n, at)));
        Node *arm = node_new(ly, N_PAIR, n->line, n->col, 2, alike, steps_node(l, n, as_step(l, n, data), NULL));
        data = node_new(ly, N_IF, n->line, n->col, 2, node_new(ly, N_LIST, n->line, n->col, 1, arm), node_new(ly, N_BLOCK, n->line, n->col, 1, ready));
    }
    out = expr(l, from_base(l, n, "shaped", node_new(ly, N_LIST, n->line, n->col, 2, data, word_node(l, n, ".shape"))), want);
    l->env = env;
    return out;
}
