/* A part of lower.c. Functions that nobody calls.

   A function whose types are left open is made when somebody calls it with some. Until then nothing is known about its values, but one thing
   can be checked at once: that every name in it means something. This is for `lily check` and for libraries. A program that runs never looks at
   what it cannot get to. */

typedef struct Known {
    struct Known *next;
    const char *name;
} Known;
static void know(L *l, Known **k, const char *s) {
    Known *n = arena_get(l->ly->arena, sizeof *n);
    *n = (Known){*k, s};
    *k = n;
}
static void know_pattern(L *l, Known **k, const Node *p) { /* x   (x, y)   var x   Circle(r)   c: Circle */
    if (p->kind == N_NAME) know(l, k, str(p));
    else if (p->kind == N_NAMED) know(l, k, p->kid[0]->text);
    else if (p->kind == N_UNARY) know_pattern(l, k, p->kid[1]);
    else if (p->kind == N_TUPLE || p->kind == N_CALL)
        for (int i = 0; i < p->kid[p->kind == N_CALL]->n; i++) know_pattern(l, k, p->kid[p->kind == N_CALL]->kid[i]);
}
/* every name that gets a value somewhere in the function, wherever that is */
static void know_all(L *l, Known **k, const Node *n) {
    if (n->kind == N_ASSIGN) know_pattern(l, k, n->kid[2]);
    else if (n->kind == N_DECLARE) know(l, k, n->kid[1]->text);
    else if (n->kind == N_UNARY && is_same(n->kid[0]->text, "try") && n->kid[1]->kind == N_CALL && n->kid[1]->kid[1]->n)
        know_pattern(l, k, bare(n->kid[1]->kid[1]->kid[n->kid[1]->kid[1]->n - 1])); /* if try f(x, var n) */
    else if (n->kind == N_LAMBDA)
        for (int i = 0; i < n->kid[0]->n; i++) know_pattern(l, k, n->kid[0]->kid[i]);
    else if (n->kind == N_FOR || n->kind == N_FOR_ALL) {
        for (int i = 0; i < n->kid[0]->n; i++)
            for (int j = 0; j < n->kid[0]->kid[i]->kid[0]->n; j++)
                know_pattern(l, k, n->kid[0]->kid[i]->kid[0]->kid[j]);
    } else if (n->kind == N_MATCH || n->kind == N_TRY)
        for (int i = 0; i < n->kid[1]->n; i++) know_pattern(l, k, n->kid[1]->kid[i]->kid[0]);
    else if (n->kind == N_WITH)
        for (int i = 0; i < n->kid[0]->n; i++) know(l, k, n->kid[0]->kid[i]->kid[0]->text);
    for (int i = 0; i < n->n; i++) know_all(l, k, n->kid[i]);
}
static bool means_something(L *l, const Known *k, const char *s) {
    static const char *const own[] = {"true",     "false",   "none",    "pi",     "first", "last",        "nothing",
                                      "_",        "...",     "foreign", "gather", "either",      "leave",
                                      "trail",    "divert",  "stop",    "host",   "writewords", "frombytes",
                                      "tobytes", "shorten", "load",    "store",  "room",   "context"};
    for (; k; k = k->next)
        if (is_same(k->name, s)) return true;
    for (size_t i = 0; i < sizeof own / sizeof *own; i++)
        if (is_same(own[i], s)) return true;
    G *g = l->g;
    if (find(g->now->consts, s) || find(g->now->script, s) || type_base(s) || array_name(s) || typedef_of(g, s) ||
        is_builtin(g, s) || built_in(s) || space_named(g, s) || library_named(g, s))
        return true;
    for (const Def *d = defs_of(g, s); d; d = d->next)
        if (d->home == g->now || (d->shared && sees(g->now, d->home))) return true;
    for (int i = 0; i < g->now->unit->nuse; i++)
        if (find(g->now->use[i]->consts, s)) return true;
    return false;
}
static void names_in(L *l, const Known *k, const Node *n) {
    switch (n->kind) {
    case N_QUOTE: return;
    case N_NAME:
        if (n->n == 1 && !means_something(l, k, str(n))) {
            l->env = NULL;
            AT(l, n, "I don't know '%s' here%s", str(n), mean(l, str(n), true, true, true));
        }
        return;
    case N_ON: names_in(l, k, n->kid[1]); return;
    case N_FIELD: names_in(l, k, n->kid[0]); return;
    case N_NAMED: names_in(l, k, n->kid[1]); return;
    case N_DECLARE: names_in(l, k, n->kid[4]); return;
    case N_TRY:
    case N_MATCH: /* a pattern is no value */
        names_in(l, k, n->kid[0]);
        for (int i = 0; i < n->kid[1]->n; i++) {
            const Node *arm = n->kid[1]->kid[i];
            names_in(l, k, arm->kid[1]);
            names_in(l, k, arm->kid[2]);
        }
        if (n->kind == N_TRY) names_in(l, k, n->kid[2]);
        return;
    default:
        for (int i = 0; i < n->n; i++)
            if (n->kid[i]->kind != N_STR) names_in(l, k, n->kid[i]);
    }
}
/* lines for another machine are not made here, but a spelling mistake in them should not wait until somebody has that machine */
static void names_here(L *l, const Node *n) {
    if (n->kind == N_NONE || l->g->now->unit->std || l->generic || l->g->m->partly) return;
    Known *k = NULL;
    for (const Bind *b = l->env; b; b = b->next) know(l, &k, b->name);
    for (const TypeBind *b = l->types; b; b = b->next) know(l, &k, b->name);
    if (l->whole) know_all(l, &k, l->whole);
    Bind *env = l->env;
    names_in(l, k, n);
    l->env = env;
}
static void names_known(L *l, Def *d) {
    const Node *n = d->node, *w = n->kid[3];
    if (d->made || d->from->unit->std || n->kid[4]->kind == N_NONE || foreign(n) || marked(n->kid[0], "proven")) return;
    enter(l->g, d->from);
    for (int i = 0; i < w->n; i++) /* with a concept it has been checked completely */
        if (w->kid[i]->kind == N_INDEX && concept_of(l, w->kid[i]->kid[0])) return;
    for (const Bind *b = d->outer; b; b = b->next) return; /* written inside another function, and checked with it */
    Known *k = NULL;
    for (int i = 0; i < d->nparam; i++) {
        bool var;
        const Node *p = d->params->kid[i], *t = pattern(p, &var);
        know(l, &k, param_name(l, p));
        if (t && t->kind == N_INDEX && t->kid[1]->n == 2 && t->kid[1]->kid[1]->kind == N_NAME)
            know(l, &k, str(t->kid[1]->kid[1]));
        if (t && t->kind == N_INDEX)
            for (int j = 0; j < t->kid[1]->n; j++)
                if (t->kid[1]->kid[j]->kind == N_NAME) know(l, &k, str(t->kid[1]->kid[j]));
        if (t && t->kind == N_NAME) know(l, &k, str(t)); /* T, which the body may use as a type */
    }
    know_all(l, &k, n->kid[4]);
    names_in(l, k, n->kid[4]);
}
