/* A part of lower.c. The files of a program, from top to bottom. */

/* A function with conditions is checked where it is written: with a made-up T of which only the conditions are known. */
static void check_general(G *g, L *l) {
    for (int i = 0; i < g->norder; i++) {
        Def *d = g->order[i];
        const Node *w = d->node->kid[3];
        enter(g, d->from);
        l->types = NULL;
        if (d->absent || d->node->kid[4]->kind == N_NONE || marked(d->node->kid[0], "proven")) continue;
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
        k->missing = one.missing, k->asked = one.asked, k->nmissing = one.nmissing;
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
/* Is this a program, and no library? It has lines of its own, or a main. Then what it cannot get to is never looked at after it was read. */
static bool starts(const Unit *u) {
    for (int i = 0; i < u->tree->kid[0]->n; i++) {
        const Node *n = u->tree->kid[0]->kid[i];
        if (n->kind == N_DEFINE ? n->kid[1]->kind == N_CALL && is_name(n->kid[1]->kid[0], "main") && !n->kid[1]->kid[1]->n
                                : n->kind != N_TYPE && n->kind != N_CONCEPT && n->kind != N_CLAIM && n->kind != N_USE && n->kind != N_LIBRARY && n->kind != N_CONTEXT &&
                                      !(n->kind == N_ASSIGN && u->context))
            return true;
    }
    return false;
}
static bool has_kind(const Node *n, NodeKind a, NodeKind b) {
    if (n->kind == a || n->kind == b) return true;
    for (int i = 0; i < n->n; i++)
        if (n->kid[i] && has_kind(n->kid[i], a, b)) return true;
    return false;
}
void core_lower(Core *m, Unit **unit, int count) {
    bool general = false;
    for (int u = 0; u < count && !m->waits && (m->whole || !starts(unit[0])); u++)
        for (int i = 0; i < unit[u]->tree->kid[0]->n; i++) general |= unit[u]->tree->kid[0]->kid[i]->kind == N_CONCEPT;
    if (general) { /* first a separate pass, of which nothing is kept */
        Arena *was = m->ly->arena;
        m->ly->arena = m->ly->trial = arena_new();
        Core *m2 = m->ly->tried = arena_get(m->ly->trial, sizeof *m2);
        *m2 = (Core){.ly = m->ly, .context = arena_get(m->ly->trial, sizeof(Context)), .runner = m->runner, .forget = true};
        context_begin(m2->context, m->context->target);
        Context *mine = context_enter(m2->context);
        lower(m2, unit, count, true);
        for (int i = 0; i < m2->nfn; i++) core_forget(m2->fn[i]);
        m->ly->tried = NULL;
        arena_free(m->ly->trial);
        m->ly->trial = NULL;
        m->ly->arena = was;
        context_enter(mine);
        m->ly->making = NULL;
        m->ly->depth = 0;
    }
    lower(m, unit, count, false);
}
static bool wants_early(const Node *n) {
    if (n->kind == N_COMPILE_TIME || n->kind == N_ON || n->kind == N_PARALLEL) return true;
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
/* the lines of a program, as one function */
static Function *script_of(G *g, L *l, const Node *program) {
    Ly *ly = g->ly;
    Core *m = g->m;
    Function *f = new_function(g, "main", 0, 1);
    f->arena = arena_new();
    ly->arena = f->arena;
    l->fn = f;
    l->out = f->body = new_block(l);
    for (int i = 0; i < program->kid[0]->n; i++) {
        const Node *n = program->kid[0]->kid[i];
        if (n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_USE && n->kind != N_CONCEPT &&
            n->kind != N_LIBRARY && n->kind != N_CLAIM && n->kind != N_CONTEXT)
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
    if (!only_general) m->lowering = g; /* another context may already want something from this one */
    Node *program = unit[0]->tree;
    Space *all = arena_get(g->keep, (size_t)count * sizeof *all);
    for (int i = 0; i < count; i++) {
        all[i].unit = unit[i];
        all[i].use = arena_get(g->keep, ((size_t)unit[i]->nuse + 1) * sizeof(Space *));
        for (int k = 0; k < unit[i]->nuse; k++)
            for (int j = 0; j < count; j++)
                if (unit[j] == unit[i]->use[k]) all[i].use[k] = &all[j];
    }
    static Unit everyone = {.name = ""};
    g->every = arena_get(g->keep, sizeof *g->every);
    g->every->unit = &everyone;
    g->space = all;
    g->nspace = count;
    g->base = &all[count - 1];
    for (int i = count - 1; i > 0; i--) collect(g, &all[i]);
    int script = collect(g, &all[0]);
    const int written = g->norder;
    for (int i = 0; i < count; i++)
        for (Concept *c = all[i].concepts; c; c = c->next) open_concept(g, c);
    for (int i = 0; i < g->norder; i++) settle_where(g, g->order[i]);
    for (int i = 0; i < g->norder; i++)
        if (!g->order[i]->absent) open_params(g, g->order[i]);
    for (int i = 0; i < g->norder; i++) if (!g->order[i]->absent) settle_open(g, g->order[i]);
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
    const bool whole = m->whole || !(script || starts(unit[0]));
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
        for (int q = 0; q < g->nq && !whole; q++) g->queue[q]->queued = false; /* a claim asks whether a function is there, and not what is in it */
        if (!whole) g->nq = 0;
    }
    enter(g, &all[0]);
    ly->depth = 0;
    L top = {.g = g, .ly = ly, .script = true, .whole = program}, *l = &top;
    if (m->waits) return; /* all names have their meaning. What is made of them is decided by whoever comes and asks */
    if (only_general) {
        l->script = false;
        Function nobody = {.name = "", .ret = NOTHING, .file = ""};
        l->fn = &nobody;
        check_general(g, l);
        return;
    }
    if (whole || m->testing || ly_target->memory || ly_target->constants) m->lazily = false;
    for (int i = 0; i < count && m->lazily; i++) /* other contexts and threads want it complete */
        if (has_kind(unit[i]->tree, N_ON, N_PARALLEL)) m->lazily = false;
    int k0 = 0;
    for (int u = count - 1; u >= 0; u--)
        for (int i = 0, first = !u; i < unit[u]->tree->kid[0]->n;
             i++) { /* in a library, types and functions that are fully described are made even if nothing uses them */
            const Node *n = unit[u]->tree->kid[0]->kid[i];
            (void)first;
            enter(g, &all[u]);
            if (n->kind == N_TYPE) {
                if (g->now->unit->std || !whole) continue; /* only what is used */
                for (TypeDef *d = all[u].types; d; d = d->next)
                    if (d->node == n && !d->nparam) make_struct(l, d, NULL, n);
                continue;
            }
            if (n->kind != N_DEFINE) continue;
            {
                Def *d = g->order[k0++];
                if (d->absent) continue;
                if (g->now->unit->std) continue; /* the library is large, so only what is used is made */
                const bool starts_here = !u && !d->nparam && (is_same(d->name, "main") || (m->testing && !strncmp(d->name, "test", 4)));
                if (!whole && !starts_here) continue;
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
            make_bodies(g);
            if (!can_wait(g)) g->nq = 0;
        }
    (void)written;
    enter(g, &all[0]);
    bool testing = m->testing;
    m->testing = false;
    if (script) {
        m->entry = script_of(g, l, program);
    } else if (m->entry &&
               m->entry->ret->kind != T_NOTHING) { /* main can fail: start with `try main()`, which reports it */
        if (!can_fail(m->entry->ret) || m->entry->ret->ftype[0]->kind != T_NOTHING)
            ly_fail(ly, m->entry->line, 1, "main gives back %s, but there is nobody to take it",
                    type_text(l, m->entry->ret));
        m->entry = trying(g, l, "start", "main", m->entry->line, program);
    }
    make_bodies(g);
    for (int i = 0; testing && i < g->norder; i++) { /* a test may use try: if something fails, so does the test */
        const Def *d = g->order[i];
        const Function *f =
            d->made && d->from == &all[0] && !d->nparam && !strncmp(d->name, "test", 4) ? d->made->fn : NULL;
        if (!f || !can_fail(f->ret) || f->ret->ftype[0]->kind != T_NOTHING) continue;
        l->script = true;
        l->open_ret = false;
        trying(g, l, arena_fmt(g->keep, "try_%s", d->name), d->name, d->node->line, program);
    }
    for (int i = 0; i < g->norder && whole; i++) names_known(l, g->order[i]);
    enter(g, &all[0]);
    write_callers(g, !testing);
    if (testing) {
        write_tests(g, program);
        write_callers(g, true);
    }
    passes_compute(g);
    room_enough(g);
    m->lowering = m->forget ? NULL : g;
}
/* What other contexts asked for since the last time. false if that was nothing */
bool core_catch_up(Core *m) {
    G *g = m->lowering;
    bool any = false;
    if (g && can_wait(g)) return false;
    for (int q = 0; g && q < g->nq && !any; q++) any = g->queue[q]->state == 0;
    for (const Arrow *a = g ? g->arrows : NULL; a; a = a->next) any |= a->fn && a->built != a->type->nfield;
    if (!any) {
        if (g && g->looked != m->nfn) {
            g->looked = m->nfn;
            passes_compute(g);
            room_enough(g);
        }
        return false;
    }
    m->ly->arena = g->keep;
    m->ly->depth = 0;
    m->ly->making = NULL;
    for (int i = 0; i < m->nfn; i++) m->fn[i]->plan = NULL;
    write_callers(g, false);
    passes_compute(g);
    room_enough(g);
    g->nq = 0;
    return true;
}
/* The program got to a function that is still a syntax tree. Its types are known, and by now everything else that ever will be. */
void core_need(Core *m, Function *f) {
    G *g = m->lowering;
    Ly *ly = m->ly;
    Instance *in = f->waiting;
    if (!g || !in || in->state) return;
    ly->arena = g->keep;
    ly->depth = 0;
    ly->making = NULL;
    body(g, in);
    f->waiting = NULL;
    if (can_wait(g)) return;
    make_bodies(g); /* from now on all of it has to be known */
    write_callers(g, false);
    passes_compute(g);
    g->nq = 0;
}
/* More lines for a program that is there already. All the tables are as they were: what a name means, which functions there are and for
   which types. So only what these lines need for the first time is made. */
Function *core_more(Core *m, const Node *lines) {
    G *g = m->lowering;
    Ly *ly = m->ly;
    ly->arena = g->keep;
    ly->depth = 0;
    ly->making = NULL;
    m->names = NULL;
    if (!can_wait(g)) g->nq = 0;
    g->instances = g->retries = 0;
    g->early_left = EARLY_STEPS;
    enter(g, &g->space[0]);
    L top = {.g = g, .ly = ly, .script = true, .whole = lines};
    Function *f = script_of(g, &top, lines);
    for (const Arrow *a = g->arrows; a; a = a->next)
        if (a->built != a->type->nfield) /* such a value may take more room now, so where everything lies is worked out again */
            for (int i = 0; i < m->nfn; i++) m->fn[i]->plan = NULL;
    write_callers(g, false);
    passes_compute(g);
    room_enough(g);
    return f;
}
