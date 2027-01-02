/* A part of lower.c. What a type can do and the laws it keeps. */

/* ---- concepts: what a type can do and the laws it keeps. A claim says that a type fits; `lily test` looks for a counterexample. */
static Concept *concept_of(L *l, const Node *n) { /* Monoid or algebra.Monoid */
    G *g = l->g;
    Space *only = n->kind == N_FIELD ? place_of(g, n) : NULL;
    const char *s = n->kind == N_NAME ? str(n) : only ? n->kid[1]->text : NULL;
    Concept *found = NULL;
    if (!s) return NULL;
    if (!only)
        for (Concept *c = g->now->concepts; c; c = c->next)
            if (is_same(c->name, s)) return c;
    for (int i = 0; i < g->now->unit->nuse; i++)
        if (!only || only == g->now->use[i])
            for (Concept *c = g->now->use[i]->concepts; c; c = c->next)
                if (c->shared && is_same(c->name, s)) {
                    if (found) AT(l, n, "'%s' is in both %s and %s", s, found->from->unit->name, c->from->unit->name);
                    found = c;
                }
    return found;
}
static void fill_ops(const Concept *c, const Node *args, const char **op, const char *const *op_now) {
    for (int i = 0, o = 0; i < c->n; i++) {
        op[i] = NULL;
        if (!c->is_op[i]) continue;
        while (o < args->n && args->kid[o]->kind != N_OPERATOR) o++;
        op[i] = o < args->n ? str(args->kid[o++]) : c->param[i];
        if (op_now)
            for (int k = 0; op_now[k]; k += 2)
                if (is_same(op_now[k], op[i])) {
                    op[i] = op_now[k + 1];
                    break;
                }
    }
}
static void fill_in(L *l, const Concept *c, const Node *at, const Node *args, Type **type, const char **op,
                    const char *const *op_now) { /* Ring[R] means Ring[R, +, *] */
    int t = 0, types = 0, ops = 0;
    for (int i = 0; i < args->n; i++)
        if (args->kid[i]->kind == N_OPERATOR) ops++;
        else types++;
    int wt = 0;
    for (int i = 0; i < c->n; i++) wt += !c->is_op[i];
    if (types != wt || ops > c->n - wt)
        AT(l, at, "%s takes %d type%s and %d operator%s", c->name, wt, wt == 1 ? "" : "s", c->n - wt,
           c->n - wt == 1 ? "" : "s");
    fill_ops(c, args, op, op_now);
    for (int i = 0; i < c->n; i++) {
        type[i] = NULL;
        if (c->is_op[i]) continue;
        while (args->kid[t]->kind == N_OPERATOR) t++;
        type[i] = resolve(l, args->kid[t++], true);
    }
}
static Claim *from_family(G *g, const Concept *c, Type *const *type, const char *const *op);
static int conditions_hold(L *, const Node *where, TypeBind *, const char **missing);
static bool all_claim(G *g, const Concept *c, const Type *t);
static Claim *claimed(G *g, const Concept *c, Type *const *type, const char *const *op) {
    for (Claim *k = g->claims; k; k = k->next)
        if (k->c == c) {
            bool same = true;
            for (int i = 0; i < c->n; i++) same &= c->is_op[i] ? is_same(k->op[i], op[i]) : k->type[i] == type[i];
            if (same) return k;
        }
    if (type[0] && all_claim(g, c, type[0])) {
        static PER_THREAD Claim whole;
        whole = (Claim){.c = (Concept *)c, .node = c->node, .from = c->from, .opaque = true, .type = {type[0]}};
        return &whole;
    }
    return from_family(g, c, type, op);
}
static const char *concept_text(L *l, const Concept *c, Type *const *type, const char *const *op) {
    Buf b = {0};
    buf_fmt(&b, "%s[", c->name);
    for (int i = 0; i < c->n; i++) buf_fmt(&b, "%s%s", i ? ", " : "", c->is_op[i] ? op[i] : type_text(l, type[i]));
    buf_fmt(&b, "]");
    const char *s = arena_text(l->ly->arena, b.data, b.len);
    buf_free(&b);
    return s;
}
typedef struct {
    Type *type[8];
    const char *op[8];
} Fit;
static const char **renamed(L *l, const Concept *c, const char *const *op) {
    const char **m = arena_get(l->ly->arena, (size_t)(2 * c->n + 1) * sizeof *m);
    int k = 0;
    for (int i = 0; i < c->n; i++)
        if (c->is_op[i]) {
            m[k++] = c->param[i];
            m[k++] = op[i];
        }
    return m;
}
static TypeBind *as_bound(L *l, const Concept *c, Type *const *type) {
    TypeBind *e = NULL;
    for (int i = 0; i < c->n; i++)
        if (!c->is_op[i]) e = bind_type(l->g->keep, e, c->param[i], type[i]);
    return e;
}
/* claim Monoid[Pair[A, B], *] where Monoid[A, *], Monoid[B, *]: one claim for every pair of types that keep the conditions. When
   it is needed for some types, it becomes a claim about exactly those. */
static Claim *from_family(G *g, const Concept *c, Type *const *type, const char *const *op) {
    L l0 = {.g = g, .ly = g->ly}, *l = &l0;
    for (Claim *k = g->families; k; k = k->next) {
        if (k->c != c) continue;
        const Node *args = k->node->kid[1]->kid[1];
        Space *was = enter(g, k->from);
        TypeBind *env = NULL;
        bool fit = true;
        for (int i = 0, t = 0; i < c->n && fit; i++) {
            if (c->is_op[i]) {
                fit = is_same(k->op[i], op[i]);
                continue;
            }
            while (args->kid[t]->kind == N_OPERATOR) t++;
            fit = fits(l, args->kid[t++], type[i], &env) >= 0;
        }
        const char *missing;
        if (fit && ++g->ly->depth < LILY_DEEPEST) fit = conditions_hold(l, k->node->kid[2], env, &missing) >= 0;
        g->ly->depth--;
        enter(g, was);
        if (!fit) continue;
        Claim *one = arena_get(g->keep, sizeof *one);
        *one = (Claim){.c = k->c, .node = k->node, .from = k->from, .types = env};
        memcpy(one->type, type, (size_t)c->n * sizeof *type);
        memcpy(one->op, k->op, sizeof one->op);
        Claim **end = &g->claims;
        while (*end) end = &(*end)->next;
        *end = one;
        g->last_claim = &one->next;
        return one;
    }
    return NULL;
}
/* The parents of a concept, for the same types. each returns true to stop. */
static bool parent_fit(L *l, const Claim *k, int i, Concept **c, Fit *f) {
    const Node *w = k->c->node->kid[2];
    if (i >= w->n) return false;
    Space *was = enter(l->g, k->c->from);
    TypeBind *env = l->types;
    l->types = as_bound(l, k->c, k->type);
    if (w->kid[i]->kind != N_INDEX || !(*c = concept_of(l, w->kid[i]->kid[0])))
        AT(l, w->kid[i], "a concept builds on other concepts, as in where Monoid[G, *]");
    fill_in(l, *c, w->kid[i], w->kid[i]->kid[1], f->type, f->op, renamed(l, k->c, k->op));
    l->types = env;
    enter(l->g, was);
    return true;
}
/* A value a concept promises, such as unit: what the claim gave. */
static bool promised(L *l, const Claim *k, const char *s, const char *op, Atom *out) {
    const Node *b = k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
    bool right = !op;
    for (int i = 0; i < k->c->n; i++) right |= op && k->op[i] && is_same(k->op[i], op);
    for (int i = 0; right && b && i < b->n; i++)
        if (b->kid[i]->kind == N_DECLARE && is_same(b->kid[i]->kid[1]->text, s)) {
            const Node *g = k->node->kid[3]->kind == N_BLOCK ? k->node->kid[3]->kid[0] : NULL;
            Space *was = enter(l->g, k->from);
            Bind *env = l->env;
            TypeBind *types = l->types;
            l->env = NULL;
            l->types = NULL;
            for (int j = 0; g && j < g->n; j++)
                if (g->kid[j]->kind == N_ASSIGN && is_name(g->kid[j]->kid[2], s)) {
                    l->types = as_bound(l, k->c, k->type);
                    Space *there = enter(l->g, k->c->from);
                    Type *t = resolve(l, b->kid[i]->kid[2], true);
                    enter(l->g, there);
                    const Node *where = l->where;
                    const Claim *law = l->law;
                    l->types = k->types;
                    if (k->types) { /* `unit` in a claim about pairs is the unit of a part */
                        l->where = k->node->kid[2];
                        l->law = NULL;
                    }
                    *out = coerce(l, g->kid[j]->kid[3], expr(l, g->kid[j]->kid[3], t), t);
                    l->where = where;
                    l->law = law;
                    l->env = env;
                    l->types = types;
                    enter(l->g, was);
                    return true;
                }
            AT(l, k->node, "%s still needs a value for '%s'; write it under the claim, as in %s = ...",
               concept_text(l, k->c, k->type, k->op), s, s);
        }
    return false;
}
/* Every claim that promises s, looking through the concepts it builds on. A name promised twice must say which, as in unit[+]. */
static void promisers(L *l, const Claim *k, const char *s, const char *op, const Claim **found, int *n) {
    const Node *b = k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
    bool right = !op;
    for (int i = 0; i < k->c->n; i++) right |= op && k->op[i] && is_same(k->op[i], op);
    for (int i = 0; right && b && i < b->n; i++)
        if (b->kid[i]->kind == N_DECLARE && is_same(b->kid[i]->kid[1]->text, s)) {
            for (int j = 0; j < *n; j++)
                if (found[j] == k) return;
            if (*n < 8) found[(*n)++] = k;
            return;
        }
    Concept *c;
    Fit f;
    for (int i = 0; parent_fit(l, k, i, &c, &f); i++) {
        Claim *up = claimed(l->g, c, f.type, f.op);
        if (up) promisers(l, up, s, op, found, n);
    }
}
static Type *promised_type(L *l, const Claim *k, const char *s) {
    const Node *b = k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
    Type *t = NULL;
    Space *was = enter(l->g, k->c->from);
    TypeBind *types = l->types;
    l->types = as_bound(l, k->c, k->type);
    for (int i = 0; b && i < b->n; i++)
        if (b->kid[i]->kind == N_DECLARE && is_same(b->kid[i]->kid[1]->text, s))
            t = resolve(l, b->kid[i]->kid[2], true);
    l->types = types;
    enter(l->g, was);
    return t;
}
static bool from_conditions(L *l, const char *s, const char *op,
                            Atom *out) { /* `unit` inside a function that says where Monoid[T, +] */
    const Claim *found[8];
    int n = 0;
    if (l->law) promisers(l, l->law, s, op, found, &n);
    else if (l->where)
        for (int i = 0; i < l->where->n; i++) {
            const Node *w = l->where->kid[i];
            Concept *c = w->kind == N_INDEX ? concept_of(l, w->kid[0]) : NULL;
            if (!c) continue;
            Fit f;
            fill_in(l, c, w, w->kid[1], f.type, f.op, NULL);
            Claim *k = claimed(l->g, c, f.type, f.op);
            if (k) promisers(l, k, s, op, found, &n);
        }
    if (!n) return false;
    if (n > 1 && l->asked) { /* the unit of A and the unit of B: where an A is needed, it is the one of A */
        int same = 0;
        for (int i = 0; i < n; i++)
            if (promised_type(l, found[i], s) == l->asked) found[same++] = found[i];
        if (same) n = same;
    }
    if (n > 1) {
        const char *o[2] = {"", ""};
        for (int i = 0; i < 2; i++)
            for (int k = 0; k < found[i]->c->n; k++)
                if (found[i]->op[k]) o[i] = found[i]->op[k];
        ly_fail(l->ly, l->g->line, 0,
                *o[0] && !is_same(o[0], o[1])
                    ? "both could be meant by '%s' here, the one from %s and the one from %s; write %s[%s] or %s[%s]"
                    : "'%s' is promised by both %s and %s here, so nobody can tell which is meant",
                s, concept_text(l, found[0]->c, found[0]->type, found[0]->op),
                concept_text(l, found[1]->c, found[1]->type, found[1]->op), s, o[0], s, o[1]);
    }
    if (found[0]->opaque) {
        const Claim *k = found[0];
        const Node *b = k->c->node->kid[3]->kid[0];
        TypeBind *types = l->types;
        Space *was = enter(l->g, k->c->from);
        l->types = as_bound(l, k->c, k->type);
        Type *t = NULL;
        for (int i = 0; i < b->n; i++)
            if (b->kid[i]->kind == N_DECLARE && is_same(b->kid[i]->kid[1]->text, s))
                t = resolve(l, b->kid[i]->kid[2], true);
        l->types = types;
        enter(l->g, was);
        *out = made_up(l, k->node, t);
        return true;
    }
    return promised(l, found[0], s, op, out);
}
/* Do the concepts a definition asks for hold for these types? */
/* how many of the concepts in a `where` are claimed for these types, or -1 if one is not */
static int conditions_hold(L *l, const Node *w, TypeBind *env, const char **missing) {
    int n = 0;
    TypeBind *types = l->types;
    l->types = env;
    for (int i = 0; i < w->n && n >= 0; i++) {
        Concept *c = w->kid[i]->kind == N_INDEX ? concept_of(l, w->kid[i]->kid[0]) : NULL;
        if (!c) continue;
        Fit f;
        fill_in(l, c, w->kid[i], w->kid[i]->kid[1], f.type, f.op, NULL);
        if (claimed(l->g, c, f.type, f.op)) n++;
        else {
            *missing = concept_text(l, c, f.type, f.op);
            n = -1;
        }
    }
    l->types = types;
    return n;
}
static int asks(L *l, const Def *d, TypeBind *env, const char **missing) {
    if (marked(d->node->kid[0], "proven")) return 0;
    Space *was = enter(l->g, d->from);
    int n = conditions_hold(l, d->node->kid[3], env, missing);
    enter(l->g, was);
    return n;
}
static Node *with_ops(L *l, const Node *n, const char *const *m) { /* a law, written with the operators of the claim */
    Node *c = arena_get(l->ly->arena, sizeof *c);
    *c = *n;
    c->kid = arena_get(l->ly->arena, ((size_t)n->n + 1) * sizeof(Node *));
    for (int i = 0; i < n->n; i++) c->kid[i] = with_ops(l, n->kid[i], m);
    if ((n->kind == N_BINARY || n->kind == N_OPERATOR))
        for (int k = 0; m[k]; k += 2)
            if (is_same(m[k], n->kid[0]->text)) {
                c->kid[0] = node_str(l->ly, m[k + 1], n->line, n->col);
                break;
            }
    return c;
}
static bool is_given(const Claim *k, const char *s) { /* unit = Set() under the claim */
    const Node *g = k->node->kid[3]->kind == N_BLOCK ? k->node->kid[3]->kid[0] : NULL;
    for (int i = 0; g && i < g->n; i++)
        if (g->kid[i]->kind == N_ASSIGN && is_name(g->kid[i]->kid[2], s)) return true;
    return false;
}
static bool is_missing(const Claim *k, const char *s) {
    for (int i = 0; i < k->nmissing; i++)
        if (is_same(k->missing[i], s)) return true;
    return false;
}
/* Does this law, or this function that the concept brings along, need something that is not there yet? */
static bool needs_missing(const Claim *k, const Node *n) {
    if ((n->kind == N_NAME || n->kind == N_BINARY || n->kind == N_OPERATOR) && is_missing(k, n->kid[0]->text)) return true;
    if (n->kind == N_COMPARE)
        for (int i = 0; i < n->kid[0]->n; i++) {
            const char *s = n->kid[0]->kid[i]->text;
            if (is_order(s) && is_missing(k, "before")) return true;
        }
    for (int i = 0; i < n->n; i++)
        if (n->kid[i] && needs_missing(k, n->kid[i])) return true;
    return false;
}
static void miss(G *g, Claim *k, const char *s, const Node *line) {
    if (is_missing(k, s)) return;
    const char **m = arena_get(g->keep, ((size_t)k->nmissing + 1) * sizeof *m);
    const Node **a = arena_get(g->keep, ((size_t)k->nmissing + 1) * sizeof *a);
    if (k->nmissing) {
        memcpy(m, k->missing, (size_t)k->nmissing * sizeof *m);
        memcpy(a, k->asked, (size_t)k->nmissing * sizeof *a);
    }
    m[k->nmissing] = s;
    a[k->nmissing++] = line;
    k->missing = m;
    k->asked = a;
}
/* A claim does not have to be complete: what is missing is a mistake only where something needs it. This says so there. */
static const char *asked_text(L *l, const Node *n) { /* name(s: Shape) -> Text, as it stands in the concept */
    if (n->kind == N_DECLARE) return arena_fmt(l->ly->arena, "%s: %s", n->kid[1]->text, show(l, n->kid[2]));
    if (n->kid[2]->kind == N_NONE) return show(l, n->kid[1]);
    return arena_fmt(l->ly->arena, "%s -> %s", show(l, n->kid[1]), show(l, n->kid[2]));
}
static void promised_only(L *l, const Node *at, const char *s, const Atom *v, int n) {
    for (const Claim *k = l->g->claims; k; k = k->next)
        for (int i = 0; i < k->nmissing; i++)
            for (int j = 0; is_same(k->missing[i], s) && j < n * k->c->n; j++)
                if (v[j / k->c->n].type && v[j / k->c->n].type == k->type[j % k->c->n])
                    AT(l, at, "here '%s' is needed for %s. The claim %s (line %d) promises it, as in %s, but nobody has written it yet", s,
                       type_text(l, v[j / k->c->n].type), concept_text(l, k->c, k->type, k->op), k->node->line, asked_text(l, k->asked[i]));
}
/* Everything that is there has to fit; that is settled while compiling, and only the laws have to be tried. What is not there is noted. */
static void verify(L *l, Claim *k) {
    const char *who = concept_text(l, k->c, k->type, k->op);
    Concept *c;
    Fit f;
    for (int i = 0; parent_fit(l, k, i, &c, &f); i++)
        if (!claimed(l->g, c, f.type, f.op))
            AT(l, k->node, "%s builds on %s; claim that first", who, concept_text(l, c, f.type, f.op));
    const Node *b = k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
    Atom out;
    for (int i = 0; b && i < b->n; i++) {
        const Node *n = b->kid[i];
        if (n->kind == N_EXPR && n->kid[0]->kind == N_FOR_ALL) continue;
        if (n->kind == N_DECLARE) {
            if (is_given(k, n->kid[1]->text)) promised(l, k, n->kid[1]->text, NULL, &out);
            else miss(l->g, k, n->kid[1]->text, n);
            continue;
        }
        const Node *h = n->kind == N_DEFINE ? n->kid[1] : NULL;
        if (h && h->kind == N_CALL && n->kid[4]->kind != N_NONE) continue; /* this one the concept brings along */
        if (n->kind == N_EXPR && n->kid[0]->kind == N_CALL)
            AT(l, n, "say what this gives, as in %s(...) -> Int, or -> nothing", show(l, n->kid[0]->kid[0]));
        if (!h || n->kid[4]->kind != N_NONE ||
            (h->kind != N_BINARY && !(h->kind == N_CALL && h->kid[0]->kind == N_NAME)))
            AT(l, n, "a concept has lines like (a: T) + (b: T) -> T, unit: T, and laws that start with 'for all'");
        Node *m = with_ops(l, h, renamed(l, k->c, k->op));
        const char *s = m->kind == N_BINARY ? m->kid[0]->text : str(m->kid[0]);
        int np = m->kind == N_BINARY ? 2 : m->kid[1]->n;
        Atom v[16];
        if (np > 16) AT(l, n, "this has too many parts");
        Space *was = enter(l->g, k->c->from);
        l->types = as_bound(l, k->c, k->type);
        Type *want = n->kid[2]->kind == N_NONE || is_name(n->kid[2], "nothing") ? NOTHING : resolve(l, n->kid[2], true);
        for (int j = 0; j < np; j++) {
            const Node *p = m->kind == N_BINARY ? m->kid[j + 1] : m->kid[1]->kid[j];
            if (p->kind != N_NAMED) AT(l, p, "this needs a type");
            if (p->kid[1]->kind == N_UNARY && is_same(p->kid[1]->kid[0]->text, "var"))
                AT(l, p, "a concept cannot ask for a var. Leave 'var' out, and make the types that it is about mutable: mutable type Stack");
            v[j] = later(l, n, resolve(l, p->kid[1], true));
        }
        enter(l->g, was);
        l->types = NULL;
        Atom r;
        bool num = true;
        for (int j = 0; j < np; j++) num &= is_num(v[j].type);
        if (m->kind == N_BINARY && num && !is_order(s)) r = arithmetic(l, k->node, s, v[0], v[1], NULL);
        else if (v[0].type && special(v[0].type) && (is_order(s) || is_same(s, "before") || (built_in(s) && !is_list(v[0].type)))) { /* only its file can say what these mean for it */
            const char *word = is_order(s) ? "before" : s;
            l->via = l->g->base;
            r = is_list(v[0].type) ? (Atom){.type = want} : call(l, k->node, word, v, NULL, np, NULL, false);
            if (r.kind != A_VALUE && !r.type) {
                miss(l->g, k, word, n);
                continue;
            }
        } else if (m->kind == N_CALL ? built_in(s) || is_same(s, "before") || is_same(s, "hash")
                                   : is_order(s)) { /* Lily's own, as in any program */
            Bind *names = l->env;
            Node *args = node_new(l->ly, m->kind == N_CALL ? N_LIST : N_BINARY, k->node->line, k->node->col, 0);
            if (m->kind == N_BINARY) node_add(l->ly, args, m->kid[0]);
            for (int j = 0; j < np; j++) {
                const char *as = arena_fmt(l->ly->arena, " given %d", j);
                bind_atom(l, as, v[j]);
                node_add(l->ly, args,
                         node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, as, n->line, n->col)));
            }
            r = expr(l,
                     m->kind == N_BINARY ? args
                                         : node_new(l->ly, N_CALL, k->node->line, k->node->col, 2, m->kid[0], args),
                     want);
            l->env = names;
        } else {
            l->via = whose(l, k->node, s);
            r = l->via ? call(l, k->node, s, v, NULL, np, NULL, false) : (Atom){.kind = A_INT};
            if (r.kind != A_VALUE && !r.type) {
                miss(l->g, k, s, n);
                continue;
            }
        }
        if (r.type != want)
            AT(l, k->node, "%s needs '%s' to give %s, but it gives %s", who, s, type_text(l, want),
               type_text(l, r.type));
    }
    for (int again = k->nmissing > 0; again;) { /* what the concept builds from it is not there either, unless the type has its own */
        again = 0;
        for (int i = 0; i < b->n; i++) {
            const Node *n = b->kid[i], *h = n->kind == N_DEFINE ? n->kid[1] : NULL;
            if (!h || h->kind != N_CALL || n->kid[4]->kind == N_NONE || is_missing(k, str(h->kid[0])) || !needs_missing(k, n->kid[4])) continue;
            miss(l->g, k, str(h->kid[0]), n);
            again = 1;
        }
    }
    if (!k->nmissing || !l->g->m->advice || l->g->now->unit->std || l->g->now->unit->package) return;
    Buf *o = l->g->m->advice;
    for (int i = 0; i < k->nmissing; i++)
        if (k->asked[i]->kind == N_DECLARE || k->asked[i]->kid[4]->kind == N_NONE)
            buf_fmt(o, "%s:%d: %s is not complete: nobody has written %s yet. That matters only where it is needed\n", l->g->now->unit->file, k->node->line, who,
                    asked_text(l, k->asked[i]));
}
