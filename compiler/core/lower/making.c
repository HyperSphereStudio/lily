/* A part of lower.c. Making a value from its parts, and getting at them. */

static int field_of(const Type *t, const char *s) {
    if (t && t->kind == T_STRUCT)
        for (int i = 0; i < t->nfield; i++)
            if (is_same(t->field[i], s)) return i;
    return -1;
}
static const char *field_hint(L *l, const Type *t, const char *s) {
    Guess g = {s, NULL, 9};
    if (t && t->kind == T_STRUCT)
        for (int k = 0; k < t->nfield; k++) guess(&g, t->field[k]);
    return g.best ? arena_fmt(l->ly->arena, ". Did you mean '%s'?", g.best) : "";
}
static Atom get(L *l, const Node *n, Atom a, int i) {
    Instr *x = let(l, n, O_GET, NULL, a.type->ftype[i], 1, a);
    x->path = arena_get(l->ly->arena, sizeof(int));
    x->path[0] = i;
    x->npath = 1;
    Atom r = of(x->out);
    return a.type->boxed && a.type->boxed[i] ? op2(l, n, O_LOAD, NULL, r.type->elem, r, coerce(l, n, whole(l, 0), INT))
                                             : r;
}
static Atom make(L *l, const Node *n, Type *t, Atom *v) { /* a value from its parts */
    for (int i = 0; i < t->nfield; i++) {
        v[i] = apart(l, n, coerce(l, n, v[i], part_type(t, i)));
        if (t->boxed && t->boxed[i]) v[i] = of(let(l, n, O_LIST, t->ftype[i], t->ftype[i], 1, v[i])->out);
    }
    Instr *x = let(l, n, O_MAKE, t, t, 0);
    x->arg = v;
    x->narg = t->nfield;
    return of(x->out);
}
static Atom index_atom(L *l, const Node *n, Atom xs) {
    Bind *env = l->env;
    say_last(l, n, xs, 0, 1);
    Atom i = settle(l, n, expr(l, n, l->fn->proven ? &ly_type[T_I32] : INT), l->fn->proven ? &ly_type[T_I32] : INT);
    l->env = env;
    if (in_base(l, i.type, "Range") || (!l->fn->proven && is_list(i.type) && (i.type->elem == INT || i.type->elem == FLAG))) return i;
    if (i.type->kind != T_I32 && i.type->kind != T_I64)
        AT(l, n, "an index is a whole number of type i32 or Int, not %s", type_text(l, i.type));
    return i;
}
static const char *const maths[] = {"sqrt", "sin", "cos", "exp", "log", "floor", "round"};
static const Op math_op[] = {O_SQRT, O_SIN, O_COS, O_EXP, O_LOG, O_FLOOR, O_ROUND};
static Op op_named(const char *s) {
    for (int i = 0; i < O_COUNT; i++)
        if (is_same(op_name[i], s)) return (Op)i;
    return O_COUNT;
}

/* Core written as source: i32.add(a, b), Bool.not(x), f32.from_i32(n) */
static Atom core_op(L *l, const Node *n, Type *t, const char *s, const Node *args) {
    if (t == &ly_none) AT(l, n, "none has no operations");
    if (!strncmp(s, "from_", 5)) {
        Type *g = type_base(s + 5);
        if (!g || !is_num(g) || !is_num(t) || args->n != 1) AT(l, n, "Core has no operation '%s.%s'", t->name, s);
        return op1(l, n, O_FROM, t, t, coerce(l, args->kid[0], expr(l, args->kid[0], g), g));
    }
    if (is_text(t) && is_same(s, "written") && !args->n) return of(let(l, n, O_WRITTEN, ly_text, ly_text, 0)->out);
    if (is_text(t) && is_same(s, "bytes") && args->n == 1)
        return op1(l, n, O_BYTES, ly_text, type_array(l->ly, &ly_type[T_U8]),
                   coerce(l, args->kid[0], expr(l, args->kid[0], NULL), ly_text));
    if (is_text(t) && is_same(s, "words") && args->n == 1 && (l->g->now->unit->std || l->g->now->unit->root))
        return op1(l, n, O_WORDS, ly_text, ly_text,
                   coerce(l, args->kid[0], expr(l, args->kid[0], NULL), type_array(l->ly, &ly_type[T_U8])));
    Op op = op_named(s);
    int want = op >= O_ADD && op <= O_POW ? (op == O_NEG || op == O_NOT || (op >= O_ABS && op <= O_FLOOR) ? 1 : 2) : -1;
    if (op == O_HASH && args->n == 1)
        return op1(l, n, op, t, &ly_type[T_U64], coerce(l, args->kid[0], expr(l, args->kid[0], t), t));
    if (op == O_POW && is_int(t)) AT(l, n, "Core has no powers of whole numbers; write x^k");
    if (want >= 0 && !is_num(t) && t != FLAG && !is_text(t))
        AT(l, n, "%s is no number, so it has no '%s'", type_text(l, t), s);
    if (want < 0 || args->n != want) AT(l, n, "Core has no operation '%s.%s' with %d values", t->name, s, args->n);
    Atom a = coerce(l, args->kid[0], expr(l, args->kid[0], t), t);
    Type *r = op >= O_EQ && op <= O_GE ? FLAG : t;
    return want == 1 ? op1(l, n, op, t, r, a)
                     : op2(l, n, op, t, r, a, coerce(l, args->kid[1], expr(l, args->kid[1], t), t));
}
static bool type_value(L *l, const Node *a, Atom *out);
static Atom convert(L *l, const Node *n, Type *t, const Node *arg) {
    Atom a = expr(l, arg, is_int(t) ? NULL : t), v[2];
    if (special(a.type) &&
        type_value(l, n->kid[0],
                   &v[0])) { /* Real(x) for a type of somebody's own: extend convert(as: Type[Real], x: Mine) = ... */
        v[1] = a;
        l->via = l->g->base;
        return call(l, n, "convert", v, NULL, 2, t, true);
    }
    if (!a.type && a.kind == A_FLOAT && is_int(t)) a = coerce(l, arg, a, REAL);
    if (!a.type) return coerce(l, arg, a, t);
    sure(l, arg, a);
    if (!is_num(t) || !is_num(a.type)) AT(l, n, "%s cannot be converted to %s", type_text(l, a.type), t->name);
    if (is_int(t) && is_float(a.type) && l->fn->proven)
        AT(l, n, "a real number cannot become a whole one in proven code yet");
    return a.type == t ? a : op1(l, n, O_FROM, t, t, a);
}
/* what a field gets if nobody says: written in the file of the type, and it means what it means there */
static Atom usual_value(L *l, const TypeDef *d, const Type *t, const Node *e, Type *want) {
    Space *was = enter(l->g, d->from);
    Bind *env = l->env;
    TypeBind *types = l->types;
    l->env = NULL;
    l->types = NULL;
    for (int k = 0; t && k < d->nparam; k++) l->types = bind_type(l->g->keep, l->types, d->param[k], t->arg[k]);
    Atom a = expr(l, e, want);
    l->env = env;
    l->types = types;
    enter(l->g, was);
    return a;
}
/* an unknown type in p that is not known yet, or NULL */
static const char *open_type(L *l, const Node *p, const TypeBind *env) {
    if (p->kind == N_NAME) return unknown_letter(l, str(p)) && !lookup_type((TypeBind *)env, str(p)) ? str(p) : NULL;
    const char *s = NULL;
    if (p->kind == N_INDEX) {
        bool list = p->kid[0]->kind == N_NAME && array_name(str(p->kid[0]));
        for (int i = 0; i < p->kid[1]->n && !s; i++)
            if (!(i && list)) s = open_type(l, p->kid[1]->kid[i], env);
    } else if (p->kind != N_NAMED && p->kind != N_STR)
        for (int i = 0; i < p->n && !s; i++) s = open_type(l, p->kid[i], env);
    return s;
}
/* What a function that is handed over gives settles the unknown types around it: with f: A -> B, and A known, B is what f
   gives for an A. Lily finds out by writing the call down and throwing it away. */
static void learn(L *l, const Node *at, const Node *p, Atom f, TypeBind **env) {
    const Type *t = f.type;
    int takes = 0;
    if (p->kind != N_ARROW || !t || t->kind != T_STRUCT || !t->calls || !open_type(l, p->kid[1], *env)) return;
    taken(p, 0, &takes);
    TypeBind *was = l->types;
    l->types = *env;
    Type **w = arena_get(l->ly->arena, ((size_t)takes + 1) * sizeof *w);
    bool known = true;
    for (int i = 0; i < takes; i++) known = known && (w[i] = resolve(l, taken(p, i, &takes), false));
    l->types = was;
    if (!known) return;
    Block *now = l->out;
    int before = now->n;
    bool dead = l->dead;
    Bind *names = l->env;
    Node *args = node_new(l->ly, N_LIST, at->line, at->col, 0);
    for (int i = 0; i < takes; i++) {
        const char *s = arena_fmt(l->ly->arena, " given %d", i);
        bind_atom(l, s, later(l, at, w[i]));
        node_add(l->ly, args, node_new(l->ly, N_NAME, at->line, at->col, 1, node_str(l->ly, s, at->line, at->col)));
    }
    Type *gives = natural(call_value(l, at, f, args, NULL));
    l->env = names;
    l->out = now;
    now->n = before;
    l->dead = dead;
    if (gives && gives != NOTHING) fits(l, p->kid[1], gives, env);
}
/* [] or Dict(): what goes into it is known only from what is around it */
static bool is_empty(L *l, const Node *n) {
    if (n->kind == N_ARRAY) return !n->kid[0]->n;
    if (n->kind != N_CALL || n->kid[1]->n || n->kid[0]->kind != N_NAME) return false;
    const TypeDef *d = typedef_of(l->g, str(n->kid[0]));
    return d && d->nparam;
}
/* name: Array[u8, 4] always holds 4 */
static int fixed_length(L *l, const Type *t, int i) {
    const Node *fs =
        t->def && t->def->kind == N_TYPE && t->def->kid[3]->kind == N_BLOCK ? t->def->kid[3]->kid[0] : NULL;
    const Node *p = fs && i < fs->n && fs->kid[i]->kind == N_DECLARE ? fs->kid[i]->kid[2] : NULL;
    long long n;
    (void)l;
    return p && p->kind == N_INDEX && p->kid[0]->kind == N_NAME && array_name(str(p->kid[0])) && p->kid[1]->n == 2 &&
                   plain_int(p->kid[1]->kid[1], &n) && n >= 0 && n <= INT32_MAX
               ? (int)n
               : -1;
}
static void right_length(L *l, const Node *at, const Type *t, int i, Atom a) {
    int n = fixed_length(l, t, i);
    if (l->fn->proven) return;
    act(l, at, I_CHECK,
        arena_fmt(l->ly->arena, "%s of %s always holds exactly %d, and this list is longer or shorter", t->field[i],
                  type_text(l, t), n),
        1, op2(l, at, O_EQ, INT, FLAG, op1(l, at, O_SIZE, INT, INT, a), coerce(l, at, whole(l, n), INT)));
}
static Atom construct(L *l, const Node *n, TypeDef *d, Type *t, const Node *args, Type *want) {
    if (!t && d->nparam) t = wanted_as(d, want);
    bool trusted = l->trusted;
    l->trusted = false;
    const Unit *unit = l->g->now->unit;
    if (!trusted && unit->package && d->from->unit->std && is_same(d->from->unit->name, "code") &&
        (is_same(d->name, "Name") || is_same(d->name, "Call"))) { /* a package's names are its own */
        int most = d->name[0] == 'N' ? 1 : 2;
        bool says = args->n > most;
        for (int i = 0; i < args->n; i++)
            says |= args->kid[i]->kind == N_NAMED && is_same(args->kid[i]->kid[0]->text, "from");
        if (says)
            AT(l, n,
               "a package cannot say where a name comes from; to keep the names of code it was given, use with_parts");
        Node *more = node_new(l->ly, N_LIST, args->line, args->col, 0);
        for (int i = 0; i < args->n; i++) node_add(l->ly, more, args->kid[i]);
        node_add(l->ly, more,
                 node_new(l->ly, N_NAMED, n->line, n->col, 2, node_str(l->ly, "from", n->line, n->col),
                          node_new(l->ly, N_TEXT, n->line, n->col, 1,
                                   node_str(l->ly, arena_fmt(l->ly->arena, "\"%s\"", unit->name), n->line, n->col))));
        args = more;
    }
    if (d->node->kid[3]->kind == N_NONE) {
        if (args->n) AT(l, n, "'%s' has no parts to reach into", d->name);
        return of(let(l, n, O_MAKE, t, t, 0)->out);
    }
    const Node *fields = d->node->kid[3]->kind == N_BLOCK ? d->node->kid[3]->kid[0] : NULL;
    if (!fields) AT(l, n, "'%s' is a choice, so say which one", d->name);
    int nf = fields->n;
    const Node **from = arena_get(l->ly->arena, ((size_t)nf + 1) * sizeof *from);
    Atom *v = arena_get(l->ly->arena, ((size_t)nf + 1) * sizeof *v);
    if (args->n > nf) AT(l, n, "'%s' has %d fields, not %d", d->name, nf, args->n);
    for (int i = 0; i < args->n; i++) {
        const Node *a = args->kid[i];
        int k = i;
        if (a->kind == N_NAMED) {
            for (k = 0; k < nf && !is_same(fields->kid[k]->kid[1]->text, a->kid[0]->text); k++) {}
            if (k == nf) AT(l, a, "'%s' has no field named '%s'", d->name, a->kid[0]->text);
            a = a->kid[1];
        }
        if (from[k]) AT(l, a, "the field '%s' is given twice; once is enough", fields->kid[k]->kid[1]->text);
        from[k] = a;
    }
    TypeBind *env = NULL;
    for (int i = 0; i < nf; i++) {
        const Node *f = fields->kid[i];
        if (f->kind != N_DECLARE) AT(l, f, "a type is made of lines like 'name: Type'");
        bool usual = !from[i];
        if (usual) from[i] = f->kid[4];
        if (from[i]->kind == N_NONE) AT(l, n, "'%s' still needs a value for '%s'", d->name, f->kid[1]->text);
        if (!t && is_empty(l, from[i])) continue; /* once the type is known */
        if (!usual) v[i] = expr(l, from[i], t ? part_type(t, i) : NULL);
        else v[i] = usual_value(l, d, t, from[i], t ? part_type(t, i) : NULL);
    }
    if (!t) { /* find the unknown types from the values: typed ones first, bare numbers after */
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < nf; i++) {
                const Node *p = fields->kid[i]->kid[2];
                if (!!v[i].type == !!pass || (!v[i].type && !v[i].text)) continue;
                bool letter = false;
                for (int k = 0; k < d->nparam; k++) letter |= is_name(p, d->param[k]);
                if (v[i].type) {
                    Space *here = enter(l->g, d->from);
                    const TypeDef *was = l->unknown;
                    l->unknown = d;
                    int k = fits(l, p, v[i].type, &env);
                    l->unknown = was;
                    enter(l->g, here);
                    if (k < 0)
                        AT(l, from[i], "'%s' is %s, which does not fit the field '%s'", show(l, from[i]),
                           type_text(l, v[i].type), fields->kid[i]->kid[1]->text);
                } else if (letter && !lookup_type(env, str(p)))
                    env = bind_type(l->ly->arena, env, str(p), natural(v[i]));
            }
        for (int i = 0; i < nf; i++) {
            Space *here = enter(l->g, d->from);
            const TypeDef *was = l->unknown;
            l->unknown = d;
            learn(l, n, fields->kid[i]->kid[2], v[i], &env);
            l->unknown = was;
            enter(l->g, here);
        }
        Type **arg = arena_get(l->ly->arena, ((size_t)d->nparam + 1) * sizeof *arg);
        for (int k = 0; k < d->nparam; k++)
            if (!(arg[k] = lookup_type(env, d->param[k])))
                AT(l, n, "I can't work out the type '%s' of '%s' from this; tell me with %s[...](...)", d->param[k],
                   d->name, d->name);
        t = make_struct(l, d, arg, n);
        for (int i = 0; i < nf; i++)
            if (!v[i].type && !v[i].text)
                v[i] = from[i] == fields->kid[i]->kid[4] ? usual_value(l, d, t, from[i], part_type(t, i))
                                                         : expr(l, from[i], part_type(t, i));
    }
    for (int i = 0; i < nf; i++) v[i] = coerce(l, from[i], v[i], part_type(t, i));
    for (int i = 0; i < nf; i++)
        if (is_list(v[i].type) && fixed_length(l, t, i) >= 0) right_length(l, from[i], t, i, v[i]);
    Atom made = make(l, n, t, v);
    if (t->rules) {
        const char *text;
        Atom ok = keeps_own(l, n, made, &text);
        act(l, n, I_CHECK, arena_fmt(l->ly->arena, "%s needs '%s'", d->name, text), 1, ok);
    }
    return made;
}
