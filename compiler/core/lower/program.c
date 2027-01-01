/* A part of lower.c. The files of a program, from top to bottom. */

/* A function with conditions is checked where it is written: with a made-up T of which only the conditions are known. */
static void check_general(G *g, L *l) {
    for (int i = 0; i < g->norder; i++) {
        Def *d = g->order[i];
        const Node *w = d->node->kid[3];
        enter(g, d->from);
        l->types = NULL;
        if (d->node->kid[4]->kind == N_NONE || marked(d->node->kid[0], "proven")) continue;
        for (int k = 0; k < w->n; k++) {
            const Node *b = w->kid[k];
            if (b->kind == N_BINARY && is_same(b->kid[0]->text, "and") && b->kid[1]->kind == N_INDEX &&
                concept_of(l, b->kid[1]->kid[0]))
                AT(l, b, "write a comma between conditions, as in where Monoid[T, +], Monoid[T, *]");
        }
        bool any = false;
        for (int k = 0; k < w->n; k++) any |= w->kid[k]->kind == N_INDEX && concept_of(l, w->kid[k]->kid[0]);
        if (!any) continue;
        TypeBind *env = NULL;
        bool known = true;
        for (int k = 0; k < d->nparam && known; k++) {
            bool var;
            const Node *t = pattern(d->params->kid[k], &var);
            known = t && t->kind != N_ARROW;
            if (known) letters(l, t, &env, d->node);
        }
        if (!known) continue;
        l->types = env;
        Type **arg = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof *arg);
        for (int k = 0; k < d->nparam; k++) {
            bool var;
            arg[k] = resolve(l, pattern(d->params->kid[k], &var), true);
        }
        Claim *was = g->claims;
        for (int k = 0; k < w->n; k++) {
            Concept *c = w->kid[k]->kind == N_INDEX ? concept_of(l, w->kid[k]->kid[0]) : NULL;
            if (!c) continue;
            Fit f;
            fill_in(l, c, w->kid[k], w->kid[k]->kid[1], f.type, f.op, NULL);
            suppose(l, c, f, d->node);
        }
        g->general = d;
        instance(g, d, arg, env, d->node, l);
        for (int q = 0; q < g->nq; q++)
            if (g->queue[q]->state == 0) body(g, g->queue[q]);
        g->nq = 0;
        g->general = NULL;
        g->claims = was;
    }
    for (Claim *k = g->families; k; k = k->next) { /* a claim about many types is checked once, with made-up ones */
        enter(g, k->from);
        const Node *args = k->node->kid[1]->kid[1], *w = k->node->kid[2];
        Claim one = {.c = k->c, .node = k->node, .from = k->from}, *was = g->claims;
        for (int i = 0; i < args->n; i++)
            if (args->kid[i]->kind != N_OPERATOR) letters(l, args->kid[i], &one.types, k->node);
        l->types = one.types;
        for (int i = 0; i < w->n; i++) {
            Concept *c = w->kid[i]->kind == N_INDEX ? concept_of(l, w->kid[i]->kid[0]) : NULL;
            Fit f;
            if (!c) continue;
            const char *open = open_type(l, w->kid[i], one.types);
            if (open) AT(l, w->kid[i], "the condition speaks of '%s', but the claim itself does not", open);
            fill_in(l, c, w->kid[i], w->kid[i]->kid[1], f.type, f.op, NULL);
            suppose(l, c, f, k->node);
        }
        fill_in(l, k->c, k->node, args, one.type, one.op, NULL);
        one.next = g->claims;
        g->claims = &one;
        Node *none = node_new(l->ly, N_LIST, k->node->line, k->node->col, 0);
        Def about = {.name = concept_text(l, k->c, one.type, one.op), .params = none, .from = k->from};
        g->general = &about;
        Block *o = l->out;
        l->out = new_block(l);
        l->types = NULL;
        verify(l, &one);
        l->out = o;
        for (int q = 0; q < g->nq; q++)
            if (g->queue[q]->state == 0) body(g, g->queue[q]);
        g->nq = 0;
        g->general = NULL;
        g->claims = was;
    }
    l->types = NULL;
}
static void lower(Core *m, Unit **unit, int count, bool only_general);
void core_lower(Core *m, Unit **unit, int count) {
    bool general = false;
    for (int u = 0; u < count; u++)
        for (int i = 0; i < unit[u]->tree->kid[0]->n; i++) general |= unit[u]->tree->kid[0]->kid[i]->kind == N_CONCEPT;
    if (general) { /* first a separate pass, of which nothing is kept */
        int kept = core_types_aside();
        static Core m2;
        m2 = (Core){.ly = m->ly, .runner = m->runner, .forget = true};
        Arena *was = m->ly->arena;
        m->ly->arena = m->ly->trial = arena_new();
        m->ly->tried = &m2;
        lower(&m2, unit, count, true);
        for (int i = 0; i < m2.nfn; i++) core_forget(m2.fn[i]);
        m->ly->tried = NULL;
        arena_free(m->ly->trial);
        m->ly->trial = NULL;
        m->ly->arena = was;
        core_types_back(kept);
        m->ly->making = NULL;
        m->ly->depth = 0;
    }
    lower(m, unit, count, false);
}
static bool wants_early(const Node *n) {
    if (n->kind == N_COMPILE_TIME) return true;
    for (int i = 0; i < n->n; i++)
        if (n->kid[i] && wants_early(n->kid[i])) return true;
    return false;
}
/* a function that only says `try name()`, so that a failure that comes out of it is reported */
static Function *trying(G *g, L *l, const char *own, const char *name, int line, const Node *program) {
    Ly *ly = g->ly;
    Node *call = node_new(ly, N_CALL, line, 1, 2, node_new(ly, N_NAME, line, 1, 1, node_str(ly, name, line, 1)),
                          node_new(ly, N_LIST, line, 1, 0));
    Function *f = new_function(g, own, 0, line);
    f->arena = arena_new();
    ly->arena = f->arena;
    l->fn = f;
    l->env = NULL;
    l->dead = false;
    l->out = f->body = new_block(l);
    stmt(l, node_new(ly, N_EXPR, line, 1, 1, node_new(ly, N_UNARY, line, 1, 2, node_str(ly, "try", line, 1), call)),
         DROP, NULL);
    if (!l->dead) emit(l, program, I_RETURN);
    ly->arena = g->keep;
    finish(g, f);
    return f;
}
static void lower(Core *m, Unit **unit, int count, bool only_general) {
    for (int i = 0; i < count && m->forget; i++)
        if (wants_early(unit[i]->tree))
            m->forget = false; /* functions may have to run while compiling, so they are kept */
    G *g = arena_get(m->ly->arena, sizeof *g);
    g->ly = m->ly;
    g->m = m;
    g->keep = m->ly->arena;
    Ly *ly = m->ly;
    Node *program = unit[0]->tree;
    const Node *xs = program->kid[0];
    Space *all = arena_get(g->keep, (size_t)count * sizeof *all);
    for (int i = 0; i < count; i++) {
        all[i].unit = unit[i];
        all[i].use = arena_get(g->keep, ((size_t)unit[i]->nuse + 1) * sizeof(Space *));
        for (int k = 0; k < unit[i]->nuse; k++)
            for (int j = 0; j < count; j++)
                if (unit[j] == unit[i]->use[k]) all[i].use[k] = &all[j];
    }
    static Unit everyone = {.name = ""};
    static Space every = {.unit = &everyone};
    g->every = &every;
    g->space = all;
    g->nspace = count;
    g->base = &all[count - 1];
    for (int i = count - 1; i > 0; i--) collect(g, &all[i]);
    int script = collect(g, &all[0]);
    const int written = g->norder;
    for (int i = 0; i < count; i++)
        for (Concept *c = all[i].concepts; c; c = c->next) open_concept(g, c);
    for (int i = 0; i < g->norder; i++) open_params(g, g->order[i]);
    for (int i = 0; i < g->norder; i++) settle_open(g, g->order[i]);
    g->last_claim = &g->claims;
    for (int u = count - 1; u >= 0; u--)
        for (int i = 0; i < unit[u]->tree->kid[0]->n; i++) {
            const Node *n = unit[u]->tree->kid[0]->kid[i], *h = n->kid ? n->kid[1 < n->n] : NULL;
            if (n->kind != N_CLAIM) continue;
            enter(g, &all[u]);
            L l0 = {.g = g, .ly = ly}, *l = &l0;
            Concept *c = h->kind == N_INDEX ? concept_of(l, h->kid[0]) : NULL;
            if (!c) AT(l, n, "I don't know a concept '%s'", show(l, h->kind == N_INDEX ? h->kid[0] : h));
            Claim *k = arena_get(g->keep, sizeof *k);
            k->c = c;
            k->node = n;
            k->from = &all[u];
            bool mine = c->from == &all[u], family = false;
            for (int q = 0; q < h->kid[1]->n; q++) { /* is it about many types at once, as Pair[A, B]? */
                const Node *w = h->kid[1]->kid[q];
                if (w->kind == N_OPERATOR || !open_type(l, w, NULL)) continue;
                family = true;
                const TypeDef *d = w->kind == N_INDEX ? named_type(l, w->kid[0]) : NULL;
                mine |= d && d->from == &all[u];
            }
            if (family) fill_ops(c, h->kid[1], k->op, NULL);
            else fill_in(l, c, n, h->kid[1], k->type, k->op, NULL);
            for (int q = 0; q < c->n; q++) mine |= k->type[q] && k->type[q]->home == &all[u];
            if (!mine)
                AT(l, n,
                   "only the file that made the type or the concept can claim this; otherwise two packages could "
                   "disagree about it");
            if (family) {
                k->next = g->families;
                g->families = k;
                continue;
            }
            if (claimed(g, c, k->type, k->op))
                AT(l, n, "%s is claimed twice; once is enough", concept_text(l, c, k->type, k->op));
            *g->last_claim = k;
            g->last_claim = &k->next;
        }
    if (g->claims) { /* checked in a function that is thrown away */
        Function scratch = {.name = "a claim", .ret = NOTHING, .file = ""};
        Arena *was = ly->arena;
        ly->arena = arena_new();
        L l0 = {.g = g, .ly = ly, .fn = &scratch}, *l = &l0;
        l->out = new_block(l);
        ly->scratch = ly->arena;
        for (Claim *k = g->claims; k; k = k->next) {
            enter(g, k->from);
            verify(l, k);
        }
        arena_free(ly->arena);
        ly->arena = was;
        ly->scratch = NULL;
    }
    enter(g, &all[0]);
    ly->depth = 0;
    L top = {.g = g, .ly = ly, .script = true, .whole = program}, *l = &top;
    if (only_general) {
        l->script = false;
        Function nobody = {.name = "", .ret = NOTHING, .file = ""};
        l->fn = &nobody;
        check_general(g, l);
        return;
    }
    int k0 = 0;
    for (int u = count - 1; u >= 0; u--)
        for (int i = 0, first = !u; i < unit[u]->tree->kid[0]->n;
             i++) { /* types and functions that are fully described are checked even if unused */
            const Node *n = unit[u]->tree->kid[0]->kid[i];
            (void)first;
            enter(g, &all[u]);
            if (n->kind == N_TYPE) {
                if (g->now->unit->std) continue; /* only what is used */
                for (TypeDef *d = all[u].types; d; d = d->next)
                    if (d->node == n && !d->nparam) make_struct(l, d, NULL, n);
                continue;
            }
            if (n->kind != N_DEFINE) continue;
            {
                Def *d = g->order[k0++];
                if (g->now->unit->std) continue; /* the library is large, so only what is used is made */
                Type **arg = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof *arg);
                bool known = true;
                for (int k = 0; k < d->nparam && known; k++) {
                    bool var;
                    const Node *t = pattern(d->params->kid[k], &var);
                    if (!t) {
                        if (marked(n->kid[0], "proven"))
                            ly_fail(ly, n->line, n->col, "'%s' needs a type; proven code leaves nothing out",
                                    param_name(l, d->params->kid[k]));
                        known = false;
                        break;
                    }
                    if (has_letter(l, t)) {
                        known = false;
                        break;
                    }
                    arg[k] = resolve(l, t, true);
                }
                if (known && open_type(l, result_node(d), NULL)) known = false; /* its caller decides what it gives */
                if (known && n->kid[4]->kind != N_NONE) {
                    Function *f = instance(g, d, arg, NULL, n, l);
                    if (!u && !script && !d->nparam && is_same(d->name, "main")) m->entry = f;
                }
            }
            for (int q = 0; q < g->nq; q++)
                if (g->queue[q]->state == 0) body(g, g->queue[q]);
            g->nq = 0;
        }
    (void)written;
    enter(g, &all[0]);
    bool testing = m->testing;
    m->testing = false;
    if (script) {
        Function *f = new_function(g, "main", 0, 1);
        m->entry = f;
        f->arena = arena_new();
        ly->arena = f->arena;
        l->fn = f;
        l->out = f->body = new_block(l);
        for (int i = 0; i < xs->n; i++) {
            const Node *n = xs->kid[i];
            if (n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_USE && n->kind != N_CONCEPT &&
                n->kind != N_LIBRARY && n->kind != N_CLAIM)
                stmt(l, n, DROP, NULL);
        }
        if (!l->dead && m->names) { /* somebody wants to go on from here */
            for (Bind *b = l->env; b; b = b->next) {
                bool seen = *b->name == '_';
                for (int i = 0; i < m->nnamed && !seen; i++) seen = is_same(m->named[i].name, b->name);
                struct Named k = {b->name, b->v ? of(b->v) : b->lit, b->v && !b->fixed && b->v->var};
                if (!seen && k.at.type) PUSH(g->keep, m->named, m->nnamed, m->capnamed, k);
            }
            Instr *x = emit(l, program, I_NAMES);
            x->arg = arena_get(ly->arena, ((size_t)m->nnamed + 1) * sizeof(Atom));
            x->narg = m->nnamed;
            for (int i = 0; i < m->nnamed; i++) x->arg[i] = m->named[i].at;
        }
        if (!l->dead) emit(l, program, I_RETURN);
        unshare(l);
        ly->arena = g->keep;
        finish(g, f);
    } else if (m->entry &&
               m->entry->ret->kind != T_NOTHING) { /* main can fail: start with `try main()`, which reports it */
        if (!can_fail(m->entry->ret) || m->entry->ret->ftype[0]->kind != T_NOTHING)
            ly_fail(ly, m->entry->line, 1, "main gives back %s, but there is nobody to take it",
                    type_text(l, m->entry->ret));
        m->entry = trying(g, l, "start", "main", m->entry->line, program);
    }
    for (int q = 0; q < g->nq; q++)
        if (g->queue[q]->state == 0) body(g, g->queue[q]);
    for (int i = 0; testing && i < g->norder; i++) { /* a test may use try: if something fails, so does the test */
        const Def *d = g->order[i];
        const Function *f =
            d->made && d->from == &all[0] && !d->nparam && !strncmp(d->name, "test", 4) ? d->made->fn : NULL;
        if (!f || !can_fail(f->ret) || f->ret->ftype[0]->kind != T_NOTHING) continue;
        l->script = true;
        l->open_ret = false;
        trying(g, l, arena_fmt(g->keep, "try_%s", d->name), d->name, d->node->line, program);
    }
    for (int i = 0; i < g->norder; i++) names_known(l, g->order[i]);
    enter(g, &all[0]);
    write_callers(g, !testing);
    if (testing) {
        write_tests(g, program);
        write_callers(g, true);
    }
}
