/* A part of lower.c. Fields and calls: which definition a call means, and what the built-in functions become. */

/* ---- fields and calls */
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
enum { MOST_RETRIES = 100000 };
static bool builtin(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    int k = args->n;
    const Node *a0 = k ? args->kid[0] : NULL;
    *out = (Atom){.type = NOTHING};
    if (is_same(s, "print")) {
        print(l, n, args);
        return true;
    }
    if (is_same(s, "pass") && !k) return true;
    /* Built-in names that came later give way to a package that had them first, so that a new Lily never changes an old program */
    const Space *theirs = meant(l, n, s);
    bool free = !theirs || theirs->unit->std || theirs == l->g->every || theirs == l->g->now;
    for (const struct Settled *t = l->settled; t && !free; t = t->up) free = t->call == n;
    if (free && is_same(s, "hash") && k == 1) {
        Atom a = settle(l, a0, expr(l, a0, NULL), NULL);
        sure(l, a0, a);
        if (a.type == NOTHING) AT(l, a0, "'%s' gives no value", show(l, a0));
        *out = hash_of(l, n, a);
        return true;
    }
    if (free && is_same(s, "before") && k == 2) {
        Atom a = expr(l, a0, NULL), b = expr(l, args->kid[1], a.type);
        Type *t = join(l, n, a, b, NULL);
        *out = ordered(l, n, coerce(l, a0, a, t), coerce(l, args->kid[1], b, t), true);
        return true;
    }
    if (free && is_same(s, "same") && k == 2) {
        Node *what = node_new(l->ly, N_LIST, n->line, n->col, 1, node_str(l->ly, "==", n->line, n->col));
        *out = expr(l, node_new(l->ly, N_COMPARE, n->line, n->col, 2, what, args), FLAG);
        return true;
    }
    static const char *const inner[] = {"write", "either", "leave", "trail", "divert", "stop", "gather"};
    for (int i = 0; i < 7; i++)
        if (i && !l->g->now->unit->root && !(l->g->now->unit->std && i == 6) && is_same(s, inner[i]))
            return false; /* the compiler's own words, for reading Core back */
    if (is_same(s, "either") && k <= 1 && want && want->kind == T_CHOICE) {
        *out = either(l, n, k ? expr(l, a0, NULL) : *out, want);
        return true;
    }
    if (is_same(s, "leave") && k == 1 && a0->kind == N_NAME) {
        Exit *e = l->exits;
        while (e && !is_same(e->name, str(a0))) e = e->next;
        if (!e) AT(l, n, "'%s' is not a block around this line", str(a0));
        e->left = true;
        go(l, n, e->x);
        return true;
    }
    if (is_same(s, "trail") && k == 2 && a0->kind == N_TEXT && args->kid[1]->kind == N_NUM) {
        Atom t = text_atom(l, a0, arena_text(l->ly->arena, str(a0) + 1, strlen(str(a0)) - 2)),
             h = number(l, args->kid[1]);
        if (h.kind != A_INT || h.i < 0 || h.i > TRAIL_RESUME) AT(l, n, "Core has no such step of a trail");
        Instr *x = emit(l, n, I_TRAIL);
        x->text = (const char *)(intptr_t)t.i;
        x->slot = (int)h.i;
        return true;
    }
    if (is_same(s, "gather") && !k) {
        emit(l, n, I_GATHER);
        return true;
    }
    if (is_same(s, "host") && k && a0->kind == N_NUM &&
        (l->g->now->unit->own ||
         l->g->now->unit->std)) { /* what only the C around it can do; the numbers are in ly.h */
        int which = str(a0)[0] - '0';
        Instr *x = let(l, n, O_HOST, ly_text, ly_text, 0);
        x->slot = which;
        if (k > 1) {
            Block *o = l->out;
            o->n--;
            Atom a = coerce(l, n, expr(l, args->kid[1], NULL), ly_text);
            PUSH(l->ly->arena, o->at, o->n, o->cap, x);
            x->arg = arena_get(l->ly->arena, sizeof(Atom));
            x->arg[0] = a;
            x->narg = 1;
        }
        *out = of(x->out);
        return true;
    }
    if (is_same(s, "divert") && !k) {
        emit(l, n, I_DIVERT);
        return true;
    }
    if (is_same(s, "stop") && (!k || (k == 1 && a0->kind == N_NUM))) {
        emit(l, n, I_STOP)->slot = k ? STOP_MISTAKE : STOP_FAILURE;
        l->dead = true;
        return true;
    }
    if (is_same(s, "writewords") && k == 1 && (l->g->now->unit->std || l->g->now->unit->root)) {
        Atom a = expr(l, a0, NULL);
        act(l, n, I_WRITE, NULL, 1, a);
        l->out->at[l->out->n - 1]->slot = 1;
        return true;
    } /* text as a program would write it */
    bool filled = a0 && a0->kind == N_TEXT && has_values(str(a0));
    if (is_same(s, "write") && k == 1 && !l->g->now->unit->print && strncmp(l->fn->name, "show", 4))
        AT(l, n,
           "the package %s writes on the screen, but was approved only to compute; only in extend show(...) can it "
           "write, and "
           "that goes into the text of a value",
           l->g->now->unit->name);
    if (is_same(s, "write") && k == 1 && (filled || !l->g->now->unit->root)) {
        if (a0->kind == N_TEXT) {
            Pieces p = {0};
            pieces_of(l, &p, a0);
            for (int i = 0; i < p.n; i++)
                if (p.at[i].raw) write_text(l, n, p.at[i].raw);
                else write_value(l, n, p.at[i].a);
        } else write_value(l, n, settle(l, a0, expr(l, a0, NULL), NULL));
        return true;
    }
    if (is_same(s, "write") && k == 1) {
        Atom a = a0->kind == N_TEXT ? text_atom(l, a0, arena_text(l->ly->arena, str(a0) + 1, strlen(str(a0)) - 2))
                                    : settle(l, a0, expr(l, a0, NULL), NULL);
        if (a.type && !is_num(a.type) && a.type != FLAG && !is_text(a.type)) write_value(l, n, a);
        else act(l, n, I_WRITE, NULL, 1, a);
        return true;
    }
    if (is_same(s, "check") && (k == 1 || (k == 2 && args->kid[1]->kind == N_TEXT))) {
        if (k == 2 && !l->fn->proven &&
            has_values(str(args->kid[1]))) { /* the values in the text are worked out if needed */
            const Node *why = args->kid[1];
            Atom c = op1(l, n, O_NOT, FLAG, FLAG, condition(l, a0));
            Block *o = l->out;
            when(l, n, c);
            emit(l, n, I_DIVERT);
            write_plain(l, n, arena_fmt(l->ly->arena, "%s:%d: ", l->g->now->unit->file, n->line));
            Pieces p = {0};
            pieces_of(l, &p, why);
            for (int i = 0; i < p.n; i++)
                if (p.at[i].raw) write_text(l, n, p.at[i].raw);
                else write_value(l, n, p.at[i].a);
            emit(l, n, I_STOP)->slot = STOP_MISTAKE;
            l->out = o;
            l->dead = false;
            return true;
        }
        const char *t = k == 2
                            ? (const char *)(intptr_t)text_atom(
                                  l, a0, arena_text(l->ly->arena, str(args->kid[1]) + 1, strlen(str(args->kid[1])) - 2))
                                  .i
                            : arena_fmt(l->ly->arena, "'%s' is not true", show(l, a0));
        Atom c = condition(l, a0);
        act(l, n, I_CHECK, t, 1, c);
        return true;
    }
    bool best = (is_same(s, "min") || is_same(s, "max")) && a0 && a0->kind != N_FOR;
    if ((is_same(s, "sum") || is_same(s, "product") || best) && k == 1) {
        Total t = {.want = want, .product = s[0] == 'p', .best = !best ? O_COPY : s[1] == 'i' ? O_MIN : O_MAX};
        const Node *at = n;
        Node *loop = NULL;
        if (a0->kind == N_FOR) loop = (Node *)a0;
        else { /* sum(xs) */
            Node *x = node_new(l->ly, N_NAME, a0->line, a0->col, 1, node_str(l->ly, "each value", a0->line, a0->col)),
                 *none = node_new(l->ly, N_LIST, a0->line, a0->col, 0);
            Node *names = node_new(l->ly, N_LIST, a0->line, a0->col, 1, x),
                 *body = node_new(
                     l->ly, N_BLOCK, a0->line, a0->col, 1,
                     node_new(l->ly, N_LIST, a0->line, a0->col, 1, node_new(l->ly, N_EXPR, a0->line, a0->col, 1, x)));
            loop = node_new(
                l->ly, N_FOR, a0->line, a0->col, 3,
                node_new(l->ly, N_LIST, a0->line, a0->col, 1, node_new(l->ly, N_PAIR, a0->line, a0->col, 2, names, a0)),
                body, none);
        }
        t.body = loop->kid[1];
        Block *now = l->out;
        int before = now->n;
        Atom zero = whole(l, t.product);
        zero.type = INT;
        if (best) {
            Atom xs = array(l, a0);
            if (!is_num(xs.type->elem)) {
                l->via = l->g->base;
                *out = call(l, n, s, &xs, NULL, 1, want, true);
                return true;
            }
            zero = op2(l, n, O_LOAD, NULL, xs.type->elem, xs,
                       coerce(l, n, whole(l, 0), l->fn->proven ? &ly_type[T_I32] : INT));
        }
        Type *zt = zero.type;
        t.start = let(l, at, O_COPY, zt, zt, 1, zero);
        t.start->out->var = true;
        Counter *was = l->loop;
        nest(l, loop, 0, 0, add_up, &t, true);
        l->loop = was;
        if (t.other) { /* begin again, now that it is known what these are */
            l->out = now;
            now->n = before;
            if (++l->g->retries > MOST_RETRIES)
                AT(l, n, "there are too many sums inside sums here; giving one of them its own name will help");
            Atom xs = expr(l, a0, NULL);
            l->via = l->g->base;
            *out = call(l, n, s, &xs, NULL, 1, want, true);
            return true;
        }
        *out = of(t.start->out);
        return true;
    }
    for (int i = 0; i < 7; i++)
        if (is_same(s, maths[i]) && k == 1) {
            Atom a = expr(l, a0, want);
            if (!a.type) a = coerce(l, a0, a, want && is_float(want) ? want : REAL);
            if (is_int(a.type) && promotes(l)) a = coerce(l, a0, a, REAL);
            if (!is_float(a.type))
                AT(l, a0, "%s works on real numbers, f32 and f64, not on %s", s, type_text(l, a.type));
            *out = op1(l, n, math_op[i], a.type, a.type, a);
            return true;
        }
    if (is_same(s, "abs") && k == 1) {
        Atom a = settle(l, a0, expr(l, a0, want), want);
        if (!is_num(a.type) || (is_int(a.type) && !is_signed(a.type)))
            AT(l, a0, "I don't know how to use abs on %s", type_text(l, a.type));
        *out = op1(l, n, O_ABS, a.type, a.type, a);
        return true;
    }
    if (is_same(s, "pow") && k == 2) { /* x^y by name, so the two never differ */
        *out = expr(l, node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "^", n->line, n->col), a0, args->kid[1]), want);
        return true;
    }
    if (is_same(s, "div") && k == 2) { /* down to the whole number below, as % counts on */
        Type *const like = want && is_int(want) ? want : NULL;
        Atom a = expr(l, a0, like), b = expr(l, args->kid[1], like);
        Type *t = join(l, n, a, b, like);
        if (!is_int(t)) AT(l, n, "div is for whole numbers, and this is %s; write floor(%s / %s)", type_text(l, t), show(l, a0), show(l, args->kid[1]));
        a = coerce(l, a0, a, t);
        b = coerce(l, args->kid[1], b, t);
        if (b.kind == A_INT && !b.i) AT(l, n, "'%s' always divides by zero", show(l, n));
        *out = op2(l, n, O_DIV, t, t, a, b);
        return true;
    }
    if ((is_same(s, "min") || is_same(s, "max")) && k == 2) {
        Atom a = expr(l, a0, want), b = expr(l, args->kid[1], want);
        Type *t = join(l, n, a, b, want);
        if (!is_num(t)) AT(l, n, "I don't know how to use %s on %s", s, type_text(l, t));
        *out = op2(l, n,
                   s[1] == 'i' ? O_MIN : O_MAX,
                   t, t, coerce(l, a0, a, t), coerce(l, args->kid[1], b, t));
        return true;
    }
    if (is_same(s, "length") && k == 1) {
        Atom xs = array(l, a0);
        Type *t = want && want->kind == T_I32 ? want : l->fn->proven ? &ly_type[T_I32] : INT;
        *out = op1(l, n, O_SIZE, t, t, xs);
        return true;
    }
    if ((is_same(s, "first") || is_same(s, "last")) && k == 1) {
        Atom xs = array(l, a0),
             i = s[0] == 'f'
                     ? coerce(l, n, whole(l, 0), l->fn->proven ? &ly_type[T_I32] : INT)
                     : index_atom(l,
                                  node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, "last", n->line, n->col)),
                                  xs);
        *out = op2(l, n, O_LOAD, NULL, xs.type->elem, xs, i);
        return true;
    }
    if (is_same(s, "load") && k == 2) {
        Atom xs = array(l, a0);
        *out = op2(l, n, O_LOAD, NULL, xs.type->elem, xs, index_atom(l, args->kid[1], xs));
        return true;
    }
    if (is_same(s, "store") && k == 3) {
        Node *none = node_new(l->ly, N_LIST, n->line, n->col, 0),
             *t = node_new(l->ly, N_INDEX, n->line, n->col, 2, a0,
                           node_new(l->ly, N_LIST, n->line, n->col, 1, args->kid[1]));
        assign(l, node_new(l->ly, N_ASSIGN, n->line, n->col, 4, none, node_str(l->ly, "=", n->line, n->col), t,
                           args->kid[2]));
        return true;
    }
    if (free && layout_question(l, n, s, args, want, out)) return true;
    bool shorter = free && is_same(s, "shorten");
    if ((shorter || is_same(s, "add")) && k == 2 && is_var(a0))
        a0 = bare(a0); /* add(xs, 1) says enough, and add(var xs, 1) is welcome too */
    if ((shorter || is_same(s, "add")) && k == 2 && root_of(a0)->kind == N_NAME && find(l->env, str(root_of(a0))) &&
        find(l->env, str(root_of(a0)))->v) { /* anything else may be a function called add in a file that is used */
        Bind *b = find(l->env, str(root_of(a0)));
        if (a0->kind == N_NAME && !is_list(b->v->type)) return false;
        Block *now = l->out;
        int before = now->n;
        if (a0->kind != N_NAME) {
            Atom xs = expr(l, a0, NULL);
            l->out = now;
            now->n = before;
            if (!is_list(xs.type)) return false;
        }
        if (l->fn->proven) AT(l, n, "in proven code every list keeps its length, so it cannot get %s", shorter ? "shorter" : "longer");
        Where w;
        find_list(l, a0, &w);
        if (!shorter && !l->g->m->context->target->growing)
            AT(l, n, "a list cannot get longer in the context '%s', which has no memory to hand out while it runs (growing = false). Make it as long as it will "
                     "ever be, as in xs = fill(0, 100), and count how much of it is used",
               l->g->m->context->target->name);
        Type *t = shorter ? INT : w.type->elem;
        Atom one = coerce(l, args->kid[1], expr(l, args->kid[1], t), t);
        act(l, n, shorter ? I_SHORTEN : I_ADD, show(l, shorter ? n : a0), 2, of(w.v), one);
        Instr *x = l->out->at[l->out->n - 1];
        x->path = way(l, x, &w, 2);
        x->npath = w.n;
        return true;
    }
    if (free && is_same(s, "ntuple") && k == 2) {
        *out = ntuple(l, n, args);
        return true;
    }
    if (is_same(s, "fill") && k == 2) { /* fill(0, 100) is a list, and fill(0, [3, 4]) a grid */
        const Node *many = args->kid[1];
        Type *wanted = is_list(want) ? want->elem : want && in_base(l, want, "Grid") ? want->ftype[0]->elem : NULL;
        Atom v = expr(l, a0, wanted);
        v = wanted && !v.type ? coerce(l, a0, v, wanted) : settle(l, a0, v, NULL);
        Atom c = expr(l, many, NULL);
        if (is_list(c.type)) {
            Atom both[2] = {v, c};
            l->via = l->g->base;
            *out = call(l, n, "filledgrid", both, NULL, 2, want, true);
            return true;
        }
        if (c.kind == A_INT ? c.i < 0 || (l->fn->proven && (c.i < 1 || c.i > 1 << 20)) : l->fn->proven)
            AT(l, many,
               l->fn->proven ? "in proven code the length must be a plain number from 1 to 1048576"
                             : "a list cannot be shorter than 0");
        v = apart(l, n, v);
        Arena *was = l->ly->arena;
        l->ly->arena = l->g->keep;
        Type *t = type_array(l->ly, v.type);
        l->ly->arena = was;
        *out = op2(l, n, O_FILL, t, t, coerce(l, many, c, INT), v);
        return true;
    }
    return false;
}
static const Node *pattern(const Node *p, bool *var);
static const Node *result_node(const Def *d) {
    const Node *r = d->node->kid[2];
    return r->kind == N_NAMED ? r->kid[1] : r;
}
/* What is asked for settles what the values leave open: d: Dict[Text, Int] = empty() */
static void from_want(L *l, const Def *d, Type *want, TypeBind **env) {
    const Node *r = result_node(d);
    if (!want || r->kind == N_NONE || !open_type(l, r, *env)) return;
    const Node *q[256];
    if (r->kind == N_MAYBE) r = r->kid[0];
    if (r->kind == N_BINARY && parts(r, q, 0, 256) <= 256) r = q[0];
    if (can_fail(want)) want = want->ftype[0];
    TypeBind *more = *env;
    if (fits(l, r, want, &more) >= 0) *env = more;
}
static bool accepts_as(L *l, const Node *p, const Type *t) {
    Type *w = has_letter(l, p) ? NULL : resolve(l, p, false);
    return w && accepts(w, t);
}
/* What a call asks for in place i, if everyone of that name asks for the same. The values before it may settle unknown types: in
   put(d, "a", []), the list is what d has values of. Numbers find their own type. */
/* total([Circle(1), Box(2, 3)]) where total(xs: Array[Shape]): different things in one list, so it is a list of Shapes */
static TypeBind *mixed(L *l, const Def *d, const Node *a, const Node *p, TypeBind *env) {
    if (a->kind != N_ARRAY || a->kid[0]->n < 2 || p->kind != N_INDEX || p->kid[1]->n < 1 ||
        p->kid[1]->kid[0]->kind != N_NAME || !strchr(str(p->kid[1]->kid[0]), ' '))
        return env;
    bool differ = false;
    const Node *xs = a->kid[0], *first = xs->kid[0]->kind == N_CALL ? xs->kid[0]->kid[0] : xs->kid[0];
    for (int i = 1; i < xs->n && !differ; i++) {
        const Node *x = xs->kid[i]->kind == N_CALL ? xs->kid[i]->kid[0] : xs->kid[i];
        differ = x->kind != N_NAME || first->kind != N_NAME || !is_same(str(x), str(first));
    }
    const char *letter = str(p->kid[1]->kid[0]);
    for (int i = 0; differ && i < d->node->kid[3]->n; i++) {
        const Node *w = d->node->kid[3]->kid[i];
        if (w->kind != N_INDEX || w->kid[1]->n != 1 || !is_name(w->kid[1]->kid[0], letter)) continue;
        Concept *c = concept_of(l, w->kid[0]);
        return c ? bind_type(l->ly->arena, env, letter, any_of(l, c, a)) : env;
    }
    return env;
}
static Type *arg_wanted(L *l, const char *s, const Space *via, const Atom *v, int i, int n, const Node *a, Type *want) {
    if (a->kind == N_NUM || a->kind == N_TEXT || a->kind == N_LAMBDA || (a->kind == N_NAME && find(l->env, str(a))))
        return NULL;
    Type *t = NULL;
    const Space *home = via ? via : l->g->now;
    for (Def *d = defs_of(l->g, s); d; d = d->next) {
        if (!among(l->g, home, d) || d->nparam != n || d->node->kid[4]->kind == N_NONE) continue;
        bool var, fit = true;
        const Node *p = pattern(d->params->kid[i], &var);
        if (!p || p->kind == N_ARROW) return NULL;
        Space *here = enter(l->g, d->from);
        TypeBind *was = l->types, *env = d->types;
        for (int k = 0; k < n && fit; k++) {
            if (k == i) continue;
            bool other;
            const Node *q = pattern(d->params->kid[k], &other);
            if (q && v[k].type) fit = fits(l, q, v[k].type, &env) >= 0 || accepts_as(l, q, v[k].type);
        }
        if (fit) from_want(l, d, want, &env);
        for (int k = 0; k < n && fit; k++) { /* a bare 3 is an Int, if nothing says otherwise */
            bool other;
            const Node *q = k != i && !v[k].type && v[k].text ? pattern(d->params->kid[k], &other) : NULL;
            if (q && q->kind == N_NAME && unknown_letter(l, str(q)) && !lookup_type(env, str(q)))
                env = bind_type(l->ly->arena, env, str(q), natural(v[k]));
        }
        env = fit ? mixed(l, d, a, p, env) : env;
        l->types = env;
        Type *u = fit ? resolve(l, p, false) : NULL;
        l->types = was;
        enter(l->g, here);
        if (!fit) continue;
        if (u && a->kind == N_ARRAY && !is_list(u) && !(u->kind == T_STRUCT && field_of(u, "data") == 0))
            continue; /* a list was written */
        if (!u || (t && t != u)) return NULL;
        t = u;
    }
    return t && is_num(t) ? NULL : t;
}
static bool promises_name(L *l, const char *s) {
    for (Claim *k = l->g->claims; k; k = k->next) {
        const Node *b = k->opaque && k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
        for (int i = 0; b && i < b->n; i++)
            if (b->kid[i]->kind == N_DEFINE && b->kid[i]->kid[1]->kind == N_CALL &&
                is_name(b->kid[i]->kid[1]->kid[0], s))
                return true;
    }
    return false;
}
/* A built-in function such as sqrt knows numbers. For anything else it is an open function of the base library, so that
   a file can say `extend sqrt(z: Complex[T]) = ...`. The first value is worked out once and then goes by the way it was written. */
static bool yields(const char *s) {
    static const char *const f[] = {"sum", "product", "length", "first", "last", "eachindex"};
    for (int i = 0; i < 6; i++)
        if (is_same(f[i], s)) return true;
    return built_in(s);
}
/* sqrt and its like are instructions. But if a context has a better way for them, that goes first */
static bool replaced(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    bool any = false;
    for (const Def *d = defs_of(l->g, s); d; d = d->next) any |= d->replaces && d != l->self && d->nparam == args->n;
    for (int i = 0; i < args->n; i++) any &= args->kid[i]->kind != N_FOR && args->kid[i]->kind != N_NAMED;
    if (!any || l->fn->proven) return false;
    Block *now = l->out;
    const int before = now->n;
    Atom *v = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *v);
    for (int i = 0; i < args->n; i++) v[i] = expr(l, args->kid[i], NULL);
    l->via = l->g->base;
    *out = call(l, n, s, v, NULL, args->n, want, false);
    if (out->kind == A_VALUE || out->type) return true;
    l->out = now;
    now->n = before;
    return false;
}
static bool known_or_open(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    if (no_base(l->g)) return false; /* what the compiler can do by itself has its names from there */
    if (replaced(l, n, s, args, want, out)) return true;
    const Node *a0 = args->n ? args->kid[0] : NULL;
    if (!a0 || l->fn->proven || !yields(s) || a0->kind == N_NUM ||
        (a0->kind == N_FOR && !is_same(s, "min") && !is_same(s, "max")) || a0->kind == N_NAMED ||
        (a0->kind == N_ARRAY && ((!is_same(s, "min") && !is_same(s, "max")) || args->n > 1)))
        return builtin(l, n, s, args, want, out);
    Atom a = expr(l, a0, want && is_num(want) ? want : NULL);
    if (l->dead) return true;
    if (a.type == NOTHING) AT(l, a0, "'%s' gives no value to hand over", show(l, a0));
    Type *t = a.type;
    if (is_tuple(t) && args->n == 1 && (is_same(s, "length") || is_same(s, "first") || is_same(s, "last"))) {
        *out = is_same(s, "length") ? coerce(l, n, whole(l, t->nfield), INT) : get(l, n, a, s[0] == 'f' ? 0 : t->nfield - 1);
        return true;
    }
    bool list = is_list(t), best = is_same(s, "sum") || is_same(s, "product") || is_same(s, "min") || is_same(s, "max");
    if (t && !can_fail(t) &&
        (t->kind == T_STRUCT || is_text(t) || t->kind == T_CHOICE || (list && best && !is_num(t->elem)) ||
         (list && !best && !is_same(s, "length") && !is_same(s, "first") && !is_same(s, "last") &&
          !is_same(s, "eachindex")))) {
        const Space *home = meant(l, n, s);
        if (!home) return false;
        Atom *v = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *v);
        v[0] = a;
        const char **label = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *label);
        for (int i = 1; i < args->n; i++) {
            const Node *b = args->kid[i];
            if (b->kind == N_NAMED) {
                label[i] = b->kid[0]->text;
                b = b->kid[1];
            }
            v[i] = expr(l, b, NULL);
        }
        if (is_same(s, "pow") && args->n == 2 && home != l->g->now && (v[1].type ? is_int(v[1].type) : v[1].kind == A_INT)) { /* z^2: whole powers are products, for every type */
            *out = power(l, node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "^", n->line, n->col), a0, args->kid[1]), v[0], v[1], want);
            return true;
        }
        l->via = home;
        *out = call(l, n, s, v, label, args->n, want, true);
        return true;
    }
    if (a0->kind == N_NAME) return builtin(l, n, s, args, want, out);
    const char *as = show(l, a0);
    Bind *env = l->env;
    bind_atom(l, as, a);
    Node *all = node_new(l->ly, N_LIST, args->line, args->col, 1,
                         node_new(l->ly, N_NAME, a0->line, a0->col, 1, node_str(l->ly, as, a0->line, a0->col)));
    for (int i = 1; i < args->n; i++) node_add(l->ly, all, args->kid[i]);
    bool ok = builtin(l, n, s, all, want, out);
    l->env = env;
    return ok;
}
/* a call whose function is known by name and file: the values first, then which definition they fit */
/* A type handed to a function, as in read(Int, t). The function asks for it with Type[...]: read(as: Type[Int], from: Text) */
static bool type_value(L *l, const Node *a, Atom *out) {
    const Node *f = a->kind == N_INDEX ? a->kid[0] : a;
    if (f->kind != N_NAME && f->kind != N_FIELD) return false;
    if (f->kind == N_NAME) {
        const char *s = str(f);
        if (find(l->env, s) || find(l->g->now->consts, s) || find(l->g->now->script, s)) return false;
        TypeDef *d =
            f->n == 1 && !lookup_type(l->types, s) && !type_base(s) && !array_name(s) ? named_type(l, f) : NULL;
        if (!lookup_type(l->types, s) && !type_base(s) && !array_name(s) && !d) return false;
        if (is_same(s, "none") || (d && !d->nparam && d->node->kid[3]->kind == N_NONE))
            return false; /* a value already */
        if (a == f && ((d && d->nparam) || array_name(s))) return false;
    } else if ((f->kid[0]->kind != N_NAME && f->kid[0]->kind != N_FIELD) || find(l->env, str(root_of(f))) ||
               !named_type(l, f))
        return false;
    Type **arg = arena_get(l->g->keep, sizeof *arg);
    *arg = resolve(l, a, true);
    Type *t = make_struct(l, base_type(l, a, "Type"), arg, a);
    *out = of(let(l, a, O_MAKE, t, t, 0)->out);
    return true;
}
/* Is there a definition with that many values at all? If not, nothing has to be worked out to know that none fits. */
static bool takes_as_many(G *g, const Space *home, const char *s, int n) {
    if (is_operator(s)) return true;
    for (Def *d = defs_of(g, s); d; d = d->next)
        if (among(g, home ? home : g->now, d) && d->nparam == n) return true;
    return false;
}
static Atom call_with(L *l, const Node *n, const char *s, const Space *via, const Node *args, Type *want, bool must) {
    Atom *v = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *v);
    const char **label = arena_get(l->ly->arena, ((size_t)args->n + 1) * sizeof *label);
    for (int later = 0; later < 2; later++) /* empty ones last: f([], 3) */
        for (int i = 0; i < args->n; i++) {
            const Node *a = args->kid[i];
            if (a->kind == N_NAMED) {
                label[i] = a->kid[0]->text;
                a = a->kid[1];
            }
            bool var = is_var(a);
            if (is_empty(l, a) != later) continue;
            a = bare(a);
            int had = l->out->n, temps = l->temps;
            if (!type_value(l, a, &v[i])) v[i] = expr(l, a, arg_wanted(l, s, via, v, i, args->n, a, want));
            if (var && a->kind != N_NAME && root_of(a)->kind == N_NAME) {
                for (int q = had; q < l->out->n; q++)
                    if (l->out->at[q]->kind == I_LET) names_drop(&l->names, l->out->at[q]->out->name);
                l->out->n = had;
                l->temps = temps;
            } /* only its type was wanted; the place is worked out when the function is known */
            if (v[i].type == NOTHING) AT(l, a, "'%s' gives no value to hand over", show(l, a));
        }
    l->via = via;
    l->handed = args;
    return call(l, n, s, v, label, args->n, want, must);
}
static bool callable(const Type *t) { return t && (t->arrow || (t->kind == T_STRUCT && t->calls)); }
/* Several files have this name. First the definitions that are written down, where call() finds the best. If the compiler's own fits better, or
   nothing else fits, it is that. */
static bool among_all(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    Block *now = l->out;
    int before = now->n;
    if (++l->g->retries > MOST_RETRIES)
        AT(l, n,
           "'%s' is called inside itself too often for me to find out which definition each one means; giving a part "
           "of this its own name will help",
           s);
    l->ask = n;
    *out = call_with(l, n, s, l->g->every, args, want, false);
    l->ask = NULL;
    if (out->kind == A_VALUE || out->type) return true;
    l->out = now;
    now->n = before;
    return is_builtin(l->g, s) && known_or_open(l, n, s, args, want, out);
}
static Atom call_node(L *l, const Node *n, Type *want) {
    const Node *f = n->kid[0], *args = n->kid[1];
    Atom out;
    const char *s = NULL;
    const Space *via = NULL;
    l->g->line = n->line;
    if (f->kind == N_FIELD) {
        Type *t = f->kid[0]->kind == N_NAME ? type_base(str(f->kid[0])) : NULL;
        if (!t && f->kid[0]->kind == N_NAME && l->g->now->unit->base)
            t = lookup_type(l->types, str(f->kid[0])); /* T.bitxor(a, b) */
        if (t) return core_op(l, n, t, f->kid[1]->text, args);
        Space *from = f->kid[0]->kind == N_NAME && !find(l->env, str(f->kid[0])) ? place_of(l->g, f) : NULL;
        if (from) {
            s = f->kid[1]->text;
            if (library_named(l->g, str(f->kid[0])) == from)
                return library_call(l, n, library_with(l, n, str(f->kid[0]), s), s, want);
            TypeDef *d = named_type(l, f);
            if (d && !d->nparam && other_name(d) && args->n == 1) return convert(l, n, make_struct(l, d, NULL, n), args->kid[0]);
            if (d) return construct(l, n, d, d->nparam ? NULL : make_struct(l, d, NULL, n), args, want);
            if (from == l->g->base && is_builtin(l->g, s))
                return call_node(
                    l,
                    node_new(l->ly, N_CALL, n->line, n->col, 2,
                             node_new(l->ly, N_NAME, f->line, f->col, 2, node_str(l->ly, s, f->line, f->col),
                                      node_str(l->ly, "base", f->line, f->col)),
                             (Node *)args),
                    want);
            if (!defines(l->g, from, s, true))
                AT(l, f,
                   defines(l->g, from, s, false) ? "%s keeps '%s' to itself"
                                                 : "I can't find a public function in %s named '%s'",
                   from->unit->name, s);
            via = from;
            goto known;
        }
        Atom holder = expr(l, f->kid[0], NULL); /* unless what is there is a function: rule.test(x) */
        int at = field_of(holder.type, f->kid[1]->text);
        if (at >= 0 && callable(part_type(holder.type, at))) return call_value(l, n, get(l, f, holder, at), args, want);
        AT(l, f, "nothing is called through a dot, because types hold only data; write %s(%s%s)", f->kid[1]->text,
           show(l, f->kid[0]), args->n ? ", ..." : "");
    } else if (f->kind == N_NAME && f->n > 1) {
        s = str(f);
        Space *home = space_named(l->g, f->kid[1]->text);
        if (!home) AT(l, f, "I can't find a file '%s' here", f->kid[1]->text);
        TypeDef *d = type_in(home, s);
        if (d) {
            l->trusted = home->unit->std;
            return construct(l, n, d, d->nparam ? NULL : make_struct(l, d, NULL, n), args, want);
        }
        Space *was = enter(l->g, home);
        via = whose(l, f, s);
        enter(l->g, was);
        if (via && via->unit->base &&
            is_builtin(l->g, s)) { /* the compiler's own first, and what the library adds to it after that */
            if (known_or_open(l, n, s, args, want, &out)) return out;
            if (yields(s)) via = NULL;
        }
        if (via) goto known; /* what it means in the file the code comes from */
        static const char *const inner[] = {"write",  "writewords", "either", "leave", "trail",
                                            "divert", "stop",       "store",  "load"};
        for (int i = 0; i < 9; i++)
            if (is_same(s, inner[i]))
                AT(l, f, "code from %s uses '%s', which only the compiler may", home->unit->name, s);
        if (is_same(s, "print") && !home->unit->print && !home->unit->std)
            AT(l, f, "code from the package %s prints, but the package was approved only to compute", home->unit->name);
        if (known_or_open(l, n, s, args, want, &out)) return out;
        AT(l, f, "code from %s calls '%s', which that file does not know%s", home->unit->name, s, no_base(l->g) ? mean(l, s, false, true, false) : "");
    } else if (f->kind == N_NAME) {
        s = str(f);
        Bind *b = find(l->env, s);
        if (b && b->v && callable(b->v->type)) return call_value(l, n, of(b->v), args, want);
    } else if (f->kind == N_INDEX && named_type(l, f->kid[0]))
        return construct(l, n, named_type(l, f->kid[0]), resolve(l, f, true), args, want);
    else return call_value(l, n, expr(l, f, NULL), args, want);
    {
        Type *t = lookup_type(l->types, s);
        if (!t) t = type_base(s);
        if (t && args->n == 1 && args->kid[0]->kind != N_NAMED) return convert(l, n, t, args->kid[0]);
        if (t == &ly_none && !args->n) return of(let(l, n, O_MAKE, t, t, 0)->out);
        TypeDef *d = truly(l->g, typedef_of(l->g, s));
        if (d && !d->nparam && other_name(d) && args->n == 1) return convert(l, n, make_struct(l, d, NULL, n), args->kid[0]); /* Meters(3) */
        if (d) return construct(l, n, d, d->nparam ? NULL : make_struct(l, d, NULL, n), args, want);
    }
    if (!defined(l->g, s) && l->g->general) { /* a promised function that nothing here defines */
        Atom v[16], out2;
        int k = args->n;
        bool plain = k && k <= 16;
        for (int i = 0; i < k && plain; i++) plain = args->kid[i]->kind != N_NAMED && args->kid[i]->kind != N_FOR;
        Block *now = l->out;
        int before = now->n;
        bool named = plain && promises_name(l, s);
        if (named) {
            for (int i = 0; i < k; i++) v[i] = expr(l, args->kid[i], NULL);
            if (from_promise(l, n, s, v, k, &out2)) return out2;
            l->out = now;
            now->n = before;
        }
    }
    if (!defined(l->g, s) || (l->g->now->unit->base && yields(s))) {
        via = whose(l, f, s);
        if (via == l->g->every) {
            if (among_all(l, n, s, args, want, &out)) return out;
            goto known;
        }
        if (known_or_open(l, n, s, args, want, &out)) return out;
        if (via) goto known;
        AT(l, f, "I don't know a function named '%s'%s%s", s, args->n ? " that takes these values" : "",
           mean(l, s, false, true, true));
    }
known:;
    if (!takes_as_many(l->g, via, s, args->n) && known_or_open(l, n, s, args, want, &out)) return out;
    Block *now = l->out;
    int before = now->n;
    out = call_with(l, n, s, via, args, want, via != NULL);
    if (out.kind == A_VALUE || out.type) return out;
    l->out = now;
    now->n = before; /* none of ours fits: start again with the built-in one, so nothing is worked out twice */
    if (++l->g->retries > MOST_RETRIES)
        AT(l, n,
           "'%s' is called inside itself too often for me to find out which definition each one means; giving a part "
           "of this its own name will help",
           s);
    const Space *others = via ? NULL : elsewhere_named(l->g, s); /* this file has the name, but not for these values */
    if (others == l->g->every && among_all(l, n, s, args, want, &out)) return out;
    if (known_or_open(l, n, s, args, want, &out)) return out;
    if (others && others != l->g->every) {
        out = call_with(l, n, s, others, args, want, false);
        if (out.kind == A_VALUE || out.type) return out;
        l->out = now;
        now->n = before;
    }
    return call_with(l, n, s, via, args, want, true);
}
static const Node *pattern(const Node *p, bool *var) { /* the type a parameter asks for, or NULL */
    *var = false;
    if (p->kind != N_NAMED) return NULL;
    const Node *t = p->kid[1];
    if (t->kind == N_UNARY && is_same(t->kid[0]->text, "var")) {
        *var = true;
        t = t->kid[1];
    }
    return t;
}
static const char *param_name(L *l, const Node *p) {
    if (p->kind == N_NAMED) return p->kid[0]->text;
    if (p->kind != N_NAME) AT(l, p, "I need names here");
    return str(p);
}

static bool match(L *l, Def *d, const Atom *v, const char **label, int n, int *order, Type **type, int *score,
                  TypeBind **env) {
    if (d->nparam != n) return false;
    for (int i = 0; i < n; i++) order[i] = -1;
    for (int i = 0; i < n; i++) {
        int k = i;
        if (label && label[i])
            for (k = 0; k < n && !is_same(param_name(l, d->params->kid[k]), label[i]); k++) {}
        if (k == n || order[k] >= 0) return false;
        order[k] = i;
    }
    *env = d->types;
    for (int pass = 0; pass < 3; pass++)
        for (int k = 0; k < n;
             k++) { /* types such as Set[T] say most, then values for a plain T, and then bare numbers */
            Atom a = v[order[k]];
            bool var;
            const Node *p = pattern(d->params->kid[k], &var);
            bool plain = p && p->kind == N_NAME && unknown_letter(l, str(p));
            if (pass != (!a.type ? 2 : plain)) continue;
            if (!p) {
                type[k] = natural(a);
                score[k] = 0;
                continue;
            }
            if (never_made(l, p)) return false;
            Type *whole_type = has_letter(l, p) ? NULL : resolve(l, p, true);
            if (whole_type && whole_type->kind == T_CHOICE &&
                whole_type != a.type) { /* a Circle may be handed over as a Figure */
                if (a.type) {
                    if (!accepts(whole_type, a.type)) return false;
                } else {
                    bool any = false;
                    for (int j = 0; j < whole_type->nfield; j++) {
                        Type *w = whole_type->ftype[j];
                        any |= is_float(w) || (a.kind == A_INT && is_int(w) && int_fits(a.i, a.big, w));
                    }
                    if (!any) return false;
                }
                type[k] = whole_type;
                score[k] = 2;
                continue;
            }
            if (a.type) {
                type[k] = a.type;
                Type *known = plain ? lookup_type(*env, str(p)) : NULL;
                if (known && known != a.type &&
                    accepts(known, a.type)) { /* a Some[Int], for a T that is an Option[Int] */
                    type[k] = known;
                    score[k] = 1;
                    continue;
                }
                if (l->widen && !var) { /* an Int where a Real is asked for */
                    Type *const asked_for = plain ? known : whole_type;
                    if (asked_for && widens(l, a.type, asked_for)) {
                        type[k] = asked_for;
                        score[k] = is_float(a.type) == is_float(asked_for) ? 2 : 1;
                        continue;
                    }
                }
                if ((score[k] = fits(l, p, a.type, env)) < 0) return false;
                continue;
            }
            Type *t = p->kind == N_NAME && unknown_letter(l, str(p)) ? lookup_type(*env, str(p)) : resolve(l, p, false);
            if (!t) {
                if (p->kind != N_NAME || !unknown_letter(l, str(p))) return false;
                t = natural(a);
            }
            if (!(a.kind == A_INT ? is_float(t) || (is_int(t) && int_fits(a.i, a.big, t)) : is_float(t))) return false;
            type[k] = t;
            if ((score[k] = fits(l, p, t, env)) < 0) return false;
            if (score[k] == 3 && t == natural(a)) score[k] = 4; /* 2 is first of all an Int, and 2.0 a Real */
        }
    for (int k = 0; k < n; k++) { /* a Some[Int] goes in as the Option[Int] that is asked for */
        bool var;
        const Node *p = pattern(d->params->kid[k], &var);
        const TypeDef *part = p && p->kind == N_INDEX ? def_of(type[k]) : NULL;
        if (!part || !part->whole || named_type(l, p->kid[0]) != part->whole) continue;
        TypeBind *was = l->types;
        l->types = *env;
        type[k] = open_type(l, p, *env) ? NULL : resolve(l, p, true);
        l->types = was;
        if (!type[k]) return false;
    }
    return true;
}
static bool rounding(const Node *w) {
    return w->kind == N_FIELD && is_name(w->kid[0], "rounding") && is_same(w->kid[1]->text, "allowed");
}
static Concept *concept_of(L *, const Node *);
static void promised_only(L *, const Node *, const char *, const Atom *, int);
static int asks(L *, const Def *, TypeBind *, const char **missing);
static bool exact_word(const Node *w) {
    return w->kind == N_FIELD && is_name(w->kid[0], "arithmetic") && is_same(w->kid[1]->text, "exact");
}
static bool mentions(const Node *n, const char *s) {
    if (n->kind == N_NAME && is_same(str(n), s)) return true;
    for (int i = 0; i < n->n; i++)
        if (mentions(n->kid[i], s)) return true;
    return false;
}
/* The conditions a caller must meet. Proven callers prove them; everyone else checks them. */
static void requirements(L *l, const Node *where, const char *result, const char *who) {
    for (int i = 0; i < where->n; i++) {
        const Node *w = where->kid[i];
        if (w->kind == N_INDEX && concept_of(l, w->kid[0])) continue; /* settled when the definition was chosen */
        if (w->kind == N_BINARY && is_same(w->kid[0]->text, "and") && w->kid[1]->kind == N_INDEX &&
            w->kid[1]->kid[0]->kind == N_NAME && concept_of(l, w->kid[1]->kid[0]))
            AT(l, w, "write a comma between conditions, as in where Monoid[T, +], Monoid[T, *]");
        if (exact_word(w) || (result && mentions(w, result))) continue;
        if (w->kind == N_NAMED || (w->kind == N_INDEX && w->kid[0]->kind == N_NAME && !find(l->env, str(w->kid[0]))))
            AT(l, w, "I can't check this kind of condition yet: '%s'", show(l, w));
        const char *t = arena_fmt(l->ly->arena, "%s needs '%s'", who, show(l, w));
        Atom c = condition(l, w);
        act(l, w, I_CHECK, t, 1, c);
    }
}
/* While a general function is checked by itself, T is a type about which only the conditions are known. */
static bool made_of(const Type *t) {
    if (!t) return false;
    if (t->stands) return true;
    if (t->kind == T_ARRAY) return made_of(t->elem);
    for (int i = 0; i < t->narg; i++)
        if (made_of(t->arg[i])) return true;
    if (t->kind == T_CHOICE)
        for (int i = 0; i < t->nfield; i++)
            if (made_of(t->ftype[i])) return true;
    return false;
}
static bool from_promise(L *l, const Node *at, const char *s, const Atom *v, int n, Atom *out) {
    bool any = false;
    for (int i = 0; i < n; i++) any |= made_of(v[i].type);
    if (!any) return false;
    for (Claim *k = l->g->claims; k; k = k->next) {
        const Node *b = k->opaque && k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
        for (int i = 0; b && i < b->n; i++) {
            const Node *d = b->kid[i], *h = d->kind == N_DEFINE ? d->kid[1] : NULL;
            if (!h || (h->kind != N_BINARY && h->kind != N_CALL)) continue;
            const char *name = h->kid[0]->kind == N_NAME ? str(h->kid[0]) : h->kid[0]->text;
            for (int j = 0; j < k->c->n; j++)
                if (k->c->is_op[j] && is_same(k->c->param[j], name)) {
                    name = k->op[j];
                    break;
                }
            int np = h->kind == N_BINARY ? 2 : h->kid[1]->n;
            if (!is_same(name, s) || np != n) continue;
            TypeBind *types = l->types;
            Space *was = enter(l->g, k->c->from);
            l->types = as_bound(l, k->c, k->type);
            bool fit = true;
            Type *t[16];
            for (int j = 0; j < np && j < 16; j++) {
                const Node *p = h->kind == N_BINARY ? h->kid[j + 1] : h->kid[1]->kid[j];
                t[j] = p->kind == N_NAMED ? resolve(l, p->kid[1], true) : NULL;
                fit &= t[j] && (v[j].type ? accepts(t[j], v[j].type) : is_num(t[j]));
            }
            Type *r =
                d->kid[2]->kind == N_NONE || is_name(d->kid[2], "nothing") ? NOTHING : resolve(l, d->kid[2], true);
            l->types = types;
            enter(l->g, was);
            if (fit) {
                *out = r == NOTHING ? (Atom){.type = NOTHING} : made_up(l, at, r);
                return true;
            }
        }
    }
    return false;
}
_Noreturn static void not_promised(L *l, const Node *at, const char *s, const Atom *v, int n) {
    Buf b = {0};
    for (int i = 0; i < n; i++) {
        if (i) buf_fmt(&b, ", ");
        type_say(&b, natural(v[i]));
    }
    const char *got = arena_text(l->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    AT(l, at, "nothing in the 'where' of '%s' promises '%s' for (%s)", l->g->general->name,
       !is_same(s, "negative") ? s : "-", got);
}
static void from_given(L *l, const Node *at, const Def *d, const Atom *v, const int *order, int n, TypeBind **env) {
    for (int k = 0; k < n; k++) {
        bool var;
        const Node *p = pattern(d->params->kid[k], &var);
        if (p) learn(l, at, p, v[order[k]], env);
    }
}
/* How well do these values fit one of the compiler's own functions? 0: not at all, or else as in fits: 1 takes anything, 2 a list of anything, 3 an exact type */
static int compiler_fits(const char *s, const Atom *v, int n) {
    static const char *const list[] = {"sum", "product", "length", "first", "last", "eachindex", "add"},
                             *const whole[] = {"abs", "min", "max", "pow", "fill"}, *const real[] = {"sqrt", "sin",
                                                                                                       "cos",  "exp",
                                                                                                       "log",  "floor",
                                                                                                       "round"};
    const Type *t = n ? natural(v[0]) : NULL;
    for (size_t i = 0; i < sizeof list / sizeof *list; i++)
        if (is_same(s, list[i])) return t && (is_list(t) || is_text(t)) && n == (i == 6 ? 2 : 1) ? 2 : 0;
    for (size_t i = 0; i < sizeof whole / sizeof *whole; i++)
        if (is_same(s, whole[i])) return !t ? 0 : is_num(t) ? 3 * (n == (i ? 2 : 1)) : 2 * (is_list(t) && n == 1);
    for (size_t i = 0; i < sizeof real / sizeof *real; i++)
        if (is_same(s, real[i])) return 3 * (n == 1 && is_float(t));
    static const char *const of_types[] = {"sizeof", "alignof", "offsetof", "layout"};
    for (size_t i = 0; i < sizeof of_types / sizeof *of_types; i++)
        if (is_same(s, of_types[i])) return 0; /* these ask about a type, and here are values */
    return knows(s) && (n == (is_same(s, "before") || is_same(s, "same") ? 2 : 1) || is_same(s, "print"));
}
/* Is this type made by that file, or made of one that is? */
static bool made_by(const Type *t, const Space *home) {
    if (!t) return false;
    if (t->home == home) return true;
    if (t->kind == T_ARRAY) return made_by(t->elem, home);
    for (int i = 0; i < t->narg; i++)
        if (made_by(t->arg[i], home)) return true;
    return false;
}
static const char *called(const G *g, const Space *s) {
    return s == g->base || s->unit->std ? "base" : s == g->now ? "this file" : s->unit->name;
}
static Atom call(L *l, const Node *at, const char *s, Atom *v, const char **label, int n, Type *want, bool must) {
    Atom promise;
    const Space *home = l->via ? l->via : l->g->now;
    const Node *given = l->handed;
    const Def *only = l->only;
    l->via = NULL;
    l->handed = NULL;
    l->only = NULL;
    const bool ask = l->ask == at;
    if (ask) l->ask = NULL;
    bool op = is_operator(s);
    const char *missing = NULL;
    const Def *lacking = NULL;
    Def *best = NULL;
    int *top = NULL, *order = NULL;
    Type **types = NULL;
    TypeBind *env = NULL;
    bool tie = false;
    const Def *other = NULL, *fit_at[16];
    int nfit = 0, *o = NULL, *sc = NULL;
    Type **ty = NULL;
    size_t z = (size_t)n + 1;
    Arena *a = l->ly->arena;
    for (Def *d = defs_of(l->g, s); d; d = d->next) {
        if ((!op && !among(l->g, home, d)) || d->node->kid[4]->kind == N_NONE || (only && d != only)) continue;
        if (d->nparam != n || (d == l->self && d->replaces)) continue; /* in there, the name means what it replaces */
        if (!o) { /* room for one candidate, used again for the next if this one is not the best */
            o = arena_get(a, z * sizeof *o);
            sc = arena_get(a, z * sizeof *sc);
            ty = arena_get(a, z * sizeof *ty);
        }
        TypeBind *e;
        Space *here = enter(l->g, d->from);
        bool fit = match(l, d, v, label, n, o, ty, sc, &e);
        if (fit) from_given(l, at, d, v, o, n, &e);
        if (fit) from_want(l, d, want, &e);
        enter(l->g, here);
        if (!fit) continue;
        if ((sc[n] = asks(l, d, e, &missing)) < 0) {
            lacking = d;
            continue;
        }
        sc[n] += d->sure;
        if (nfit < 16) fit_at[nfit++] = d;
        bool up = !best, down = false;
        for (int i = 0; best && i < n; i++) {
            up |= sc[i] > top[i];
            down |= sc[i] < top[i];
        }
        if (best && !up && !down) { /* equally exact types: then the one that asks for more */
            up = sc[n] > top[n];
            down = sc[n] < top[n];
            if (!up && !down && d->home == best->home) { /* a context replaces what is open in the ones below it */
                const int mine = d->from->unit->context ? d->from->unit->level : 0,
                          its = best->from->unit->context ? best->from->unit->level : 0;
                up = mine > its;
                down = mine < its;
            }
        }
        if (!best || (up && !down)) {
            best = d;
            top = sc;
            order = o;
            types = ty;
            o = NULL;
            env = e;
            tie = false;
        } else if (up == down) {
            tie = true;
            other = d;
        }
    }
    if (best && ask && !tie) { /* files that know nothing of each other have this name */
        const Def *lost = NULL;
        bool exact = compiler_fits(s, v, n) > 0, better = exact, worse = false;
        for (int i = 0; i < n && exact; i++) {
            int own = i ? 1 : compiler_fits(s, v, n);
            better &= own >= top[i];
            worse |= own != top[i];
        }
        if (better && (worse || best->home->unit->std)) return (Atom){.kind = A_INT}; /* the compiler's own says more */
        for (int i = 0; i < nfit && !lost; i++)
            if (fit_at[i]->home != best->home) lost = fit_at[i];
        bool about = false;
        for (int i = 0; i < n; i++) about |= made_by(types[i], best->home);
        if (better || ((lost || exact) && best->home->unit->package &&
                       !about)) /* a package may not take over for types that are not its own */
            AT(l, at, "'%s' for these values is in both %s and %s; write %s.%s or %s.%s", s, called(l->g, best->home),
               lost ? called(l->g, lost->home) : "Lily's own library", called(l->g, best->home), s,
               lost ? called(l->g, lost->home) : "base", s);
    }
    for (int k = 0; best && !tie && k < n; k++) /* a Shape goes to the definition for Circle if it is one */
        if (can_be_several(v[k].type) && !(given && order && k < given->n && is_var(given->kid[k])) &&
            has_special(l, s, op ? best->home : home, n, k, v[k].type))
            return call_each(l, at, s, home, v, label, n, k, want);
    if (tie && best->home != other->home && !op)
        AT(l, at, "'%s' for these values is in both %s and %s, and neither says more; write %s.%s or %s.%s", s,
           called(l->g, best->home), called(l->g, other->home), called(l->g, best->home), s, called(l->g, other->home),
           s);
    if (tie)
        AT(l, at,
           "'%s' could mean the definition at %s:%d or the one at %s:%d, and they fit equally well; a more exact type "
           "in one of them will settle it",
           s, best->from->unit->file, best->node->line, other->from->unit->file, other->node->line);
    if (!best && l->g->general && !lacking) {
        if (from_promise(l, at, s, v, n, &promise)) return promise;
        bool any = false;
        for (int i = 0; i < n; i++) any |= v[i].type && v[i].type->stands;
        if (any && (op || must)) not_promised(l, at, s, v, n);
    }
    if (!best) {
        if (!must) return (Atom){.kind = A_INT};
        if (!l->widen && promotes(l)) { /* f(n) for an f(x: Real), and f(n, 0.5) for an f(a: T, b: T) */
            Type *most = NULL;
            int numbers = 0;
            bool all = true;
            Atom *w = arena_get(a, z * sizeof *w);
            for (int i = 0; i < n; i++) {
                w[i] = v[i];
                if (!v[i].type || !is_num(v[i].type) || (given && i < given->n && is_var(given->kid[i]))) continue;
                all &= !numbers++ || wider(most, v[i].type);
                if (all) most = numbers == 1 ? v[i].type : wider(most, v[i].type);
            }
            for (int way = 0; way < 2 && numbers; way++) {
                if (way && (!all || numbers < 2)) break;
                Block *now = l->out;
                const int before = now->n;
                for (int i = 0; i < n && way; i++)
                    if (v[i].type && is_num(v[i].type) && !(given && i < given->n && is_var(given->kid[i]))) w[i] = coerce(l, at, v[i], most);
                l->via = l->g->now == home ? NULL : home;
                l->handed = given;
                l->only = only;
                l->widen = true;
                Atom r = call(l, at, s, w, label, n, want, false);
                l->widen = false;
                if (r.kind == A_VALUE || r.type || l->dead) return r;
                l->out = now;
                now->n = before;
            }
        }
        for (int k = 0; k < n; k++)
            if (can_be_several(v[k].type) && !(given && k < given->n && is_var(given->kid[k])) &&
                (op || takes_as_many(l->g, home, s, n)) && defines_for_one(l, s, home, op, n, k, v[k].type))
                return call_each(l, at, s, home, v, label, n, k, want);
        if (!op) {
            Atom *w = arena_get(a, z * sizeof *w);
            if (as_lists(l, at, s, home, v, n, w)) {
                l->via = home;
                return call(l, at, s, w, label, n, want, true);
            }
        }
        if (lacking) AT(l, at, "'%s' needs %s, and nothing claims that", s, missing);
        promised_only(l, at, s, v, n);
        Buf b = {0};
        for (int i = 0; i < n; i++) {
            if (i) buf_fmt(&b, ", ");
            type_say(&b, natural(v[i]));
        }
        for (int i = 0; i < n; i++) sure(l, at, v[i]);
        const char *got = arena_text(a, b.data ? b.data : "", b.len);
        buf_free(&b);
        const Def *one = NULL;
        int many = 0;
        for (Def *d = defs_of(l->g, s); d; d = d->next)
            if ((op || among(l->g, home, d)) && d->node->kid[4]->kind != N_NONE) {
                one = d;
                many++;
            }
        if (no_base(l->g) && !many) AT(l, at, "this needs '%s', which is in the library base, and the context '%s' does not load that. For everyone there to have it, the context says: public use base", s, ly_target->name);
        AT(l, at, many == 1 ? "I know '%s', but not for (%s); line %d%s%s defines %s" : "I know '%s', but not for (%s)",
           s, got, many == 1 ? one->node->line : 0, many == 1 && one->from != l->g->now ? " of " : "",
           many == 1 && one->from != l->g->now ? one->from->unit->file : "",
           many == 1 ? show(l, one->node->kid[1]) : "");
    }
    {
        Space *here = enter(l->g, best->from);
        const Node *q = result_node(best);
        const char *open = q->kind == N_NONE || q->kind == N_ARROW ? NULL : open_type(l, q, env);
        const char *all = open ? show(l, q) : NULL;
        enter(l->g, here);
        if (open)
            AT(l, at,
               "%s gives %s, and nothing here tells me what %s is; say it where the result goes, as in x: %s = ...", s,
               all, open, all);
    }
    if (best->from == l->g->base && n == 1 && (is_same(s, "copy") || is_same(s, "frozen")))
        return clone(l, at, settle(l, at, v[0], NULL), s[0] == 'f'); /* without the detour through a call */
    Function *f = instance(l->g, best, types, env, at, l);
    Atom *arg = arena_get(a, z * sizeof *arg);
    int have = n;
    Where *to = NULL;
    for (int k = 0; k < n; k++) {
        const Value *p = f->param[k].v;
        if (!p->lent && !(p->var && l->fn->proven)) { /* lent: it gives the caller's own name another value */
            const Node *q = given && order[k] < given->n ? given->kid[order[k]] : NULL;
            if (q && q->kind == N_NAMED) q = q->kid[1];
            if (q && is_var(q) && !p->var)
                AT(l, q, core_thing(types[k]) ? "a list or a mutable type is shared, so %s can change '%s' without a 'var' here"
                                              : "%s leaves '%s' as it is, so you can drop the 'var'", s, p->name);
            arg[k] = coerce(l, at, q && is_var(q) && bare(q)->kind != N_NAME ? expr(l, bare(q), types[k]) : v[order[k]], types[k]);
            continue;
        }
        if (!given) AT(l, at, "%s changes '%s', so it has to be called by its name, with a var", s, p->name);
        const Node *q = given->kid[order[k]];
        if (q->kind == N_NAMED) q = q->kid[1];
        if (!is_var(q)) AT(l, q, "%s will give this another value; write var %s, so everyone can see it", s, show(l, q));
        q = bare(q);
        if (!to) to = arena_get(a, z * sizeof *to);
        if (root_of(q)->kind != N_NAME)
            AT(l, q, "%s changes '%s', so this must be a var, or a part of one", s, p->name);
        find_place(l, q, &to[k]);
        if (to[k].type != types[k])
            AT(l, q, "%s needs %s here, not %s", s, type_text(l, types[k]), type_text(l, to[k].type));
        for (int i = 0; i < to[k].nstep && !l->fn->proven; i++) /* the place is looked for twice, and a var could be another one by then */
            if (to[k].step[i].kind == A_VALUE && to[k].step[i].v->var)
                to[k].step[i] = of(let(l, at, O_COPY, to[k].step[i].type, to[k].step[i].type, 1, to[k].step[i])->out);
        arg[k] = of(to[k].v);
    }
    for (int k = 0; to && k < n; k++) /* f(var s, s): the second is what s was before */
        if (!f->param[k].v->var) arg[k] = apart(l, at, arg[k]);
    if (f->proven && !l->fn->proven &&
        best->node->kid[3]->n) { /* an ordinary caller checks what proven code relies on */
        Bind *was = l->env;
        Space *here = enter(l->g, best->from);
        for (int k = 0; k < n; k++) {
            const Node *p = best->params->kid[k];
            bool var;
            const Node *t = pattern(p, &var);
            bind_atom(l, param_name(l, p), arg[k]);
            if (t && t->kind == N_INDEX && t->kid[1]->n == 2 && t->kid[1]->kid[1]->kind == N_NAME) {
                bind_atom(l, str(t->kid[1]->kid[1]), op1(l, at, O_SIZE, &ly_type[T_I32], &ly_type[T_I32], arg[k]));
            }
        }
        requirements(l, best->node->kid[3], f->result, f->name);
        l->env = was;
        enter(l->g, here);
    }
    l->calls++;
    bool none = f->ret->kind == T_NOTHING;
    Instr *x = none ? emit(l, at, I_CALL) : let(l, at, O_CALL, NULL, f->ret, 0);
    x->op = O_CALL;
    x->callee = f;
    x->arg = arg;
    x->narg = n;
    for (int k = 0; to && k < n; k++)
        if (to[k].n) {
            if (!x->in) x->in = arena_get(a, z * sizeof *x->in);
            x->text = show(l, at);
            x->in[k].path = way(l, x, &to[k], have);
            x->in[k].npath = to[k].n;
            have = x->narg;
        }
    if (f->library) {
        for (int k = 0; to && k < n; k++)
            if (given && f->param[k].v->var && has_rules(f->param[k].v->type)) {
                const Node *q = given->kid[order[k]];
                check_rules(l, at, expr(l, bare(q->kind == N_NAMED ? q->kid[1] : q), NULL), "another library");
            }
        if (!none) check_rules(l, at, of(x->out), "another library");
    }
    if (none) return (Atom){.type = NOTHING};
    return l->trying && can_fail(f->ret) ? unwrap(l, at, of(x->out)) : of(x->out);
}
