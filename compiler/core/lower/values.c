/* A part of lower.c. Numbers take their type from what is around them; what a name stands for; and values that can be one thing or another. */

/* ---- numbers take their type from what is around them */
static Atom as_arrow(L *, const Node *, Atom, Type *);
/* Promotion. A number may become one of a wider kind where nothing else fits, and never the other way round: whole numbers become longer
   ones or real ones, f32 becomes f64. So a line that was refused gets a meaning, and no other line changes its own. The context says
   whether it is so. Proven code says every step itself. */
static bool promotes(const L *l) { return ly_target->promotion && !(l->fn && l->fn->proven); }
static Type *wider(Type *a, Type *b) { /* the one of them that holds both, or NULL */
    if (!a || !b || !is_num(a) || !is_num(b)) return NULL;
    if (a == b) return a;
    if (is_float(a) != is_float(b)) return is_float(a) ? a : b;
    Type *const big = type_bits(a) >= type_bits(b) ? a : b, *const small = big == a ? b : a;
    if (is_float(a) || is_signed(a) == is_signed(b)) return big;
    return is_signed(big) && type_bits(big) > type_bits(small) ? big : NULL; /* i64 and u64: neither holds the other */
}
static bool widens(const L *l, Type *from, Type *to) { return from != to && promotes(l) && wider(from, to) == to; }
static Atom coerce(L *l, const Node *at, Atom a, Type *t) {
    if (a.type == t) return a;
    if (widens(l, a.type, t)) return op1(l, at, O_FROM, t, t, a);
    if (t->arrow) return as_arrow(l, at, a, t);
    if (t->kind == T_CHOICE) return either(l, at, a, t);
    sure(l, at, a);
    if (a.type)
        AT(l, at, "'%s' is %s, but %s is needed here%s", show(l, at), type_text(l, a.type), type_text(l, t),
           is_num(a.type) && is_int(t) && at->kind == N_BINARY && is_same(at->kid[0]->text, "/")
               ? arena_fmt(l->ly->arena, "; how many times it goes in, as a whole number, is div(%s, %s)", show(l, at->kid[1]), show(l, at->kid[2]))
           : is_num(a.type) && is_num(t) ? "; convert it yourself, so everyone can see it" : "");
    if (a.kind == A_INT ? is_float(t) || (is_int(t) && int_fits(a.i, a.big, t)) : is_float(t)) {
        a.type = t;
        return a;
    }
    if (is_int(t) && a.kind == A_INT) AT(l, at, "%s does not fit in %s", a.text, type_said(t));
    AT(l, at,
       is_int(t) ? "%s is not a whole number, and this place needs %s; to go on with real numbers, write Real(...) "
                   "around the whole one"
                 : "%s is a number, and this place needs %s",
       a.text, type_text(l, t));
}
static Type *natural(Atom a) {
    return a.type ? a.type : a.kind == A_FLOAT ? REAL : a.big ? &ly_type[T_U64] : INT;
}
static Atom settle(L *l, const Node *at, Atom a, Type *want) {
    return a.type ? a
                  : coerce(l, at, a, want && is_num(want) && !(a.kind == A_FLOAT && is_int(want)) ? want : natural(a));
}
static Type *join(L *l, const Node *at, Atom a, Atom b, Type *want) {
    sure(l, at, a);
    sure(l, at, b);
    if (promotes(l)) {
        if (a.type && b.type && wider(a.type, b.type)) return wider(a.type, b.type);
        if ((a.type && is_int(a.type) && !b.type && b.kind == A_FLOAT) || (b.type && is_int(b.type) && !a.type && a.kind == A_FLOAT)) return want && is_float(want) ? want : REAL;
    }
    if (a.type && b.type && a.type != b.type) {
        const Node *less = at->kind == N_BINARY && is_num(a.type) && is_num(b.type)
                               ? is_float(a.type) && is_int(b.type)   ? at->kid[2]
                                 : is_float(b.type) && is_int(a.type) ? at->kid[1]
                                                                      : NULL
                               : NULL;
        if (less)
            AT(l, at, "'%s' mixes %s and %s; write %s(%s)", show(l, at), type_text(l, a.type), type_text(l, b.type),
               type_text(l, is_float(a.type) ? a.type : b.type), show(l, less));
        AT(l, at, "'%s' mixes %s and %s; convert one of them, so everyone can see it", show(l, at),
           type_text(l, a.type), type_text(l, b.type));
    }
    if (a.type || b.type) return a.type ? a.type : b.type;
    return want && (is_float(want) || (is_int(want) && a.kind == A_INT && b.kind == A_INT)) ? want
           : a.kind == A_FLOAT || b.kind == A_FLOAT                                         ? REAL
                                                                                            : INT;
}
static bool asks_try(const L *, const Node *);
static Atom condition(L *l, const Node *n) {
    if (asks_try(l, n))
        AT(l, n,
           "'%s' gives a name to what it finds, and that works right after if or while, and after an 'and' there; "
           "anywhere else nobody could be sure that there is a value",
           show(l, n));
    Atom a = expr(l, n, FLAG);
    sure(l, n, a);
    if (a.type == NOTHING && n->kind == N_UNARY)
        AT(l, n, "'%s' gives neither a value nor a yes or no; to deal with a failure, write %s catch ...",
           show(l, n->kid[1]), show(l, n->kid[1]));
    if (a.type != FLAG) AT(l, n, "I need a yes or a no here, and '%s' is neither", show(l, n));
    return a;
}
static Atom number(L *l, const Node *n) {
    const char *s = str(n);
    char *t = arena_get(l->ly->arena, strlen(s) + 1), *o = t;
    for (const char *c = s; *c; c++)
        if (*c != '_') *o++ = *c;
    bool hex = t[0] == '0' && t[1] == 'x', bin = t[0] == '0' && t[1] == 'b';
    if (!hex && !bin && strpbrk(t, ".eE")) {
        double f = strtod(t, NULL);
        if (!isfinite(f)) AT(l, n, "%s is larger than I can hold", s);
        return (Atom){.kind = A_FLOAT, .f = f, .text = s};
    }
    uint64_t v = 0;
    int base = hex ? 16 : bin ? 2 : 10;
    for (const char *c = t + (hex || bin ? 2 : 0); *c; c++) {
        int d = *c <= '9' ? *c - '0' : (*c | 32) - 'a' + 10;
        if (v > (UINT64_MAX - (unsigned)d) / (unsigned)base)
            AT(l, n, "%s is larger than any whole number I have; the largest kind is u64", s);
        v = v * (unsigned)base + (unsigned)d;
    }
    return (Atom){.kind = A_INT, .i = (int64_t)v, .big = v > INT64_MAX, .f = (double)v, .text = s};
}

/* ---- names */
static bool from_conditions(L *, const char *, const char *op, Atom *);
static const Space *whose(L *, const Node *, const char *);
static Atom clone(L *, const Node *, Atom);
static Atom apart(L *, const Node *, Atom);
static const Node *pattern(const Node *p, bool *var);
static Instr *new_list(L *, const Node *, Type *);
static Atom placed(L *, const Node *, Atom, const Node *);
static bool from_promise(L *, const Node *, const char *, const Atom *, int, Atom *);
static TypeBind *as_bound(L *, const Concept *, Type *const *);
static Atom known_value(L *, const Node *, Bind *, Space *home);
static bool is_var(const Node *);
static const Node *bare(const Node *);
static bool yields(const char *s);
static bool built_in(const char *s) {
    static const char *const f[] = {"sqrt",  "sin", "cos", "exp", "log", "floor",
                                    "round", "abs", "min", "max", "pow", "length"};
    for (int i = 0; i < 12; i++)
        if (is_same(f[i], s)) return true;
    return false;
}
static Atom function_value(L *, const Node *, const char *, const Space *home);
static Atom call_value(L *, const Node *, Atom, const Node *args, Type *want);
static void assign(L *, const Node *);
enum { PLACES = 32 };
typedef struct {
    Value *v;
    Type *type;
    int path[PLACES], n;
    Atom step[PLACES];
    int nstep;
} Where; /* path: as in Core, but -k is step k - 1 */
static void find_place(L *, const Node *, Where *);
static int *way(L *, Instr *, const Where *, int have);
static bool mentions(const Node *n, const char *s);
static const Node *root_of(const Node *n) {
    while (n->kind == N_FIELD || n->kind == N_INDEX) n = n->kid[0];
    return n;
}
static bool known_or_open(L *, const Node *, const char *, const Node *args, Type *want, Atom *out);
static Atom call(L *, const Node *at, const char *name, Atom *arg, const char **label, int n, Type *want, bool must);
static const char *param_name(L *, const Node *);
static Node *at_type(G *g, const Node *at, const char *s) {
    Ly *ly = g->ly;
    Arena *was = ly->arena;
    ly->arena = g->keep;
    Node *none = node_new(ly, N_LIST, at->line, at->col, 0),
         *n = node_new(ly, N_TYPE, at->line, at->col, 4, none,
                       node_new(ly, N_NAME, at->line, at->col, 1, node_str(ly, s, at->line, at->col)), none, NULL);
    ly->arena = was;
    return n;
}
static Space *space_named(G *g, const char *s) {
    for (int i = 0; i < g->nspace; i++)
        if (is_same(g->space[i].unit->name, s)) return &g->space[i];
    return NULL;
}
static Atom name(L *l, const Node *n) {
    if (n->n > 1) { /* from a quote: it means what it meant there */
        Space *home = space_named(l->g, n->kid[1]->text);
        if (!home) AT(l, n, "I can't find a file '%s' here", n->kid[1]->text);
        Space *was = enter(l->g, home);
        Bind *env = l->env;
        l->env = NULL;
        Atom a = name(l, node_new(l->ly, N_NAME, n->line, n->col, 1, n->kid[0]));
        l->env = env;
        enter(l->g, was);
        return a;
    }
    const char *s = str(n);
    l->g->line = n->line;
    if (is_same(s, "true") || is_same(s, "false")) return truth(s[0] == 't');
    Bind *b = find(l->env, s);
    if (b) return b->v ? of(b->v) : b->lit;
    const Type *number = lookup_type(l->types, s);
    if (number && number->counts) return coerce(l, n, whole(l, number->count), INT); /* N, where a parameter is an NTuple[N, T] */
    Atom gave;
    if ((l->law || l->where) && from_conditions(l, s, NULL, &gave)) return gave;
    if (library_named(l->g, s)) AT(l, n, "'%s' is a library; call one of its functions, as in %s.name(...)", s, s);
    if ((b = find(l->g->now->consts, s))) return known_value(l, n, b, l->g->now);
    if ((b = find(l->g->now->script, s)) && !b->fixed && b->expr) return known_value(l, n, b, l->g->now);
    if (b) AT(l, n, "'%s' belongs to the script, not to this function; hand it over as a value", s);
    if (is_same(s, "pi")) return (Atom){.kind = A_FLOAT, .f = 3.14159265358979323846, .text = "3.141592653589793"};
    if (is_same(s, "none")) return of(let(l, n, O_MAKE, &ly_none, &ly_none, 0)->out);
    Bind *k2 = NULL;
    Space *from = NULL;
    for (int i = 0; i < l->g->now->unit->nuse; i++) {
        Bind *c = find(l->g->now->use[i]->consts, s);
        if (!c || !c->shared) continue;
        if (k2)
            AT(l, n, "'%s' is in both %s and %s; write %s.%s or %s.%s", s, from->unit->name,
               l->g->now->use[i]->unit->name, from->unit->name, s, l->g->now->use[i]->unit->name, s);
        k2 = c;
        from = l->g->now->use[i];
    }
    if (k2) return known_value(l, n, k2, from);
    if (used(l->g, n)) AT(l, n, "'%s' is a package; write %s.name for something in it", s, s);
    l->g->line = n->line;
    TypeDef *t = typedef_of(l->g, s);
    if (t && !t->nparam) {
        Type *k = make_struct(l, t, NULL, n);
        if (k->kind == T_STRUCT && !k->nfield) return of(let(l, n, O_MAKE, k, k, 0)->out);
        AT(l, n, k->kind == T_STRUCT ? "'%s' needs its parts, as in %s(...)" : "'%s' is a choice, so say which one%.0s",
           s, s);
    }
    const Space *home = whose(l, n, s);
    if (home == l->g->every) /* without values there is nothing to decide by */
        AT(l, n, "several files here have a function '%s'; to hand one over, say which, as in base.%s", s, s);
    const bool ours = built_in(s) || is_same(s, "same") || is_same(s, "before") || is_same(s, "hash"); /* the compiler knows these for every type */
    if (home && !(home == l->g->base && ours) && defines(l->g, home, s, false))
        return function_value(l, n, s, home);
    if (ours) return function_value(l, n, s, NULL);
    AT(l, n, "I don't know '%s' here%s", s, mean(l, s, true, true, true));
}
static void bind(L *l, const char *s, Value *v, bool fixed) {
    Bind *b = arena_get(l->ly->arena, sizeof *b);
    b->next = l->env;
    b->name = s;
    b->v = v;
    b->fixed = fixed;
    l->env = b;
}
static void bind_atom(L *l, const char *s, Atom a) {
    if (a.kind == A_VALUE) {
        bind(l, s, a.v, true);
        return;
    }
    bind(l, s, NULL, true);
    l->env->lit = a;
}
static void rename_value(L *l, Value *v, const char *s) { /* the temporary name becomes free again */
    names_drop(&l->names, v->name);
    if (v->name == l->newest) l->temps--;
    l->newest = NULL;
    v->name = unique(l->ly->arena, &l->names, s);
}
/* Is the list `s` given a new value, or made longer, anywhere in this function? */
static bool resized(L *l, const Node *n, const char *s, int deep) {
    if (!n) return false;
    if (n->kind == N_ASSIGN && is_name(n->kid[2], s)) return true;
    const char *f = n->kind != N_CALL            ? NULL
                    : n->kid[0]->kind == N_NAME  ? str(n->kid[0])
                    : n->kid[0]->kind == N_FIELD ? n->kid[0]->kid[1]->text
                                                 : NULL; /* add or base.add */
    if (f)
        for (int i = 0; i < n->kid[1]->n; i++) {
            const Node *a = n->kid[1]->kid[i];
            if (!is_name(bare(a->kind == N_NAMED ? a->kid[1] : a), s)) continue;
            if (!i && (is_same(f, "add") || is_same(f, "shorten"))) return true;
            for (Def *d = defs_of(l->g, f); d && deep < 6; d = d->next)
                for (int k = 0; k < d->nparam; k++) {
                    bool var;
                    pattern(d->params->kid[k], &var);
                    if (var && resized(l, d->node->kid[4], d->params->kid[k]->kid[0]->text, deep + 1)) return true;
                }
        }
    for (int i = 0; i < n->n; i++)
        if (resized(l, n->kid[i], s, deep)) return true;
    return false;
}
/* Give a value a name. If the line just written made it, that line takes the name. */
static void define(L *l, const Node *at, const char *s, Atom a, bool var) {
    if (a.type->kind == T_NOTHING) AT(l, at, "'%s' has no value to be given", s);
    if (is_text(a.type) &&
        (var || a.kind == A_TEXT ||
         a.v->var)) { /* text is never shared with something that can change, so nobody has to say copy */
        if (!var && a.kind == A_TEXT) {
            bind_atom(l, s, a);
            return;
        }
        const Instr *made = l->out->n ? l->out->at[l->out->n - 1] : NULL;
        if (var && a.kind == A_VALUE && made && made->out == a.v && made->op == O_ROOM &&
            a.v->name == l->newest) { /* var t: Text = room(), in Core */
            rename_value(l, a.v, s);
            bind(l, s, a.v, false);
            return;
        }
        if (var) {
            Value *v = new_list(l, at, a.type)->out;
            set(l, at, v, a);
            rename_value(l, v, s);
            bind(l, s, v, false);
            return;
        }
        a = clone(l, at, a);
    }
    if (a.type->kind == T_ARRAY && var && !(a.v->grows && a.v->name[0] == '_' && a.v->name[1] <= '9') &&
        (l->fn->proven
             ? false
             : core_holds(a.type->elem) ||
                   resized(l, l->whole, s, 0))) { /* it will get longer or be replaced, so it needs memory of its own */
        Value *v = new_list(l, at, a.type)->out;
        set(l, at, v, a);
        rename_value(l, v, s);
        bind(l, s, v, false);
        return;
    }
    Instr *last = l->out->n ? l->out->at[l->out->n - 1] : NULL;
    if (a.type->kind == T_ARRAY && var && last && last->out == a.v &&
        (last->op == O_GET || last->op == O_LOAD || last->op == O_DATA)) {
        a = clone(l, at, a);
        last = l->out->at[l->out->n - 1];
    }
    if (a.kind == A_VALUE && last && last->kind == I_LET && last->out == a.v && a.v->name == l->newest && !a.v->var) {
        rename_value(l, a.v, strchr(s, ' ') ? "value" : s);
        a.v->var = var;
        bind(l, s, a.v, false);
        return;
    }
    if (a.type->kind == T_ARRAY && a.v->grows && a.v->name[0] == '_' && a.v->name[1] <= '9') {
        rename_value(l, a.v, s);
        bind(l, s, a.v, !var);
        return;
    }
    if (a.type->kind == T_ARRAY && !a.v->var && !var) {
        bind(l, s, a.v, true);
        return;
    } /* neither can change, so this is only a second name */
    if (a.type->kind == T_ARRAY)
        AT(l, at, "a list that can change has one owner, so '%s' cannot share it; write copy(%s)", s,
           show(l, at)[0] == '(' ? "..." : a.v->name);
    Instr *x = let(l, at, O_COPY, a.type, a.type, 1, a);
    rename_value(l, x->out, strchr(s, ' ') ? "value" : s);
    x->out->var = var;
    bind(l, s, x->out, false);
}

/* ---- values that can be one thing or another */
static void sure(L *l, const Node *at, Atom a) { /* a result that may have failed cannot be used as if it had not */
    if (!can_fail(a.type)) return;
    Buf b = {0};
    for (int i = 1; i < a.type->nfield; i++) {
        if (i > 1) buf_fmt(&b, " or ");
        type_say(&b, a.type->ftype[i]);
    }
    const char *s = arena_text(l->ly->arena, b.data, b.len);
    buf_free(&b);
    AT(l, at, "'%s' can fail with %s; write 'try' to pass that on, or 'catch' to deal with it here", show(l, at), s);
}
static Atom made_up(L *l, const Node *at, Type *t) {
    Instr *x = emit(l, at, I_LET);
    x->op = O_MADE_UP;
    x->type = t;
    x->out = temp(l, t, false);
    return of(x->out);
}
static Instr *new_list(L *l, const Node *at, Type *t);
static Value *holder(L *l, Type *t) {
    Value *v = temp(l, t, true);
    v->grows = t->kind == T_ARRAY;
    return v;
} /* a var that is set later */
static Atom later(L *l, const Node *at, Type *t) {
    if (t->kind == T_ARRAY) return of(new_list(l, at, t)->out);
    Instr *x = emit(l, at, I_LET);
    x->op = O_LATER;
    x->type = t;
    x->out = temp(l, t, true);
    return of(x->out);
}
static Instr *match_on(L *l, const Node *at, Atom a) {
    if (a.kind == A_VALUE && a.v->var) a = of(let(l, at, O_COPY, a.type, a.type, 1, a)->out);
    Instr *x = emit(l, at, I_MATCH);
    size_t n = (size_t)a.type->nfield;
    x->arg = arena_get(l->ly->arena, sizeof(Atom));
    x->arg[0] = a;
    x->narg = 1;
    x->arm = arena_get(l->ly->arena, n * sizeof(Block *));
    x->bind = arena_get(l->ly->arena, n * sizeof(Value *));
    x->narm = (int)n;
    return x;
}
static Atom arm_begin(L *l, Instr *x, int i) { /* the value as it is known to be in arm i */
    Type *t = x->arg[0].type->ftype[i];
    l->out = x->arm[i] = new_block(l);
    l->dead = false;
    if (t->kind == T_NOTHING) return (Atom){.type = NOTHING};
    x->bind[i] = temp(l, t, false);
    return of(x->bind[i]);
}
static Atom clone(L *l, const Node *at, Atom a) {
    return core_holds(a.type) ? op1(l, at, O_CLONE, a.type, a.type, a) : a;
}
static Atom apart(L *l, const Node *at, Atom a) {
    return a.kind == A_VALUE && a.v->var && core_holds(a.type) ? clone(l, at, a) : a;
} /* a list in something bigger is nobody's to change */
static Atom either(L *l, const Node *at, Atom a, Type *t) { /* puts a into the choice t, which accepts it */
    if (l->fn->proven) AT(l, at, "proven code can't hold values that are one thing or another yet");
    if (a.type == t) return a;
    for (int i = 0; i < t->nfield; i++)
        if (a.type
                ? t->ftype[i] == a.type
                : is_num(t->ftype[i]) && (a.kind == A_INT ? is_float(t->ftype[i]) || int_fits(a.i, a.big, t->ftype[i])
                                                          : is_float(t->ftype[i]))) {
            if (!a.type) a = of(let(l, at, O_COPY, t->ftype[i], t->ftype[i], 1, coerce(l, at, a, t->ftype[i]))->out);
            if (a.type != NOTHING) a = apart(l, at, a);
            Instr *x = let(l, at, O_EITHER, t, t, 0);
            if (a.type != NOTHING) {
                x->arg[0] = a;
                x->narg = 1;
            }
            x->slot = i;
            return of(x->out);
        }
    for (int i = 0; i < t->nfield; i++)
        if (a.type && t->ftype[i]->kind == T_CHOICE && accepts(t->ftype[i], a.type))
            return either(l, at, coerce(l, at, a, t->ftype[i]), t);
    if (!a.type || !accepts(t, a.type))
        AT(l, at, "'%s' is %s, but %s is needed here", show(l, at), a.type ? type_text(l, a.type) : "a number",
           type_text(l, t));
    Atom r = later(l, at, t);
    Instr *x = match_on(l, at, a);
    Block *o = l->out;
    for (int i = 0; i < x->narm; i++) {
        Atom v = arm_begin(l, x, i);
        set(l, at, r.v, either(l, at, v, t));
    }
    l->out = o;
    l->dead = false;
    return r;
}
