/* A part of lower.c. What depends on the machine, and is put in once the machine is known.

   What was read of a program is the same for every machine, so it can only ask: context.system, sizeof(T). Here, where
   the machine is known, each of these becomes a plain value. And an `if` that asks only such things is decided: the branch for other
   machines is never made, so it may call what does not exist here. The names come from the file of the machine and not from this one. */

static Atom text_atom(L *, const Node *, const char *raw);
static void names_here(L *, const Node *);

static bool asks_context(const L *l, const Node *n) {
    (void)l;
    return n->kind == N_FIELD && is_name(n->kid[0], "context"); /* one of Lily's own words, so nobody else can have this name */
}
/* a name that the context has defined as any module would: worked out, or a function */
static bool elsewhere_said(L *l, const Node *n) { return !target_fact(l->g->m->context->target, n->kid[1]->text) && place_of(l->g, n); }
/* Something here needs what the context may have left open. */
static void need(L *l, const Node *at, const char *what) {
    const Target *t = l->g->m->context->target;
    const char *kind = target_lacks(t, what);
    if (kind) AT(l, at, "this needs to know what %s is in the context '%s', and neither it nor what it stands on says so yet. A line in it can: %s%s = ...", what, t->name, kind, what);
}
static const Fact *fact_of(L *l, const Node *n) {
    const char *s = n->kid[1]->text;
    const Target *t = l->g->m->context->target;
    const Fact *f = target_fact(t, s);
    if (f && f->kind != FACT_TYPE) return f;
    if (f) AT(l, n, "context.%s is a type, and here a value is needed; sizeof(context.%s) is how many bytes it has", s, s);
    need(l, n, s);
    Buf b = {0};
    for (int i = 0; i < t->nfact; i++)
        if (t->fact[i].kind != FACT_TYPE) buf_fmt(&b, "%s%s", b.len ? ", " : "", t->fact[i].name);
    const char *all = arena_text(l->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    AT(l, n,
       "the context '%s' has nothing public named '%s'. It has: %s. Its file can define more, and "
       "asking context.name first keeps this to the contexts that have it",
       t->name, s, all);
}
static Atom fact_atom(L *l, const Node *n) {
    const Fact *f = fact_of(l, n);
    return f->kind == FACT_TEXT ? text_atom(l, n, f->text) : f->kind == FACT_YESNO ? truth(f->number) : whole(l, f->number);
}

/* What a condition comes to, as far as the machine alone decides it */
typedef struct {
    enum { NOT_YET, A_NUMBER, A_WORD, A_YESNO } is;
    long long i;
    const char *s;
} Outcome;
static Outcome yes_or_no(bool b) { return (Outcome){.is = A_YESNO, .i = b}; }
static Outcome settled(L *l, const Node *n, bool *asked, int deep);
static Outcome settled_call(L *l, const Node *n, bool *asked, int deep) { /* sizeof(T), or iswindows(), which says = context.system == "windows" */
    const Node *f = n->kid[0], *args = n->kid[1];
    if (f->kind != N_NAME || find(l->env, str(f))) return (Outcome){0};
    const Def *one = NULL;
    for (const Def *d = defs_of(l->g, str(f)); d; d = d->next) {
        if (d->home != l->g->now && !(d->shared && sees(l->g->now, d->home))) continue;
        if (one) return (Outcome){0};
        one = d;
    }
    if (is_name(f, "sizeof") && !one && args->n == 1) {
        if (!l->fn) { /* a `where`, asked before any type of a program has been made, so only numbers have a size yet */
            const Node *a = args->kid[0];
            const Type *t = a->kind == N_NAME ? type_base(str(a)) : a->kind == N_FIELD && is_name(a->kid[0], "context") ? resolve(l, a, false) : NULL;
            if (!t || t->kind > T_BOOL) return (Outcome){0};
            *asked = true;
            return (Outcome){.is = A_NUMBER, .i = type_bytes(t)};
        }
        Atom a = expr(l, n, NULL);
        *asked = true;
        return a.kind == A_INT ? (Outcome){.is = A_NUMBER, .i = a.i} : (Outcome){0};
    }
    if (!one || args->n || one->nparam || one->outer || !one->node->kid[4] || one->node->kid[3]->n || deep > 8) return (Outcome){0};
    const NodeKind k = one->node->kid[4]->kind;
    if (k != N_COMPARE && k != N_BINARY && k != N_NOT && k != N_FIELD && k != N_CALL) return (Outcome){0};
    Space *was = enter(l->g, one->from);
    Bind *env = l->env;
    l->env = NULL;
    Outcome r = settled(l, one->node->kid[4], asked, deep + 1);
    l->env = env;
    enter(l->g, was);
    return r;
}
static Outcome settled(L *l, const Node *n, bool *asked, int deep) {
    const Outcome open = {0};
    switch (n->kind) {
    case N_FIELD: {
        if (!asks_context(l, n) || elsewhere_said(l, n)) return open;
        const Fact *f = fact_of(l, n);
        *asked = true;
        if (f->kind == FACT_TEXT) return (Outcome){.is = A_WORD, .s = f->text};
        return f->kind == FACT_YESNO ? yes_or_no(f->number) : (Outcome){.is = A_NUMBER, .i = f->number};
    }
    case N_NUM: {
        long long i;
        return plain_int(n, &i) ? (Outcome){.is = A_NUMBER, .i = i} : open;
    }
    case N_TEXT: {
        const char *s = str(n);
        return strpbrk(s, "\\{") ? open : (Outcome){.is = A_WORD, .s = arena_text(l->ly->arena, s + 1, strlen(s) - 2)};
    }
    case N_NAME:
        if (find(l->env, str(n))) return open;
        return is_name(n, "true") ? yes_or_no(true) : is_name(n, "false") ? yes_or_no(false) : open;
    case N_CALL: return settled_call(l, n, asked, deep);
    case N_NOT: {
        Outcome a = settled(l, n->kid[0], asked, deep);
        return a.is == A_YESNO ? yes_or_no(!a.i) : open;
    }
    case N_BINARY: {
        const bool both = is_same(n->kid[0]->text, "and");
        if (!both && !is_same(n->kid[0]->text, "or")) return open;
        Outcome a = settled(l, n->kid[1], asked, deep);
        if (a.is == A_YESNO && a.i != both) return a; /* the rest is not asked, so it may be about other machines */
        Outcome b = settled(l, n->kid[2], asked, deep);
        return a.is == A_YESNO || (b.is == A_YESNO && b.i != both) ? b : open;
    }
    case N_COMPARE: {
        const Node *ops = n->kid[0], *xs = n->kid[1];
        bool all = true;
        Outcome a = settled(l, xs->kid[0], asked, deep);
        for (int i = 0; i < ops->n; i++) {
            const char *o = ops->kid[i]->text;
            Outcome b = settled(l, xs->kid[i + 1], asked, deep);
            if (!a.is || a.is != b.is) return open;
            const bool equal = a.is == A_WORD ? !strcmp(a.s, b.s) : a.i == b.i, less = a.is == A_NUMBER && a.i < b.i;
            if (is_same(o, "==")) all &= equal;
            else if (is_same(o, "!=")) all &= !equal;
            else if (a.is != A_NUMBER) return open;
            else if (is_same(o, "<")) all &= less;
            else if (is_same(o, "<=")) all &= less || equal;
            else if (is_same(o, ">")) all &= !less && !equal;
            else if (is_same(o, ">=")) all &= !less;
            else return open;
            a = b;
        }
        return yes_or_no(all);
    }
    default: return open;
    }
}
/* 1 or 0 if the machine decides it, and -1 if only the running program can, or if it has nothing to do with the machine: a condition
   that is always false is somebody's experiment, and the lines under it are still read */
static int decided(L *l, const Node *n) {
    bool asked = false;
    Outcome r = settled(l, n, &asked, 0);
    return asked && r.is == A_YESNO ? (int)r.i : -1;
}
