/* A part of lower.c. if and match. */

/* ---- choices: if and match */
typedef struct {
    Block *end;
    Atom a;
    const Node *at;
} Result;
typedef struct {
    const Node *e;
    Mode mode;
    Type *want;
    Atom subject;
    Result *r;
    int n, cap;
    bool catching, *used;
    const char *alias;
} Choice;
static void arm_body(L *l, Choice *c, const Node *b) {
    Atom a = block(l, b, c->mode, c->want);
    if (c->mode == VALUE && !l->dead) {
        Result r = {l->out, a, b};
        PUSH(l->ly->arena, c->r, c->n, c->cap, r);
    }
}
/* ---- if try read(Int, text, var n): ...

   A failure is a value, and nobody has to ask why it came. This asks only whether the call worked. If it did, the result has the name after
   var, in the rest of the condition and in the block. Every function that can fail can be asked like this, and nothing has to be
   written for it: it becomes the branches that catch would become, with no memory and nothing to unwind.

       with exit = found:
           with exit = missed:
               n = try read(Int, text)                       a failure leaves(missed)
               ...                                           the block
               leave(found)
           ...                                               the else */
static const Node *to_be_found(const L *l, const Node *n) { /* the n in try f(x, var n) */
    if (n->kind != N_UNARY || !is_same(n->kid[0]->text, "try") || n->kid[1]->kind != N_CALL) return NULL;
    const Node *f = n->kid[1]->kid[0], *args = n->kid[1]->kid[1], *last = args->n ? args->kid[args->n - 1] : NULL;
    if (!last || !is_var(last) || last->kid[1]->kind != N_NAME) return NULL;
    const char *name = str(last->kid[1]), *s = f->kind == N_NAME ? str(f) : f->kind == N_FIELD ? f->kid[1]->text : NULL;
    if (!find(l->env, name) && !find(l->g->now->consts, name)) return last->kid[1];
    for (const Def *d = s ? defs_of(l->g, s) : NULL; d;
         d = d->next) { /* n is there already, so this may be something that f changes */
        bool var = false;
        if (d->nparam == args->n) pattern(d->params->kid[args->n - 1], &var);
        if (var) return NULL;
    }
    return last->kid[1];
}
static Atom covered(L *, const Node *, Type *, bool *any);
static void name_it(L *, const Node *, const char *, Atom);
static bool is_and(const Node *n) { return n->kind == N_BINARY && is_same(n->kid[0]->text, "and"); }
static bool asks_try(const L *l, const Node *n) {
    return is_and(n) ? asks_try(l, n->kid[1]) || asks_try(l, n->kid[2]) : to_be_found(l, n) != NULL;
}
static void all_of(L *l, const Node *n, Instr *missed) { /* goes on if all of it is so, and otherwise to missed */
    if (is_and(n)) {
        all_of(l, n->kid[1], missed);
        all_of(l, n->kid[2], missed);
        return;
    }
    const Node *name = to_be_found(l, n);
    if (!name) {
        Atom no = op1(l, n, O_NOT, FLAG, FLAG, condition(l, n));
        Block *o = l->out;
        when(l, n, no);
        go(l, n, missed);
        l->out = o;
        l->dead = false;
        return;
    }
    const Node *f = n->kid[1];
    Ly *ly = l->ly;
    Node *args = node_new(ly, N_LIST, f->line, f->col, 0);
    for (int i = 0; i < f->kid[1]->n - 1; i++) node_add(ly, args, f->kid[1]->kid[i]);
    Node *same = node_new(ly, N_CALL, f->line, f->col, 2, f->kid[0], args);
    struct Region r = {.up = l->region, .kind = ASKING, .loop = l->loop, .missed = missed};
    bool any;
    l->region = &r;
    Atom a = covered(l, same, NULL, &any);
    l->region = r.up;
    if (!any && !l->generic)
        AT(l, n, "'%s' always works, so there is nothing to ask; write %s = %s", show(l, same), str(name),
           show(l, same));
    if (l->dead) AT(l, n, "'%s' never works, so nothing gets past this", show(l, same));
    if (a.type == NOTHING) AT(l, name, "'%s' gives no value to call '%s'", show(l, same), str(name));
    a = settle(l, n, a, NULL);
    const Bind *had = find(l->env, str(name));
    if (had && had->v && had->v->var && !had->fixed && !core_holds(had->v->type))
        set(l, name, had->v, coerce(l, n, a, had->v->type)); /* a var that is there already takes it */
    else if (a.kind == A_VALUE || had) name_it(l, name, str(name), a);
    else bind_atom(l, str(name), a);
}
static void choose(L *, Choice *, int);
static void choose_found(L *l, Choice *c, int i) {
    const Node *at = c->e->kid[0]->kid[i];
    Bind *env = l->env;
    Block *o = l->out;
    Instr *found = exit_block(l, at, "found"), *missed = exit_block(l, at, "missed"), *own = exit_block(l, at, "block");
    PUSH(l->ly->arena, o->at, o->n, o->cap, found);
    l->out = found->yes = new_block(l);
    PUSH(l->ly->arena, l->out->at, l->out->n, l->out->cap, missed);
    Block *outer = l->out, *inner = missed->yes = new_block(l);
    l->out = inner;
    all_of(l, at->kid[0], missed);
    PUSH(l->ly->arena, inner->at, inner->n, inner->cap,
         own); /* a block of its own, so that a chosen value can be set at its end */
    l->out = own->yes = new_block(l);
    arm_body(l, c, at->kid[1]);
    const bool gone = l->dead;
    l->out = inner;
    l->dead = false;
    if (!gone) go(l, at, found);
    l->env = env;
    l->dead = false;
    l->out = outer;
    choose(l, c, i + 1);
    l->dead = l->dead && gone;
    l->out = o;
}
static void choose(L *l, Choice *c, int i) {
    const Node *e = c->e, *arms = e->kind == N_IF ? e->kid[0] : e->kid[1];
    Atom test;
    const Node *b, *at = e;
    Bind *env = l->env;
    if (++l->ly->depth > 2 * LILY_DEEPEST) AT(l, e, "this has more branches than I can follow");
    if (i == arms->n) {
        if (e->kind == N_IF && e->kid[1]->kind != N_NONE) arm_body(l, c, e->kid[1]);
        else if (c->mode == VALUE || (c->mode == RETURN && !l->open_ret && !no_result(l->fn->ret)))
            AT(l, e, "this gives a value, so it needs an 'else'");
        l->ly->depth--;
        return;
    }
    if (e->kind == N_IF) {
        at = arms->kid[i];
        const int sure_of = decided(l, at->kid[0]);
        if (sure_of == 1) { /* the other branches are for other machines */
            for (int k = i + 1; k < arms->n; k++) names_here(l, arms->kid[k]);
            names_here(l, e->kid[1]);
            arm_body(l, c, at->kid[1]);
            l->env = env;
            l->elsewhere = l->dead;
            l->ly->depth--;
            return;
        }
        if (!sure_of) {
            names_here(l, at->kid[1]);
            choose(l, c, i + 1);
            l->ly->depth--;
            return;
        }
        if (asks_try(l, at->kid[0])) {
            choose_found(l, c, i);
            l->ly->depth--;
            return;
        }
        test = condition(l, at->kid[0]);
        b = at->kid[1];
    } else {
        at = arms->kid[i];
        const Node *p = at->kid[0], *w = at->kid[1];
        b = at->kid[2];
        bool always = true;
        if (p->kind == N_NAME && !is_same(str(p), "true") && !is_same(str(p), "false") && !find(l->env, str(p)) &&
            !find(l->g->now->consts, str(p)))
            bind_atom(l, str(p), c->subject);
        else if (p->kind != N_NONE) {
            Atom v = expr(l, p, c->subject.type);
            if (v.type && v.type->kind == T_STRUCT) AT(l, p, "I can only match numbers and yes-or-no here so far");
            test = op2(l, p, O_EQ, c->subject.type, FLAG, c->subject, coerce(l, p, v, c->subject.type));
            always = false;
        }
        for (int k = 0; k < w->n; k++) {
            Atom g = condition(l, w->kid[k]);
            test = always ? g : op2(l, w->kid[k], O_AND, FLAG, FLAG, test, g);
            always = false;
        }
        if (always) {
            if (i + 1 < arms->n)
                AT(l, arms->kid[i + 1], "nothing gets this far, because the line above fits everything");
            arm_body(l, c, b);
            l->env = env;
            l->ly->depth--;
            return;
        }
    }
    Block *outer = l->out, *yes = new_block(l), *no = new_block(l);
    l->out = yes;
    arm_body(l, c, b);
    bool gone = l->dead;
    l->dead = false;
    l->env = env;
    l->out = no;
    choose(l, c, i + 1);
    bool also = l->dead;
    l->dead = false;
    l->out = outer;
    Instr *x = emit(l, at, I_IF);
    x->arg = arena_get(l->ly->arena, sizeof(Atom));
    x->arg[0] = test;
    x->narg = 1;
    x->yes = yes;
    x->no = no->n || c->mode == VALUE ? no : NULL; /* a chosen value is filled in later */
    l->dead = gone && also;
    l->ly->depth--;
}
/* One value out of several blocks: declare it here, and set it at the end of each of them. */
static Atom merge(L *l, const Node *e, Choice *c, Type *want) {
    Type *t = NULL;
    for (int i = 0; i < c->n && !t; i++) t = c->r[i].a.type;
    for (int i = 0; i < c->n && !t; i++)
        if (c->r[i].a.kind == A_FLOAT) t = want && is_float(want) ? want : REAL;
    if (!t) t = want && is_num(want) ? want : INT;
    bool same = true;
    for (int i = 0; i < c->n; i++) same &= !c->r[i].a.type || c->r[i].a.type == t;
    if (!same && want && want->kind == T_CHOICE) t = want;
    else if (!same)
        for (int i = 0; i < c->n; i++)
            if (c->r[i].a.type) {
                Type *more = both_are(l, t, c->r[i].a.type, e);
                if (more) t = more;
            }
    for (int i = 0; i < c->n && is_int(t) && promotes(l); i++) /* if yes: n else: 0.5 */
        if (!c->r[i].a.type && c->r[i].a.kind == A_FLOAT) t = REAL;
    if (t->kind == T_NOTHING) AT(l, e, "this gives no value, and one is needed here");
    Atom v = later(l, e, t);
    Block *o = l->out;
    bool dead = l->dead;
    l->dead = false;
    for (int i = 0; i < c->n; i++) {
        l->out = c->r[i].end;
        set(l, c->r[i].at, v.v, coerce(l, c->r[i].at, c->r[i].a, t));
    }
    l->out = o;
    l->dead = dead;
    return v;
}
/* ---- arms: the lines of a match or a catch, for a value that can be several things. Each kind of thing gets
   its own copy of the line that fits it, so a name in a pattern always has one exact type. */
static Type *named_in(L *l, const Node *p, Type *v) { /* Some, in a match on an Option[Int], is a Some[Int] */
    static Type nobody = {.kind = T_STRUCT, .name = "nobody"};
    const TypeDef *d = named_type(l, p);
    if (!d || !d->nparam) return resolve(l, p, true);
    Type *t = wanted_as(d, v);
    return t ? t : &nobody;
}
static Type *pattern_type(L *l, const Node *p,
                          Type *v) { /* NULL: a new name, which fits anything. v: what is looked at */
    if (p->kind == N_NAMED) return resolve(l, p->kid[1], true);
    if (p->kind == N_CALL && (p->kid[0]->kind == N_NAME || p->kid[0]->kind == N_FIELD))
        return named_in(l, p->kid[0], v);
    if (p->kind == N_FIELD) return named_in(l, p, v);
    if (p->kind == N_INDEX) return resolve(l, p, true);
    if (p->kind != N_NAME || is_same(str(p), "true") || is_same(str(p), "false"))
        AT(l, p, "a type goes here, or a type with names for its parts as in Closed(at), or a new name");
    if (is_name(p, "nothing")) return NOTHING;
    if (named_type(l, p)) return named_in(l, p, v);
    Type *t = resolve(l, p, false);
    if (!t && str(p)[0] >= 'A' && str(p)[0] <= 'Z') resolve(l, p, true);
    return t;
}
static bool touches(L *l, const Node *arm, Type *t) {
    if (arm->kid[0]->kind == N_NONE) return true;
    Type *p = pattern_type(l, arm->kid[0], t);
    return !p || accepts(p, t) || accepts(t, p);
}
static void name_it(L *l, const Node *at, const char *s, Atom a) {
    if (is_same(s, "_")) return;
    if (a.type == NOTHING) AT(l, at, "there is no value here to call '%s'", s);
    if (find(l->env, s)) AT(l, at, "'%s' already has a value here; please pick a new name", s);
    if (a.v->name == l->newest) rename_value(l, a.v, s);
    bind(l, s, a.v, true);
}
static void split(L *, Choice *, const Node *arms, int from, Atom v, const Node *at);
static void arms_for(L *l, Choice *c, const Node *arms, int i, Atom v, const Node *at) {
    for (; i < arms->n; i++) {
        const Node *m = arms->kid[i], *p = m->kid[0], *w = m->kid[1];
        if (!touches(l, m, v.type)) continue;
        Type *t = p->kind == N_NONE ? NULL : pattern_type(l, p, v.type);
        if (t && !accepts(t, v.type)) {
            split(l, c, arms, i, v, at);
            return;
        }
        c->used[i] = true;
        Bind *env = l->env;
        Atom test;
        if (c->catching && v.kind == A_VALUE) {
            Caught *k = arena_get(l->ly->arena, sizeof *k);
            k->next = l->caught;
            k->v = v.v;
            k->calls = l->calls;
            l->caught = k;
        }
        if (p->kind == N_NAME && !t) name_it(l, p, str(p), v);
        else if (p->kind == N_NAMED) name_it(l, p, p->kid[0]->text, t == v.type ? v : either(l, p, v, t));
        else if (p->kind == N_CALL) {
            const Node *xs = p->kid[1];
            if (v.type->kind != T_STRUCT || xs->n != v.type->nfield) {
                Buf b = {0};
                for (int k = 0; v.type->kind == T_STRUCT && k < v.type->nfield; k++)
                    buf_fmt(&b, "%s%s", k ? ", " : ": ", v.type->field[k]);
                const char *names = arena_text(l->ly->arena, b.data ? b.data : "", b.len);
                buf_free(&b);
                AT(l, p, "%s has %d parts%s. Name each of them here, or write _ for one you don't need",
                   type_text(l, v.type), v.type->kind == T_STRUCT ? v.type->nfield : 0, names);
            }
            for (int k = 0; k < xs->n; k++) {
                if (xs->kid[k]->kind != N_NAME) AT(l, xs->kid[k], "I can only take names for the parts here so far");
                if (!is_name(xs->kid[k], "_")) name_it(l, xs->kid[k], str(xs->kid[k]), get(l, p, v, k));
            }
        } else if (t && c->alias && v.kind == A_VALUE)
            bind(l, c->alias, v.v, true); /* in this line the old name means exactly this */
        bool one = l->generic;
        if (p->kind == N_NAME && !t) l->generic = true; /* this line may be copied for several kinds of thing */
        if (!w->n) {
            arm_body(l, c, m->kid[2]);
            l->env = env;
            l->generic = one;
            return;
        }
        for (int k = 0; k < w->n; k++) {
            Atom g = condition(l, w->kid[k]);
            test = k ? op2(l, w->kid[k], O_AND, FLAG, FLAG, test, g) : g;
        }
        Block *o = l->out, *yes = new_block(l), *no = new_block(l);
        l->out = yes;
        arm_body(l, c, m->kid[2]);
        bool gone = l->dead;
        l->env = env;
        l->generic = one;
        l->out = no;
        l->dead = false;
        arms_for(l, c, arms, i + 1, v, at);
        bool also = l->dead;
        l->out = o;
        l->dead = false;
        Instr *x = emit(l, m, I_IF);
        x->arg = arena_get(l->ly->arena, sizeof(Atom));
        x->arg[0] = test;
        x->narg = 1;
        x->yes = yes;
        x->no = no;
        l->dead = gone && also;
        return;
    }
    if (c->catching) fail_with(l, at, v, -1);
    else AT(l, c->e, "this does not say what to do with %s; add a line for it, or an 'else'", type_text(l, v.type));
}
static void split(L *l, Choice *c, const Node *arms, int from, Atom v, const Node *at) {
    if (++l->ly->depth > 2 * LILY_DEEPEST)
        AT(l, at, "this is nested deeper than I can follow; giving a part of it its own name will help");
    Instr *x = match_on(l, at, v);
    Block *o = l->out;
    bool alive = false;
    for (int k = 0; k < x->narm; k++) {
        int i = from;
        while (i < arms->n && !touches(l, arms->kid[i], v.type->ftype[k])) i++;
        if (i < arms->n && arms->kid[i]->kid[0]->kind == N_NONE &&
            !arms->kid[i]->kid[1]->n) { /* everything else shares one copy */
            if (!x->no) {
                l->out = x->no = new_block(l);
                l->dead = false;
                c->used[i] = true;
                arm_body(l, c, arms->kid[i]->kid[2]);
                alive |= !l->dead;
            }
            continue;
        }
        Atom a = arm_begin(l, x, k);
        arms_for(l, c, arms, i, a, at);
        alive |= !l->dead;
    }
    l->out = o;
    l->dead = !alive;
    l->ly->depth--;
}
static void all_used(L *l, const Choice *c, const Node *arms, const char *what) {
    for (int i = 0; i < arms->n; i++)
        if (!c->used[i] && !l->generic) AT(l, arms->kid[i], "nothing gets this far: %s", what);
}
