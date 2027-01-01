/* A part of lower.c. slow = parallel for x in xs: work(x)

   The passes run at the same time, on as many processors as there are. That is safe without any care of the programmer, because a pass
   has nothing that it could share with another one: it becomes a function that gets copies of what it reads, and all it can write is the
   one value that it gives. That value is its place in the list. So the result never depends on which pass was first, and what a pass
   cannot do is refused here and not found out while running: change a name from outside, print, or ask something of the computer. */
static Node *name_at(L *l, const Node *at, const char *s) {
    return node_new(l->ly, N_NAME, at->line, at->col, 1, node_str(l->ly, s, at->line, at->col));
}
static void stays_inside(L *l, const Node *n, bool loop) { /* a pass cannot end the function around it, or the loop */
    if (n->kind == N_LAMBDA || n->kind == N_QUOTE) return;
    if (n->kind == N_RETURN) AT(l, n, "'return' would leave the function while the other passes still run. Let each pass give its value as the last line");
    if (!loop && (n->kind == N_BREAK || n->kind == N_CONTINUE))
        AT(l, n, "'%s' has no meaning here, because the passes run at the same time and not one after the other", node_name[n->kind]);
    loop |= n->kind == N_FOR || n->kind == N_WHILE;
    for (int i = 0; i < n->n; i++) stays_inside(l, n->kid[i], loop);
}
static Atom passes(L *l, const Node *n, Function *f, Atom first, Atom end, bool inclusive, const Atom *v, int k) {
    Type *t = list_of(l, n, f->ret);
    Instr *x = let(l, n, O_EACH, t, t, 0);
    x->callee = f;
    x->slot = inclusive;
    x->arg = arena_get(l->ly->arena, ((size_t)k + 2) * sizeof(Atom));
    x->arg[0] = first;
    x->arg[1] = end;
    for (int i = 0; i < k; i++) x->arg[i + 2] = v[i];
    x->narg = k + 2;
    l->g->passes = f->pass = true;
    return of(x->out);
}
/* Core that is read again has passes that are functions already, as in parallel for ys_place in 0..<n: one_pass(ys_place, xs). */
static Def *ready_made(L *l, const Node *nm, const Node *body, const Node **call) {
    if (body->kind == N_BLOCK && body->kid[0]->n == 1 && body->kid[0]->kid[0]->kind == N_EXPR) body = body->kid[0]->kid[0]->kid[0];
    if (body->kind != N_CALL || body->kid[0]->kind != N_NAME || strncmp(str(body->kid[0]), "one_pass", 8)) return NULL;
    const Node *args = body->kid[1];
    Def *d = defs_of(l->g, str(body->kid[0]));
    if (!d || d->next || d->home != l->g->now || d->nparam != args->n || !args->n || !is_name(args->kid[0], str(nm))) return NULL;
    for (int i = 0; i < args->n; i++) {
        bool var;
        const Node *t = pattern(d->params->kid[i], &var);
        if (!t || var || has_letter(l, t) || (i && is_name(args->kid[i], str(nm)))) return NULL;
    }
    *call = body;
    return d;
}
static Atom at_once(L *l, const Node *n, Type *want) {
    enum { MOST = 32 };
    const Node *loop = n->kid[0], *groups = loop->kid[0], *body = loop->kid[1];
    if (l->fn->proven) AT(l, n, "proven code has no parallel loops yet");
    if (groups->n != 1 || groups->kid[0]->kid[0]->n != 1)
        AT(l, n, "a parallel loop goes over one thing. For rows and columns, let each pass make a row: parallel for i in ...: for j in ...: ...");
    if (loop->kid[2]->n) AT(l, loop->kid[2]->kid[0], "a parallel loop takes no 'where'; check(...) in the pass does the same");
    const Node *nm = groups->kid[0]->kid[0]->kid[0], *over = groups->kid[0]->kid[1];
    if (over->kind == N_NONE) AT(l, n, "say what a parallel loop goes through, as in: parallel for x in xs: work(x)");
    stays_inside(l, body, false);
    if (can_fail(want)) want = want->ftype[0];
    Type *elem = is_list(want) ? want->elem : NULL;

    /* what it counts, and the lists that it goes through */
    Atom first = {0}, end = {0}, v[MOST];
    const char *name[MOST], *place = nm->kind == N_NAME && !is_name(nm, "_") ? str(nm) : symbol(l->ly, "parallel_place");
    Node *steps = node_new(l->ly, N_LIST, body->line, body->col, 0);
    int k = 0;
    bool inclusive = false;
    Span s;
    if (nm->kind == N_NAME && is_range(over, &s) && !s.by) {
        Atom two[4];
        Type *t = span_type(l, over, &s, two, NULL);
        first = coerce(l, over, two[0], t);
        end = coerce(l, over, two[1], t);
        inclusive = s.with;
        const Node *again;
        Def *d = nm->kind == N_NAME ? ready_made(l, nm, body, &again) : NULL;
        if (d && d->nparam <= MOST) {
            Type **type = arena_get(l->g->keep, (size_t)d->nparam * sizeof *type);
            bool var;
            for (int i = 0; i < d->nparam; i++) {
                type[i] = resolve(l, pattern(d->params->kid[i], &var), true);
                if (i) v[k++] = coerce(l, n, expr(l, again->kid[1]->kid[i], type[i]), type[i]);
            }
            return passes(l, n, instance(l->g, d, type, NULL, n, l), coerce(l, n, first, type[0]), coerce(l, n, end, type[0]), inclusive, v, k);
        }
    } else {
        const bool zip = over->kind == N_CALL && is_name(over->kid[0], "zip") && nm->kind == N_TUPLE;
        const int lists = zip ? over->kid[1]->n : 1;
        if (zip && (lists != nm->kid[0]->n || !lists || lists > MOST / 2))
            AT(l, nm, "zip joins %d arrays, but there are %d names", lists, nm->kid[0]->n);
        place = symbol(l->ly, "parallel_place");
        for (int i = 0; i < lists; i++) {
            v[k] = zip ? array(l, over->kid[1]->kid[i]) : expr(l, over, NULL);
            const bool range = in_base(l, v[k].type, "Range") || in_base(l, v[k].type, "Spaced"); /* each pass works out its own number */
            if (!zip && !range) v[k] = gone_through(l, over, v[k]);
            name[k] = symbol(l->ly, arena_fmt(l->ly->arena, "parallel_list_%d", i + 1));
            l->via = l->g->base;
            Atom size = range ? call(l, over, "length", &v[k], NULL, 1, INT, true) : size_of(l, over, v[k]);
            if (!i) end = size;
            else act(l, over, I_CHECK, "zip needs arrays of the same length", 1, op2(l, over, O_EQ, size.type, FLAG, end, size));
            const Node *to = zip ? nm->kid[0]->kid[i] : nm; /* x = parallel_list_1[parallel_place] */
            Node *at = node_new(l->ly, N_INDEX, over->line, over->col, 2, name_at(l, over, name[k]),
                                node_new(l->ly, N_LIST, over->line, over->col, 1, name_at(l, over, place)));
            if (!is_name(to, "_"))
                node_add(l->ly, steps, node_new(l->ly, N_ASSIGN, nm->line, nm->col, 4, node_new(l->ly, N_LIST, nm->line, nm->col, 0),
                                                node_str(l->ly, "=", nm->line, nm->col), to, at));
            k++;
        }
        first = coerce(l, over, whole(l, 0), end.type);
    }

    /* the pass as a function: its place, those lists, and every name around it that it uses */
    Bind *use[MOST];
    int used = 0;
    borrowed(l, body, use, &used, MOST - k);
    for (int i = 0; i < used; i++, k++) {
        v[k] = settle(l, n, use[i]->v ? of(use[i]->v) : use[i]->lit, NULL);
        name[k] = use[i]->name;
    }
    if (body->kind == N_BLOCK)
        for (int i = 0; i < body->kid[0]->n; i++) node_add(l->ly, steps, body->kid[0]->kid[i]);
    else node_add(l->ly, steps, node_new(l->ly, N_EXPR, body->line, body->col, 1, body));
    Node *last = steps->kid[steps->n - 1];
    if (last->kind == N_EXPR && last->kid[0]->kind == N_FOR) { /* a pass that is a loop gives a list, as f(xs) = for x in xs: ... does */
        const char *row = symbol(l->ly, "parallel_row");
        steps->kid[steps->n - 1] = node_new(l->ly, N_ASSIGN, last->line, last->col, 4, node_new(l->ly, N_LIST, last->line, last->col, 0),
                                            node_str(l->ly, "=", last->line, last->col), name_at(l, last, row), last->kid[0]);
        node_add(l->ly, steps, node_new(l->ly, N_EXPR, last->line, last->col, 1, name_at(l, last, row)));
    }
    Arena *const was = l->ly->arena;
    G *const g = l->g;
    l->ly->arena = g->keep;
    Type **type = arena_get(g->keep, ((size_t)k + 1) * sizeof *type);
    Node *params = node_new(l->ly, N_LIST, n->line, n->col, 1, name_at(l, nm, place));
    type[0] = first.type;
    for (int i = 0; i < k; i++) {
        node_add(l->ly, params, name_at(l, n, name[i]));
        type[i + 1] = v[i].type;
    }
    Def *d = arena_get(g->keep, sizeof *d);
    *d = (Def){.name = symbol(l->ly, "one_pass"), .from = g->now, .home = g->now, .params = params, .nparam = k + 1, .pass = true, .gives = elem};
    d->node = node_new(l->ly, N_DEFINE, n->line, n->col, 5, node_new(l->ly, N_LIST, n->line, n->col, 0), name_at(l, n, "one_pass"), NULL,
                       node_new(l->ly, N_LIST, n->line, n->col, 0), node_new(l->ly, N_BLOCK, body->line, body->col, 1, steps));
    l->ly->arena = was;
    Function *f = instance(g, d, type, l->types, n, l);
    if (f->ret->kind == T_NOTHING) AT(l, body, "nothing here gives a value to put in the list, and that is all a parallel loop is for");
    if (!elem && can_fail(f->ret))
        AT(l, body, "a pass can fail here, and the other passes would not know. Deal with it in the pass, as in: work(x) catch 0");
    return passes(l, n, f, first, end, inclusive, v, k);
}

/* ---- what a pass may not do. This is looked for in everything that it calls, once all functions are there */
typedef struct { const Function *f; const Instr *x; const char *why; } Unfit;
static Unfit alone(const Function *f, int mark, bool inside);
static Unfit alone_in(const Function *f, const Block *b, int mark, int inside) { /* inside: a text that is being built, or a last message */
    Unfit u = {0};
    for (int i = 0; b && i < b->n && !u.why; i++) {
        const Instr *x = b->at[i];
        const bool works = x->kind == I_LET || x->kind == I_CALL;
        if (x->kind == I_GATHER || x->kind == I_DIVERT) inside++;
        else if (works && x->op == O_WRITTEN) inside--;
        else if (x->kind == I_WRITE && !inside) u = (Unfit){f, x, "prints"};
        else if (works && x->op == O_ON) u = (Unfit){f, x, "goes to another context"};
        else if (works && x->op == O_HOST && x->slot != SYSTEM) u = (Unfit){f, x, "asks the computer something"};
        else if (works && (x->op == O_CALL || x->op == O_EACH))
            u = x->callee->library ? (Unfit){f, x, "calls another library"} : alone(x->callee, mark, inside > 0);
        if (!u.why) u = alone_in(f, x->yes, mark, inside);
        if (!u.why) u = alone_in(f, x->no, mark, inside);
        for (int k = 0; k < x->narm && !u.why; k++) u = alone_in(f, x->arm[k], mark, inside);
    }
    return u;
}
static Unfit alone(const Function *f, int mark, bool inside) { /* what was fine with printing is fine without */
    Function *seen = (Function *)f;
    if (seen->mark == mark + !inside || seen->mark == mark + 1) return (Unfit){0};
    seen->mark = mark + !inside;
    return alone_in(f, f->body, mark, inside);
}
static void look_for_loops(G *g, const Function *f, const Block *b) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        if (x->kind == I_LET && x->op == O_EACH) {
            g->marks += 2;
            Unfit u = alone(x->callee, g->marks, false);
            if (u.why) {
                for (int k = 0; k < g->nspace; k++)
                    if (is_same(g->space[k].unit->file, f->file)) enter(g, &g->space[k]);
                const bool here = u.f == x->callee || (u.f->pass && is_same(u.f->file, f->file));
                if (here) ly_fail(g->ly, u.x->line, 0, "this %s, and a parallel pass may only compute, because nobody knows which one would be first. Give the value back, and do this after the loop", u.why);
                ly_fail(g->ly, x->line, 0, "a pass here uses '%s', which %s (%s:%d). A parallel pass may only compute, because nobody knows which one would be first",
                        u.f->called ? u.f->called : u.f->name, u.why, u.f->file, u.x->line);
            }
        }
        look_for_loops(g, f, x->yes);
        look_for_loops(g, f, x->no);
        for (int k = 0; k < x->narm; k++) look_for_loops(g, f, x->arm[k]);
    }
}
static void passes_compute(G *g) {
    if (!g->passes) return;
    g->passes = false;
    for (int i = 0; i < g->m->nfn; i++) look_for_loops(g, g->m->fn[i], g->m->fn[i]->body);
}
