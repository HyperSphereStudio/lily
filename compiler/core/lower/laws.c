/* A part of lower.c. A program that tries every law of every claim on made-up values. */

/* ---- values to test laws with: small, and including the awkward ones */
static Atom draw(L *l, const Node *at, Value *seed, int most) { /* 0 to most - 1 */
    Type *w = &ly_type[T_I64];                             /* the same values on every machine, also where Int is smaller */
    Atom s = op2(l, at, O_MOD, w, w, op2(l, at, O_MUL, w, w, of(seed), coerce(l, at, whole(l, 48271), w)),
                 coerce(l, at, whole(l, 2147483647), w));
    set(l, at, seed, s);
    Atom k = op2(l, at, O_MOD, w, w, op2(l, at, O_DIV, w, w, s, coerce(l, at, whole(l, 64), w)), coerce(l, at, whole(l, most), w));
    return w == INT ? k : op1(l, at, O_FROM, INT, INT, k);
}
static Atom sample(L *, const Node *, Value *, Type *, int deep);
/* A type whose file says how to make one: extend example(xs: Array[T]) -> Set[T] = set(xs) */
static bool by_example(L *l, const Node *at, Value *seed, Type *t, int deep, Atom *out) {
    for (Def *d = l->g->base ? defs_of(l->g, "example") : NULL; d; d = d->next) {
        if (!is_same(d->name, "example") || d->home != l->g->base || d->node->kid[4]->kind == N_NONE || d->nparam > 8)
            continue;
        Space *here = enter(l->g, d->from);
        TypeBind *was = l->types, *env = d->types;
        const Node *r = result_node(d);
        bool fit = r->kind != N_NONE && fits(l, r, t, &env) >= 2;
        Type *w[8];
        l->types = env;
        for (int i = 0; fit && i < d->nparam; i++) {
            bool var;
            const Node *p = pattern(d->params->kid[i], &var);
            fit = p && (w[i] = resolve(l, p, false));
        }
        l->types = was;
        enter(l->g, here);
        if (!fit) continue;
        Atom v[8];
        for (int i = 0; i < d->nparam; i++) v[i] = sample(l, at, seed, w[i], deep + 1);
        l->via = l->g->base;
        l->only = d;
        *out = call(l, at, "example", v, NULL, d->nparam, t, true);
        return true;
    }
    return false;
}
static Atom sample(L *l, const Node *at, Value *seed, Type *t, int deep) {
    if (deep > 20) AT(l, at, "%s is nested too deeply for me to try", type_text(l, t));
    if (t == FLAG) return op2(l, at, O_EQ, INT, FLAG, draw(l, at, seed, 2), coerce(l, at, whole(l, 0), INT));
    if (is_num(t)) {
        int few = is_int(t) && type_bits(t) < 8 ? 1 << type_bits(t) : 0; /* so few that each of them gets its turn */
        Atom k = draw(l, at, seed, few ? few : 41);
        if (is_signed(t) || is_float(t))
            k = op2(l, at, O_SUB, INT, INT, k, coerce(l, at, whole(l, few ? few / 2 : 20), INT));
        if (t == INT) return k;
        Atom v = op1(l, at, O_FROM, t, t, k);
        Atom ten = {.kind = A_FLOAT, .f = 0.1, .text = "0.1"};
        return is_float(t) ? op2(l, at, O_MUL, t, t, v, coerce(l, at, ten, t)) : v;
    }
    if (t->arrow) AT(l, at, "I can't make up functions, so I can't try laws about %s", type_text(l, t));
    Atom out;
    if ((t->kind == T_STRUCT || t->kind == T_CHOICE) && by_example(l, at, seed, t, deep, &out)) return out;
    if (t->kind == T_STRUCT) {
        Atom *v = arena_get(l->ly->arena, ((size_t)t->nfield + 1) * sizeof *v);
        for (int i = 0; i < t->nfield; i++) v[i] = sample(l, at, seed, part_type(t, i), deep + 1);
        return make(l, at, t, v);
    }
    if (is_text(t)) {
        static const char *const some[] = {"a", "b", "ab", " ", "\\n", "é"};
        Atom r = later(l, at, t), k = draw(l, at, seed, 7);
        set(l, at, r.v, text_atom(l, at, ""));
        for (int i = 0; i < 6; i++) {
            Block *o = l->out;
            when(l, at, op2(l, at, O_EQ, INT, FLAG, k, coerce(l, at, whole(l, i), INT)));
            set(l, at, r.v, text_atom(l, at, some[i]));
            l->out = o;
        }
        return r;
    }
    if (t->kind == T_ARRAY) { /* up to three elements; deep inside a tree, none */
        Atom r = of(new_list(l, at, t)->out);
        if (deep > 2) return r;
        Atom many = draw(l, at, seed, 4);
        for (int i = 0; i < 3; i++) {
            Block *o = l->out;
            when(l, at, op2(l, at, O_GT, INT, FLAG, many, coerce(l, at, whole(l, i), INT)));
            act(l, at, I_ADD, NULL, 2, r, sample(l, at, seed, t->elem, deep + 1));
            l->out = o;
        }
        return r;
    }
    if (t->kind == T_CHOICE) {
        int first = t->ftype[0]->kind == T_NOTHING ? t->nfield - 1 : 0;
        for (int i = 0; i < t->nfield && deep > 1; i++)
            if (t->ftype[first]->loops && !t->ftype[i]->loops) first = i;
        Atom r = later(l, at, t), which = draw(l, at, seed, t->nfield);
        set(l, at, r.v, either(l, at, sample(l, at, seed, t->ftype[first], deep + 1), t));
        for (int i = 0; i < t->nfield; i++) {
            if (i == first || t->ftype[i]->kind == T_NOTHING || (deep > 1 && t->ftype[i]->loops)) continue;
            Block *o = l->out;
            when(l, at, op2(l, at, O_EQ, INT, FLAG, which, coerce(l, at, whole(l, i), INT)));
            set(l, at, r.v, either(l, at, sample(l, at, seed, t->ftype[i], deep + 1), t));
            l->out = o;
        }
        return r;
    }
    AT(l, at, "I can't try laws about %s yet", type_text(l, t));
}
static Atom fitting(L *l, const Node *at, Value *seed, Type *t) { /* one that keeps the conditions of its type */
    Atom r = later(l, at, t), tries = of(let(l, at, O_COPY, INT, INT, 1, coerce(l, at, whole(l, 0), INT))->out);
    tries.v->var = true;
    set(l, at, r.v, sample(l, at, seed, t, 0));
    Instr *x = emit(l, at, I_LOOP);
    Block *o = l->out;
    l->out = x->yes = new_block(l);
    act(l, at, I_CHECK,
        arena_fmt(l->ly->arena, "I could not make up a value of %s that keeps its conditions, so I can't try its laws",
                  type_text(l, t)),
        1, op2(l, at, O_LT, INT, FLAG, tries, coerce(l, at, whole(l, 100000), INT)));
    set(l, at, tries.v, op2(l, at, O_ADD, INT, INT, tries, coerce(l, at, whole(l, 1), INT)));
    leave_if(l, at, keeps(l, at, of(r.v)));
    set(l, at, r.v, sample(l, at, seed, t, 0));
    l->out = o;
    return r;
}
/* How many values a type has, if few enough to try them all; else 0. value: Int where 0 <= value < 7 has 7. */
static bool plain_int(const Node *n, long long *v) {
    bool minus = n->kind == N_UNARY && is_same(n->kid[0]->text, "-");
    if (minus) n = n->kid[1];
    if (n->kind != N_NUM || strspn(str(n), "0123456789") != strlen(str(n)) || strlen(str(n)) > 9) return false;
    *v = strtoll(str(n), NULL, 10) * (minus ? -1 : 1);
    return true;
}
static bool between(const Type *t, int i, long long *low, long long *high) {
    const Node *w = t->def->kid[3]->kid[0]->kid[i]->kid[3];
    long long a, b;
    for (int k = 0; k < w->n; k++) {
        const Node *c = w->kid[k];
        if (c->kind != N_COMPARE || c->kid[0]->n != 2 || !is_name(c->kid[1]->kid[1], t->field[i]) ||
            !plain_int(c->kid[1]->kid[0], &a) || !plain_int(c->kid[1]->kid[2], &b))
            continue;
        const char *p = c->kid[0]->kid[0]->text, *q = c->kid[0]->kid[1]->text;
        if (*p != '<' || *q != '<') continue;
        *low = a + !p[1];
        *high = b - !q[1];
        return *high >= *low;
    }
    return false;
}
enum { MOST_TRIES = 200000 };
static long long how_many(const Type *t) {
    if (t == FLAG) return 2;
    if (t->kind == T_NOTHING) return 1;
    long long n = t->kind == T_STRUCT;
    if (t->calls || t->arrow || t->loops) return 0;
    if (t->kind == T_STRUCT)
        for (int i = 0; i < t->nfield; i++) {
            long long a, b,
                k = is_int(t->ftype[i]) && t->rules && between(t, i, &a, &b) ? b - a + 1 : how_many(t->ftype[i]);
            if (!k || n * k > MOST_TRIES) return 0;
            n *= k;
        }
    if (t->kind == T_CHOICE)
        for (int i = 0; i < t->nfield; i++) {
            long long k = how_many(t->ftype[i]);
            if (!k || n + k > MOST_TRIES) return 0;
            n += k;
        }
    return n;
}
static Atom nth(L *l, const Node *at, Atom i, Type *t) { /* value number i of a type with few values */
    if (t == FLAG) return op2(l, at, O_EQ, INT, FLAG, i, coerce(l, at, whole(l, 1), INT));
    if (t->kind == T_STRUCT) {
        Atom *v = arena_get(l->ly->arena, ((size_t)t->nfield + 1) * sizeof *v);
        for (int k = 0; k < t->nfield; k++) {
            long long a = 0, b = 0;
            bool num = is_int(t->ftype[k]);
            if (num) between(t, k, &a, &b);
            long long n = num ? b - a + 1 : how_many(t->ftype[k]);
            Atom d = op2(l, at, O_MOD, INT, INT, i, coerce(l, at, whole(l, n), INT));
            i = op2(l, at, O_DIV, INT, INT, i, coerce(l, at, whole(l, n), INT));
            v[k] = num ? op2(l, at, O_ADD, INT, INT, d, coerce(l, at, whole(l, a), INT)) : nth(l, at, d, t->ftype[k]);
            if (num && t->ftype[k] != INT) v[k] = op1(l, at, O_FROM, t->ftype[k], t->ftype[k], v[k]);
        }
        Instr *x = let(l, at, O_MAKE, t, t, 0);
        x->arg = v;
        x->narg = t->nfield;
        return of(x->out);
    }
    Atom r = later(l, at, t);
    long long from = 0;
    bool first = true;
    for (int k = 0; k < t->nfield; k++) {
        long long n = how_many(t->ftype[k]);
        Block *o = l->out;
        if (!first) when(l, at, op2(l, at, O_GE, INT, FLAG, i, coerce(l, at, whole(l, from), INT)));
        Atom d = first ? i : op2(l, at, O_SUB, INT, INT, i, coerce(l, at, whole(l, from), INT));
        set(l, at, r.v,
            either(l, at,
                   t->ftype[k]->kind == T_NOTHING
                       ? (Atom){.type = NOTHING}
                       : nth(l, at, op2(l, at, O_MOD, INT, INT, d, coerce(l, at, whole(l, n), INT)), t->ftype[k]),
                   t));
        l->out = o;
        from += n;
        first = false;
    }
    return r;
}
typedef struct {
    const Node *law;
    const Claim *k;
    Value *seed, *held, *before,
        *changes; /* before: a number for the values of the last case. changes: how often it was another one */
    const char *text;
    bool all;
} Trial;
static void trial(L *l, void *p) {
    Trial *t = p;
    const Node *gs = t->law->kid[0], *at = t->k->node, *body = t->law->kid[1]->kid[0];
    Bind *env = l->env;
    const char *names[16];
    Atom vals[16];
    int n = 0;
    Atom number = of(l->loop->i);
    Block *outer = l->out;
    for (int i = 0; i < gs->n; i++)
        for (int j = 0; j < gs->kid[i]->kid[0]->n; j++) {
            const Node *nm = gs->kid[i]->kid[0]->kid[j];
            if (n == 16 || nm->kind != N_NAME || gs->kid[i]->kid[1]->kind == N_NONE)
                AT(l, nm, "a law needs names and their type, as in for all a, b in G");
            names[n] = str(nm);
            emit(
                l, at,
                I_GATHER); /* whatever the program itself writes while a value is made, or a law is tried, goes nowhere */
            if (t->all) {
                Type *w = resolve(l, gs->kid[i]->kid[1], true);
                long long many = how_many(w);
                vals[n] = nth(l, at, op2(l, at, O_MOD, INT, INT, number, coerce(l, at, whole(l, many), INT)), w);
                number = op2(l, at, O_DIV, INT, INT, number, coerce(l, at, whole(l, many), INT));
                Atom ok = keeps(l, at, vals[n]);
                let(l, at, O_WRITTEN, ly_text, ly_text, 0);
                when(l, at, ok);
            } else {
                Type *w = resolve(l, gs->kid[i]->kid[1], true);
                vals[n] = fitting(l, at, t->seed, w);
                if (w->kind != T_ARRAY) vals[n] = of(let(l, at, O_COPY, w, w, 1, vals[n])->out);
                let(l, at, O_WRITTEN, ly_text, ly_text, 0);
            }
            bind_atom(l, names[n], vals[n]);
            n++;
        }
    if (!t->all) { /* a thousand times the same value shows as little as once */
        Atom h = coerce(l, at, whole(l, 1), &ly_type[T_U64]);
        emit(l, at, I_GATHER);
        for (int k = 0; k < n; k++)
            h = op2(l, at, O_WADD, h.type, h.type,
                    op2(l, at, O_WMUL, h.type, h.type, h, coerce(l, at, whole(l, 1000003), h.type)),
                    hash_of(l, at, vals[k]));
        let(l, at, O_WRITTEN, ly_text, ly_text, 0);
        Block *o = l->out;
        when(l, at, op2(l, at, O_NE, h.type, FLAG, h, of(t->before)));
        set(l, at, t->changes, op2(l, at, O_ADD, INT, INT, of(t->changes), coerce(l, at, whole(l, 1), INT)));
        l->out = o;
        set(l, at, t->before, h);
    }
    for (int i = 0; i < body->n; i++) {
        emit(l, at, I_GATHER);
        Atom ok = condition(l, body->kid[i]->kind == N_EXPR ? body->kid[i]->kid[0] : body->kid[i]);
        let(l, at, O_WRITTEN, ly_text, ly_text, 0);
        Block *o = l->out;
        when(l, at, op1(l, at, O_NOT, FLAG, FLAG, ok));
        set(l, at, t->held, truth(false));
        write_text(l, at, arena_fmt(l->ly->arena, "WRONG  %s: %s\\n       when ", t->text, show(l, body->kid[i])));
        for (int k = 0; k < n; k++) {
            write_text(l, at, arena_fmt(l->ly->arena, "%s%s = ", k ? ", " : "", names[k]));
            write_value(l, at, vals[k]);
        }
        write_text(l, at, "\\n");
        if (!l->loose && t->k->type[0] && is_float(t->k->type[0]))
            write_text(l, at,
                       "       real numbers are rounded, so this may be only that; if it is, add to the claim: where "
                       "rounding.allowed\\n");
        emit(l, at, I_BREAK);
        l->out = o;
    }
    l->env = env;
    l->out = outer;
}
static long long every(L *l, const Node *law) { /* combinations of all values of all names, or 0 if too many */
    long long all = 1;
    const Node *gs = law->kid[0];
    for (int i = 0; i < gs->n; i++)
        for (int j = 0; j < gs->kid[i]->kid[0]->n; j++) {
            if (gs->kid[i]->kid[1]->kind == N_NONE) return 0;
            long long k = how_many(resolve(l, gs->kid[i]->kid[1], true));
            if (!k || all * k > MOST_TRIES) return 0;
            all *= k;
        }
    return all;
}
/* A claim about many types, such as Set[T], whose laws no type of this program would try: take one that fits, Int if possible. */
static void stand_in(L *l, Claim *family) {
    G *g = l->g;
    for (const Claim *k = g->claims; k; k = k->next)
        if (k->node == family->node) return;
    enter(g, family->from);
    const Node *args = family->node->kid[1]->kid[1];
    TypeBind *env = NULL;
    for (int i = 0; i < args->n; i++)
        if (args->kid[i]->kind != N_OPERATOR) letters(l, args->kid[i], &env, family->node);
    Claim *done = NULL;
    for (const Claim *k = NULL; !done; k = k ? k->next : g->claims) {
        TypeBind *now = NULL;
        Type *t = k ? k->type[0] : INT;
        if (t && !t->arrow)
            for (const TypeBind *b = env; b; b = b->next) now = bind_type(g->keep, now, b->name, t);
        l->types = now;
        Type *type[8] = {0};
        const char *op[8] = {0};
        if (now) {
            fill_in(l, family->c, family->node, args, type, op, NULL);
            done = claimed(g, family->c, type, op);
        }
        l->types = NULL;
        if (k ? !k->next : !g->claims) break;
    }
}
/* lily test: a program that tries every law of every claim on values it makes up */
static void write_tests(G *g, const Node *program) {
    Ly *ly = g->ly;
    g->nq = 0;
    enter(g, &g->space[0]);
    Function *f = new_function(g, "try_laws", 0, 1);
    g->m->entry = f;
    f->arena = arena_new();
    ly->arena = f->arena;
    L l0 = {.g = g, .ly = ly, .fn = f, .script = true}, *l = &l0;
    l->out = f->body = new_block(l);
    int n = 0;
    bool some = false;
    Value *seed = temp(l, &ly_type[T_I64], true);
    Instr *x = emit(l, program, I_LET);
    x->op = O_COPY;
    x->type = seed->type;
    x->out = seed;
    x->arg = arena_get(ly->arena, sizeof(Atom));
    x->arg[0] = coerce(l, program, whole(l, 20261231), seed->type);
    x->narg = 1;
    Atom good = of(let(l, program, O_COPY, FLAG, FLAG, 1, truth(true))->out);
    good.v->var = true;
    for (Claim *k = g->families; k; k = k->next) stand_in(l, k);
    for (Claim *k = g->claims; k; k = k->next) {
        const Node *b = k->c->node->kid[3]->kind == N_BLOCK ? k->c->node->kid[3]->kid[0] : NULL;
        enter(g, k->from);
        l->law = k;
        l->loose = false;
        for (int i = 0; i < k->node->kid[2]->n; i++) l->loose |= rounding(k->node->kid[2]->kid[i]);
        for (int i = 0; b && i < b->n; i++)
            if (b->kid[i]->kind == N_EXPR && b->kid[i]->kid[0]->kind == N_FOR_ALL) {
                const Claim *as = k; /* one that came from a claim about many types is as complete as that */
                for (const Claim *o = g->families; o && k->types; o = o->next)
                    if (o->node == k->node) as = o;
                if (as->nmissing && needs_missing(as, with_ops(l, b->kid[i]->kid[0], renamed(l, k->c, k->op)))) {
                    write_text(l, program, arena_fmt(ly->arena, "later  %s: %s  (it needs something that nobody has written yet)\\n", concept_text(l, k->c, k->type, k->op), show(l, b->kid[i]->kid[0])));
                    continue;
                }
                enter(g, k->c->from);
                l->types = as_bound(l, k->c, k->type);
                const Node *law = with_ops(l, b->kid[i]->kid[0], renamed(l, k->c, k->op));
                const char *who = concept_text(l, k->c, k->type, k->op);
                Atom held = of(let(l, k->node, O_COPY, FLAG, FLAG, 1, truth(true))->out);
                held.v->var = true;
                long long all = every(l, law);
                some |= !all;
                Value *count[2];
                for (int j = 0; j < 2; j++) {
                    Type *w = j ? INT : &ly_type[T_U64];
                    count[j] = let(l, k->node, O_COPY, w, w, 1, coerce(l, k->node, whole(l, 0), w))->out;
                    count[j]->var = true;
                }
                Trial t = {law, k, seed, held.v, count[0], count[1], who, all > 0};
                counted(l, k->node, NULL, coerce(l, k->node, whole(l, 0), INT),
                        coerce(l, k->node, whole(l, all ? all : 1000), INT), NULL, true, trial, &t);
                Block *o = l->out;
                when(l, k->node, held);
                const Node *c = law->kid[1]->kid[0];
                for (int j = 0; j < c->n; j++)
                    write_text(l, k->node,
                               arena_fmt(ly->arena,
                                         all ? "always %s: %s  (I tried every case, all %lld)\\n" : "seems  %s: %s\\n",
                                         who, show(l, c->kid[j]), all));
                if (!all) {
                    when(l, k->node,
                         op2(l, k->node, O_LT, INT, FLAG, of(count[1]), coerce(l, k->node, whole(l, 10), INT)));
                    write_text(l, k->node, "       but that says little: ");
                    write_value(l, k->node, of(count[1]));
                    write_text(l, k->node,
                               " different case(s) came up in 1000. extend example(...) can make more of them\\n");
                }
                l->out = o;
                set(l, k->node, good.v, op2(l, k->node, O_AND, FLAG, FLAG, good, held));
                n++;
                l->types = NULL;
            }
    }
    enter(g, &g->space[0]);
    l->law = NULL;
    if (n) {
        g->m->laws = true;
        write_text(l, program,
                   arena_fmt(ly->arena,
                             some ? "I tried %d law(s). 'always' means every case there is. 'seems' means 1000 made-up "
                                    "values: a good sign, but not a proof.\\n"
                                  : "I tried %d law(s), for every case there is. They always hold.\\n",
                             n));
        act(l, program, I_CHECK, "one of your laws has an exception; the values that show it are above", 1, good);
    }
    emit(l, program, I_RETURN);
    ly->arena = g->keep;
    finish(g, f);
    for (int q = 0; q < g->nq; q++)
        if (g->queue[q]->state == 0) body(g, g->queue[q]);
}
static int collect(G *g, Space *s) { /* the names of one file; returns how many lines of script it has */
    Ly *ly = g->ly;
    const Node *xs = s->unit->tree->kid[0];
    int script = 0;
    enter(g, s);
    ly->depth = 0;
    for (int i = 0; i < xs->n; i++) {
        Node *n = xs->kid[i];
        if (n->kind == N_DEFINE) add_def(g, n);
        else if (n->kind == N_TYPE) {
            const Node *h = n->kid[1];
            TypeDef *d = arena_get(g->keep, sizeof *d);
            d->node = n;
            d->from = s;
            d->shared = marked(n->kid[0], "public");
            d->next = s->types;
            if (h->kind == N_NAME) d->name = str(h);
            else if (h->kind == N_INDEX && h->kid[0]->kind == N_NAME) d->name = str(h->kid[0]);
            else ly_fail(ly, n->line, n->col, "a type needs a name");
            if (h->kind == N_INDEX) {
                d->nparam = h->kid[1]->n;
                d->param = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof(char *));
                for (int k = 0; k < d->nparam; k++) {
                    if (h->kid[1]->kid[k]->kind != N_NAME)
                        ly_fail(ly, n->line, n->col, "the unknowns of a type are names");
                    d->param[k] = str(h->kid[1]->kid[k]);
                }
            }
            if (type_base(d->name) || array_name(d->name) || type_in(s, d->name))
                ly_fail(ly, n->line, n->col, "there is already a type named '%s'; please pick another name", d->name);
            s->types = d;
            if (n->kid[3]->kind == N_BINARY &&
                is_same(n->kid[3]->kid[0]->text, "or")) { /* the parts of a choice are types too */
                const Node *p[256];
                int k = parts(n->kid[3], p, 0, 256);
                for (int j = 0; j < k && j < 256; j++) {
                    if (p[j]->kind != N_CALL || p[j]->kid[0]->kind != N_NAME) continue;
                    const Node *a = p[j];
                    Node *fields = node_new(ly, N_LIST, a->line, a->col, 0);
                    TypeDef *t = arena_get(g->keep, sizeof *t);
                    t->name = str(a->kid[0]);
                    for (int q = 0; q < a->kid[1]->n; q++) {
                        const Node *f = a->kid[1]->kid[q];
                        if (f->kind != N_NAMED)
                            ly_fail(ly, f->line, f->col, "the parts of '%s' need names and types, as in at: Real",
                                    t->name);
                        node_add(ly, fields,
                                 node_new(ly, N_DECLARE, f->line, f->col, 5, node_new(ly, N_LIST, f->line, f->col, 0),
                                          f->kid[0], f->kid[1], node_new(ly, N_LIST, f->line, f->col, 0), NULL));
                    }
                    if (type_base(t->name) || array_name(t->name) || type_in(s, t->name))
                        ly_fail(ly, a->line, a->col, "there is already a type named '%s'; please pick another name",
                                t->name);
                    t->node = node_new(ly, N_TYPE, a->line, a->col, 4, node_new(ly, N_LIST, a->line, a->col, 0),
                                       a->kid[0], node_new(ly, N_LIST, a->line, a->col, 0),
                                       node_new(ly, N_BLOCK, a->line, a->col, 1, fields));
                    t->from = s;
                    t->shared = marked(n->kid[0], "public");
                    t->whole = d;
                    t->param = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof(char *));
                    for (int q = 0; q < d->nparam; q++) /* only the unknowns it uses */
                        if (mentions(fields, d->param[q])) t->param[t->nparam++] = d->param[q];
                    t->next = s->types;
                    s->types = t;
                }
            }
        } else if (n->kind == N_LIBRARY) add_library(g, s, n);
        else if (n->kind == N_CONCEPT) {
            const Node *h = n->kid[1];
            bool plain = h->kind == N_NAME; /* concept Shape: inside of it, Shape is the type it is about */
            if (!plain && (h->kind != N_INDEX || h->kid[0]->kind != N_NAME || h->kid[1]->n > 8))
                ly_fail(ly, n->line, n->col,
                        "a concept has a name, as in Shape, and if it is about more than one thing it names them, as "
                        "in Monoid[T, *]");
            Concept *c = arena_get(g->keep, sizeof *c);
            c->name = str(plain ? h : h->kid[0]);
            c->node = n;
            c->from = s;
            c->shared = marked(n->kid[0], "public");
            c->n = plain ? 1 : h->kid[1]->n;
            if (type_in(s, c->name))
                ly_fail(ly, n->line, n->col, "there is already a type named '%s'; please pick another name", c->name);
            for (Concept *o = s->concepts; o; o = o->next)
                if (is_same(o->name, c->name))
                    ly_fail(ly, n->line, n->col, "there is already a concept named '%s'; please pick another name",
                            c->name);
            for (int k = 0; k < c->n; k++) {
                const Node *q = plain ? h : h->kid[1]->kid[k];
                if (q->kind != N_NAME && q->kind != N_OPERATOR)
                    ly_fail(ly, n->line, n->col, "a concept is about types and operators");
                c->param[k] = str(q);
                c->is_op[k] = q->kind == N_OPERATOR;
            }
            c->next = s->concepts;
            s->concepts = c;
        } else if (n->kind == N_CLAIM || n->kind == N_CONTEXT) continue; /* a context is read when something goes there */
        else if (n->kind != N_USE) {
            if (!s->unit->root && n->kind != N_ASSIGN && n->kind != N_DECLARE)
                ly_fail(ly, n->line, n->col,
                        "a file that others use only defines things, so this line would never run; it belongs in the "
                        "program itself");
            script++;
            if (n->kind == N_ASSIGN ||
                n->kind == N_DECLARE) { /* fixed names with a plain number are visible everywhere */
                const Node *t = n->kind == N_ASSIGN ? n->kid[2] : NULL, *v = n->kind == N_ASSIGN ? n->kid[3] : NULL;
                L l = {.g = g, .ly = ly};
                Bind *b = arena_get(g->keep, sizeof *b);
                if (t && t->kind == N_NAME && is_same(n->kid[1]->text, "=") && !find(s->script, str(t)) &&
                    !find(s->consts, str(t)) &&
                    (v->kind == N_NUM ||
                     (v->kind == N_UNARY && is_same(v->kid[0]->text, "-") && v->kid[1]->kind == N_NUM))) {
                    b->name = str(t);
                    b->shared = marked(n->kid[0], "public");
                    b->lit = expr(&l, v, NULL);
                    b->next = s->consts;
                    s->consts = b;
                } else if (!s->unit->root) {
                    const Node *w = t;
                    if (n->kind == N_ASSIGN && (w->kind != N_NAME || !is_same(n->kid[1]->text, "=")))
                        ly_fail(ly, n->line, n->col, "a file that others use can only name values that stay the same");
                    b->name = w ? str(w) : n->kid[1]->text;
                    b->shared = marked(n->kid[0], "public");
                    if (n->kind == N_DECLARE) b->type = n->kid[2];
                    b->expr = w ? v : n->kid[4];
                    if (find(s->consts, b->name))
                        ly_fail(ly, n->line, n->col, "there is already a '%s' here; please pick another name", b->name);
                    b->next = s->consts;
                    s->consts = b;
                    g->m->forget = false;
                } else {
                    const Node *w = t && t->kind == N_UNARY ? t->kid[1] : t;
                    b->name = n->kind == N_DECLARE ? n->kid[1]->text : w->kind == N_NAME ? str(w) : "";
                    b->fixed = n->kind == N_DECLARE ? marked(n->kid[0], "var") : t->kind == N_UNARY;
                    if (!b->fixed && !(n->kind == N_ASSIGN && !is_same(n->kid[1]->text, "="))) {
                        b->expr = n->kind == N_DECLARE ? n->kid[4] : v;
                        if (n->kind == N_DECLARE) b->type = n->kid[2];
                        g->m->forget = false;
                    }
                    b->next = s->script;
                    s->script = b;
                }
            }
        }
    }
    for (int i = 0; i < xs->n; i++) { /* a name in a choice that is not a type yet becomes one without parts */
        const Node *n = xs->kid[i], *p[256];
        if (n->kind != N_TYPE || n->kid[3]->kind != N_BINARY || !is_same(n->kid[3]->kid[0]->text, "or")) continue;
        int k = parts(n->kid[3], p, 0, 256);
        for (int j = 0; j < k && j < 256; j++)
            if (p[j]->kind == N_NAME && !type_base(str(p[j])) && !type_in(s, str(p[j]))) {
                const Node *a = p[j];
                TypeDef *t = arena_get(g->keep, sizeof *t);
                t->name = str(a);
                t->node = node_new(ly, N_TYPE, a->line, a->col, 4, node_new(ly, N_LIST, a->line, a->col, 0), (Node *)a,
                                   node_new(ly, N_LIST, a->line, a->col, 0), NULL);
                t->from = s;
                t->shared = marked(n->kid[0], "public");
                t->whole = type_in(s, str(n->kid[1]->kind == N_INDEX ? n->kid[1]->kid[0] : n->kid[1]));
                t->next = s->types;
                s->types = t;
            }
    }
    return script;
}
static void letters(L *l, const Node *n, TypeBind **env,
                    const Node *at) { /* a made-up type for every unknown in the parameters */
    if (n->kind == N_NAME && unknown_letter(l, str(n)) && !lookup_type(*env, str(n))) {
        G *g = l->g;
        Type *t = arena_get(g->keep, sizeof *t);
        t->kind = T_STRUCT;
        t->stands = true;
        t->name = unique(g->keep, &g->type_names, str(n));
        t->def = at_type(g, at, str(n));
        t->field = arena_get(g->keep, sizeof(char *));
        t->ftype = arena_get(g->keep, sizeof(Type *));
        t->id = g->m->nstruct;
        PUSH(g->keep, g->m->structs, g->m->nstruct, g->m->capstruct, t);
        *env = bind_type(g->keep, *env, str(n), t);
    }
    if (n->kind == N_INDEX)
        for (int i = 0; i < n->kid[1]->n; i++) {
            if (n->kid[1]->kid[i]->kind == N_NAME && unknown_letter(l, str(n->kid[1]->kid[i])) &&
                ((is_ntuple(n) && !i) || is_counting_place(l, n, i))) { /* how many: 3 of them stand for any number */
                if (!lookup_type(*env, str(n->kid[1]->kid[i]))) *env = bind_type(l->g->keep, *env, str(n->kid[1]->kid[i]), count_type(l->g, 3));
            } else if (!(i == 1 && n->kid[0]->kind == N_NAME && array_name(str(n->kid[0]))))
                letters(l, n->kid[1]->kid[i], env, at);
        }
    if (n->kind == N_MAYBE || n->kind == N_BINARY || n->kind == N_ARROW || n->kind == N_TUPLE || n->kind == N_LIST)
        for (int i = 0; i < n->n; i++) letters(l, n->kid[i], env, at);
}
static void suppose(L *l, Concept *c, Fit f, const Node *at) { /* as if somebody had claimed it, and all it builds on */
    G *g = l->g;
    if (claimed(g, c, f.type, f.op)) return;
    Claim *k = arena_get(g->keep, sizeof *k);
    k->c = c;
    memcpy(k->type, f.type, sizeof f.type);
    memcpy(k->op, f.op, sizeof f.op);
    k->node = at;
    k->from = g->now;
    k->opaque = true;
    k->next = g->claims;
    g->claims = k;
    Concept *up;
    Fit u;
    for (int i = 0; parent_fit(l, k, i, &up, &u); i++) suppose(l, up, u, at);
}
