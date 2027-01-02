/* A part of lower.c. in context gpu: blur(image)

   These lines are done in another context. They are a syntax tree like all others, so nothing about them has been decided yet.
   Here they become a function of that context: its names, its Int, its dispatch tables. What they use of the values around them is
   handed over as a copy, and what they give comes back as one.

   So a type has to be found again on the other side. Int is Int there too, even if it has fewer bits, and a number that does not fit
   stops the program. A type of yours is the one from the same lines of the same file. */
typedef struct Crossing {
    struct Crossing *next;
    const Node *n;
    Def *d;
} Crossing;

static Space *same_file(G *to, const Space *s, const G *from) {
    if (s == &from->space[0]) return &to->space[0];
    for (int i = 0; i < to->nspace; i++) {
        const Unit *u = to->space[i].unit;
        if (u == s->unit || (!u->std && u->src == s->unit->src) || (!strcmp(u->file, s->unit->file) && !strcmp(u->src, s->unit->src)))
            return &to->space[i];
    }
    return NULL;
}
/* l is where the type goes. Messages are about the place `at`, which both sides have */
static Type *type_over(L *l, const Type *t, const G *from, const Node *at) {
    const Context *c = from->m->context;
    if (t == &c->none) return &ly_none;
    if (is_text(t)) return ly_text;
    if (t->counts) return count_type(l->g, t->count);
    if (t->kind < T_BOOL && t == &c->base[c->target->whole]) return INT;
    if (t->kind < T_BOOL && t == &c->base[c->target->real]) return REAL;
    if (t->calls || t->arrow)
        AT(l, at, "a function cannot go from one context to another yet; what it gives can, or the lines there can have it themselves");
    Arena *was = l->ly->arena;
    l->ly->arena = l->g->keep;
    Type *r = NULL;
    if (is_list(t)) r = type_array(l->ly, type_over(l, t->elem, from, at));
    else if (t->kind == T_STRUCT || t->kind == T_CHOICE) {
        const TypeDef *d = def_of(t);
        Type **part = arena_get(l->g->keep, ((size_t)t->nfield + (size_t)t->narg + 1) * sizeof *part);
        if (is_tuple(t)) {
            for (int i = 0; i < t->narg; i++) part[i] = type_over(l, t->arg[i], from, at);
            r = make_struct(l, tuple_def(l->g, at, t->narg), part, at);
        } else if (d) {
            Space *s = same_file(l->g, t->home, from);
            TypeDef *e = s ? type_in(s, d->name) : NULL;
            if (!e) AT(l, at, "the type %s does not exist in that context", d->name);
            for (int i = 0; i < t->narg; i++) part[i] = type_over(l, t->arg[i], from, at);
            r = make_struct(l, e, part, at);
        } else if (t->kind == T_CHOICE) {
            for (int i = 0; i < t->nfield; i++) part[i] = type_over(l, t->ftype[i], from, at);
            r = make_choice(l, at, part, t->nfield, NULL, NULL);
        }
        if (!r || r->nfield != t->nfield) AT(l, at, "values of this type cannot go from one context to another yet: %s", type_text(l, t));
    } else r = &ly_type[t->kind];
    l->ly->arena = was;
    return r;
}
/* the names around the block that it uses, each once */
static void borrowed(L *l, const Node *n, Bind **found, int *k, int most) {
    if (n->kind == N_NAME) {
        Bind *b = find(l->env, str(n));
        for (int i = 0; i < *k; i++)
            if (found[i] == b) return;
        if (!b || b->ours) return;
        if (*k == most) AT(l, n, "these lines use more than %d values from around them", most);
        found[(*k)++] = b;
        return;
    }
    for (int i = n->kind == N_NAMED || n->kind == N_ON; i < n->n; i++) borrowed(l, n->kid[i], found, k, most);
}
/* As with `use`, a file of yours beside the program goes first, and then those that Lily knows */
static const Target *which(L *l, const Node *name) {
    Arena *a = l->ly->arena;
    Buf why = {0};
    char *s = arena_text(a, str(name), strlen(str(name)));
    const char *file = l->ly->file, *slash = strrchr(file, '/'), *no = "";
    const Target *t = NULL;
    const Unit *const u = l->g->now->unit;
    for (int i = 0; u->tree && i < u->tree->kid[0]->n; i++) { /* context mychip on chip: ... in this very file */
        const Node *n = u->tree->kid[0]->kid[i];
        if (n->kind != N_CONTEXT || !is_same(n->kid[0]->text, str(name))) continue;
        t = target_read(s, u->file, arena_text(a, u->src, u->len), &why);
        no = arena_text(a, why.data ? why.data : "", why.len);
        buf_free(&why);
        if (!t) AT(l, name, "%.900s", no);
        return t;
    }
    if (!l->g->now->unit->package && !l->g->now->unit->std && !l->g->now->unit->context) {
        const char *path = slash ? arena_fmt(a, "%.*s/%s.lil", (int)(slash - file), file, s) : arena_fmt(a, "%s.lil", s);
        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            t = target_named(path, strlen(path), &why);
            no = arena_text(a, why.data ? why.data : "", why.len);
            buf_free(&why);
            if (!t) AT(l, name, "%.900s", no);
            return t;
        }
    }
    for (int i = 0; !t && i < 2; i++) { /* linux_x64 is linux-x64 */
        t = target_named(s, strlen(s), &why);
        for (char *c = s; *c; c++)
            if (*c == '_') *c = '-';
    }
    buf_free(&why);
    if (!t) AT(l, name, "I don't know a context named '%s'. gpu and here are some, and %s.lil beside this program would be one of yours", str(name), str(name));
    return t;
}
typedef struct { /* kept in an arena, because a mistake jumps past everything that C keeps in registers */
    jmp_buf outer;
    Context *context;
    Arena *arena;
    Space *now;
    const Making *making;
    int depth;
    Function *made;
} Visit;
/* The same lines, where a loop on the last one is the list that it gives: xs = in context gpu: for ... */
static Node *list_at_the_end(Ly *ly, Node *lines) {
    const Node *xs = lines->kind == N_BLOCK ? lines->kid[0] : NULL, *end = xs && xs->n ? xs->kid[xs->n - 1] : NULL;
    if (!end || end->kind != N_EXPR || end->kid[0]->kind != N_FOR) return lines;
    Node *all = node_new(ly, N_LIST, xs->line, xs->col, 0);
    for (int i = 0; i < xs->n - 1; i++) node_add(ly, all, xs->kid[i]);
    node_add(ly, all, node_new(ly, N_RETURN, end->line, end->col, 1, end->kid[0]));
    return node_new(ly, N_BLOCK, lines->line, lines->col, 1, all);
}
static Atom on_place(L *l, const Node *n, Mode mode) {
    enum { MOST = 32 };
    if (l->fn->proven) AT(l, n, "proven code stays in one context");
    if (l->g->general) AT(l, n, "a function that is checked for every type it may get, because it says where, cannot go to another context yet");
    Core *const m = core_place(l->g->m, str(n->kid[0]), which(l, n->kid[0]));
    if (m == l->g->m) return block(l, n->kid[1], mode, NULL); /* we are there already */
    G *const g = m->lowering;
    Ly *const ly = g->ly;
    Bind *use[MOST];
    Atom v[MOST];
    int k = 0;
    borrowed(l, n->kid[1], use, &k, MOST);
    for (int i = 0; i < k; i++) v[i] = settle(l, n, use[i]->v ? of(use[i]->v) : use[i]->lit, NULL);
    Visit *const was = arena_get(l->ly->arena, sizeof *was);
    Type **const type = arena_get(g->keep, MOST * sizeof *type);
    *was = (Visit){.arena = ly->arena, .now = g->now, .making = ly->making, .depth = ly->depth};
    memcpy(&was->outer, &ly->escape, sizeof was->outer);
    was->context = context_enter(m->context);
    const bool failed = setjmp(ly->escape);
    if (!failed) {
        Function nobody = {.name = "", .ret = NOTHING, .file = ""};
        L there = {.g = g, .ly = ly, .fn = &nobody}, *o = &there;
        ly->depth = l->ly->depth;
        ly->arena = g->keep;
        Space *home = same_file(g, l->g->now, l->g);
        enter(g, home ? home : &g->space[0]);
        if (!home) AT(o, n, "this file does not belong to that context");
        TypeBind *env = NULL;
        for (const TypeBind *b = l->types; b; b = b->next) env = bind_type(g->keep, env, b->name, type_over(o, b->type, l->g, n));
        for (int i = 0; i < k; i++) type[i] = type_over(o, v[i].type, l->g, n);
        Crossing *c = g->crossings;
        while (c && c->n != n) c = c->next;
        if (!c) {
            const int line = n->line, col = n->col;
            Node *params = node_new(ly, N_LIST, line, col, 0);
            for (int i = 0; i < k; i++) node_add(ly, params, node_new(ly, N_NAME, line, col, 1, node_str(ly, use[i]->name, line, col)));
            Def *d = arena_get(g->keep, sizeof *d);
            *d = (Def){.name = symbol(ly, arena_fmt(g->keep, "in_%s", str(n->kid[0]))), .from = home, .home = home, .params = params, .nparam = k, .over = true};
            d->node = node_new(ly, N_DEFINE, line, col, 5, node_new(ly, N_LIST, line, col, 0), n->kid[0], NULL,
                               node_new(ly, N_LIST, line, col, 0), mode == VALUE ? list_at_the_end(ly, n->kid[1]) : n->kid[1]);
            c = arena_get(g->keep, sizeof *c);
            *c = (Crossing){g->crossings, n, d};
            g->crossings = c;
        }
        was->made = instance(g, c->d, type, env, n, o);
        was->made->core = m;
    }
    context_enter(was->context);
    memcpy(&ly->escape, &was->outer, sizeof was->outer);
    if (failed) core_mistake(l->ly, ly); /* it is a mistake of this program, wherever it was found */
    enter(g, was->now);
    ly->arena = was->arena;
    ly->making = was->making;
    ly->depth = was->depth;
    Function *const f = was->made;
    Type *gives = f->ret->kind == T_NOTHING ? NOTHING : type_over(l, f->ret, g, n);
    Instr *x = let(l, n, O_ON, gives, gives == NOTHING ? FLAG : gives, 0);
    x->callee = f;
    x->arg = arena_get(l->ly->arena, ((size_t)k + 1) * sizeof(Atom));
    for (int i = 0; i < k; i++) x->arg[i] = v[i];
    x->narg = k;
    return gives == NOTHING ? (Atom){.type = NOTHING} : of(x->out);
}
