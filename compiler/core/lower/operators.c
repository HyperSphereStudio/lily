/* A part of lower.c. + and its friends, comparing, and the conditions a type puts on its fields. */

/* ---- operators */
static bool special(Type *t) {
    return t && (t->kind == T_STRUCT || t->kind == T_ARRAY);
} /* operators on these are ordinary functions */
static bool is_order(const char *s) {
    return is_same(s, "<") || is_same(s, "<=") || is_same(s, ">") || is_same(s, ">=");
}
/* A number that is written down takes the type around it. A type of somebody's own takes part if it says how a number becomes one:
   extend convert(as: Type[Money], x: Int) = ... */
static void as_number(L *l, const Node *at, Atom *a, Type *t) {
    if (a->type ? !is_num(a->type) || !promotes(l) : !a->text) return;
    if (!t || (t->kind != T_STRUCT && t->kind != T_CHOICE) || t->stands || is_text(t) ||
        !l->g->base)
        return;
    for (int real = a->type ? is_float(a->type) : a->kind == A_FLOAT; real < 2; real++) { /* 2 as an Int, or else as a Real */
        Type **arg = arena_get(l->g->keep, sizeof *arg);
        *arg = t;
        Type *as = make_struct(l, base_type(l, at, "Type"), arg, at);
        Block *now = l->out;
        int before = now->n;
        if (a->type && a->type != (real ? REAL : INT) && !widens(l, a->type, real ? REAL : INT)) continue;
        Atom v[2] = {of(let(l, at, O_MAKE, as, as, 0)->out), coerce(l, at, *a, real ? REAL : INT)};
        l->via = l->g->base;
        Atom r = call(l, at, "convert", v, NULL, 2, t, false);
        if (r.type == t) {
            *a = r;
            return;
        }
        l->out = now;
        now->n = before;
    }
}
static Atom arithmetic(L *l, const Node *n, const char *o, Atom a, Atom b, Type *want) {
    if (*o == '+' && n->kind == N_BINARY && (is_text(a.type)) != (is_text(b.type)))
        AT(l, n, "text grows only by more text; to put '%s' into it, write \"{%s}\"",
           show(l, n->kid[is_text(a.type) ? 2 : 1]), show(l, n->kid[is_text(a.type) ? 2 : 1]));
    if (n->kind == N_BINARY) {
        sure(l, n->kid[1], a);
        sure(l, n->kid[2], b);
    }
    if (special(a.type) || special(b.type)) {
        Atom xs[2] = {a, b};
        if (!a.type || !b.type) { /* x + 1: with a + for that, or else with the 1 made into what x is */
            Atom r = call(l, n, o, xs, NULL, 2, want, false);
            if (r.kind == A_VALUE || r.type) return r;
            as_number(l, n, &xs[!!a.type], a.type ? a.type : b.type);
        }
        if (a.type && b.type && is_num(a.type) != is_num(b.type) && promotes(l)) { /* z * n: with a longer n, or else with the n made into what z is */
            for (int way = 0; way < 2; way++) {
                l->widen = way;
                Atom r = call(l, n, o, xs, NULL, 2, want, false);
                l->widen = false;
                if (r.kind == A_VALUE || r.type) return r;
            }
            as_number(l, n, &xs[!is_num(a.type)], is_num(a.type) ? b.type : a.type);
        }
        return call(l, n, o, xs, NULL, 2, want, true);
    }
    Type *t = join(l, n, a, b, want);
    if (!is_num(t)) AT(l, n, "I don't know how to use '%s' on %s", o, type_text(l, t));
    if (*o == '/' && is_int(t) && n->kind == N_BINARY) { /* 7 / 2 is 3.5, and how often 2 goes into 7 is div(7, 2) */
        if (!promotes(l))
            AT(l, n, "'%s' divides whole numbers, and that gives a real one. How many times it goes in is div(%s, %s); for the real one write Real(%s) / Real(%s)", show(l, n),
               show(l, n->kid[1]), show(l, n->kid[2]), show(l, n->kid[1]), show(l, n->kid[2]));
        t = want && is_float(want) ? want : REAL;
    }
    a = coerce(l, n->kid[1], a, t);
    b = coerce(l, n->kid[2], b, t);
    Op op = *o == '+' ? O_ADD : *o == '-' ? O_SUB : *o == '*' ? O_MUL : *o == '/' ? O_DIV : O_MOD;
    if ((op == O_DIV || op == O_MOD) && is_int(t) && b.kind == A_INT && !b.i)
        AT(l, n, "'%s' always divides by zero", show(l, n));
    if (op == O_MOD && is_float(t)) AT(l, n, "'%%' works on whole numbers only");
    return op2(l, n, op, t, t, a, b);
}
/* x^k is x * x * ... for everything that has *, with a whole k. Only a real number can also have a real one. */
static bool asked(L *, const Node *, const char *, Atom *, int, Type *, Atom *);
static Atom power(L *l, const Node *n, Atom a, Atom b, Type *want) {
    bool whole_k = b.type ? is_int(b.type) : b.kind == A_INT;
    if (!special(a.type)) a = settle(l, n->kid[1], a, want ? want : b.type);
    if (b.kind == A_INT && !b.big && b.i >= 1 && b.i <= 64) { /* written out as products */
        Atom r = {0};
        bool have = false;
        for (int k = (int)b.i; k; k >>= 1) {
            if (k & 1) {
                if (have) r = arithmetic(l, n, "*", r, a, NULL);
                else r = a;
                have = true;
            }
            if (k > 1) a = arithmetic(l, n, "*", a, a, NULL);
        }
        return r;
    }
    if (is_int(a.type) && !whole_k && promotes(l)) a = coerce(l, n->kid[1], a, b.type ? b.type : REAL); /* 2^0.5 */
    if (b.type && is_float(a.type) && is_float(b.type) && promotes(l)) a = coerce(l, n->kid[1], a, wider(a.type, b.type));
    if (is_float(a.type)) {
        if (b.type && whole_k) b = op1(l, n->kid[2], O_FROM, a.type, a.type, b);
        return op2(l, n, O_POW, a.type, a.type, a, coerce(l, n->kid[2], b, a.type));
    }
    Atom both[2] = {a, b}, said;
    if (!whole_k && special(a.type) && asked(l, n, "pow", both, 2, NULL, &said)) return said; /* a complex number to the power of a real one */
    if (!whole_k)
        AT(l, n, "only a real number can have '%s' as its power; for %s it has to be a whole one", show(l, n->kid[2]),
           type_text(l, a.type));
    if (l->fn->proven) AT(l, n, "in proven code a power needs a fixed exponent from 1 to 64");
    Atom v[2] = {a, b.type == INT ? b : b.type ? op1(l, n->kid[2], O_FROM, INT, INT, b) : coerce(l, n->kid[2], b, INT)};
    l->via = l->g->base;
    return call(l, n, "powerof", v, NULL, 2, want, true);
}
/* Questions every type can be asked: same, before, hash, items, contains. Lily answers them part by part, and the file that made a
   type may answer for it: extend is_same(a: Set[T], b: Set[T]) = ... */
static bool asked(L *l, const Node *at, const char *s, Atom *v, int n, Type *want, Atom *out) {
    const Type *t = v[0].type;
    if (!t || (t->kind != T_STRUCT && t->kind != T_CHOICE) || t->calls || t->arrow || can_fail(t) || t == &ly_none ||
        !l->g->base || !defines(l->g, l->g->base, s, false))
        return false;
    Block *now = l->out;
    int before = now->n;
    const Node *handed = l->handed;
    l->handed = NULL;
    l->via = l->g->base;
    Atom r = call(l, at, s, v, NULL, n, want, false);
    l->handed = handed;
    if (r.kind == A_VALUE || r.type) {
        *out = r;
        return true;
    }
    l->out = now;
    now->n = before;
    return false;
}
/* A type that contains itself needs a function that calls itself: sameas(a, b) in the base library is just a == b. */
static bool by_itself(L *l, const Node *n, const char *s, Atom *v, int k, Type *want, Atom *out) {
    if (!v[0].type->loops) return false;
    if (l->within == v[0].type) {
        l->within = NULL;
        return false;
    }
    l->via = l->g->base;
    *out = call(l, n, s, v, NULL, k, want, true);
    return true;
}
static Atom same(L *, const Node *, Atom, Atom);
static Atom either_way(L *l, const Node *n, Atom a, Atom b) { /* a or b */
    return op1(l, n, O_NOT, FLAG, FLAG,
               op2(l, n, O_AND, FLAG, FLAG, op1(l, n, O_NOT, FLAG, FLAG, a), op1(l, n, O_NOT, FLAG, FLAG, b)));
}
typedef struct {
    const Node *at;
    Atom a, b;
    Value *r;
} Alike;
static void alike(L *l, void *p) {
    Alike *k = p;
    Atom i = of(l->loop->i);
    Atom s = same(l, k->at, op2(l, k->at, O_LOAD, NULL, k->a.type->elem, k->a, i),
                  op2(l, k->at, O_LOAD, NULL, k->b.type->elem, k->b, i));
    Block *o = l->out;
    when(l, k->at, op1(l, k->at, O_NOT, FLAG, FLAG, s));
    set(l, k->at, k->r, truth(false));
    emit(l, k->at, I_BREAK);
    l->out = o;
}
/* Are two values the same? Any type can be compared, part by part. */
static Atom same(L *l, const Node *n, Atom a, Atom b) {
    Type *t = a.type;
    Atom both[2] = {a, b}, said;
    if (asked(l, n, "same", both, 2, FLAG, &said) || by_itself(l, n, "sameas", both, 2, FLAG, &said)) return said;
    if (is_float(t) && l->loose) { /* a law of a claim that says rounding is allowed */
        Atom gap = op1(l, n, O_ABS, t, t, op2(l, n, O_SUB, t, t, a, b)),
             big = op2(l, n, O_MAX, t, t, op1(l, n, O_ABS, t, t, a), op1(l, n, O_ABS, t, t, b)),
             one = {.kind = A_FLOAT, .f = 1, .text = "1.0"},
             bit = {.kind = A_FLOAT, .f = t->kind == T_F32 ? 1e-5 : 1e-12, .text = t->kind == T_F32 ? "1e-5" : "1e-12"};
        return op2(l, n, O_LE, t, FLAG, gap,
                   op2(l, n, O_MUL, t, t, op2(l, n, O_MAX, t, t, big, coerce(l, n, one, t)), coerce(l, n, bit, t)));
    }
    if (is_num(t) || t == FLAG || is_text(t)) return op2(l, n, O_EQ, t, FLAG, a, b);
    if (t->kind == T_ARRAY) {
        Atom z = op1(l, n, O_SIZE, INT, INT, a),
             r = of(
                 let(l, n, O_COPY, FLAG, FLAG, 1, op2(l, n, O_EQ, INT, FLAG, z, op1(l, n, O_SIZE, INT, INT, b)))->out);
        r.v->var = true;
        Block *o = l->out;
        when(l, n, r);
        Alike k = {n, a, b, r.v};
        counted(l, n, NULL, coerce(l, n, whole(l, 0), INT), z, NULL, true, alike, &k);
        l->out = o;
        return r;
    }
    if (t->arrow || (t->kind == T_STRUCT && t->calls))
        AT(l, n, "I can't tell whether two functions are the same, so they cannot be compared");
    if (t->kind == T_STRUCT) {
        Atom r = truth(true);
        for (int i = 0; i < t->nfield; i++) {
            Atom q = same(l, n, get(l, n, a, i), get(l, n, b, i));
            r = i ? op2(l, n, O_AND, FLAG, FLAG, r, q) : q;
        }
        return r;
    }
    if (t->kind != T_CHOICE) AT(l, n, "I can't compare %s yet", type_text(l, t));
    Atom r = later(l, n, FLAG);
    Instr *x = match_on(l, n, a);
    Block *o = l->out;
    for (int i = 0; i < x->narm; i++) {
        Atom p = arm_begin(l, x, i);
        set(l, n, r.v, truth(false));
        Instr *y = match_on(l, n, b);
        Block *in = l->out;
        for (int k = 0; k < y->narm; k++) {
            Atom q = arm_begin(l, y, k);
            if (k == i) set(l, n, r.v, p.type == NOTHING ? truth(true) : same(l, n, p, q));
        }
        l->out = in;
    }
    l->out = o;
    l->dead = false;
    return r;
}
/* ---- which comes first */
static Atom ordered(L *, const Node *, Atom, Atom, bool sorting);
static void first_difference(L *l, void *p) {
    Alike *k = p;
    Atom i = of(l->loop->i), x = op2(l, k->at, O_LOAD, NULL, k->a.type->elem, k->a, i),
         y = op2(l, k->at, O_LOAD, NULL, k->b.type->elem, k->b, i);
    Block *o = l->out;
    for (int way = 0; way < 2; way++) {
        when(l, k->at, way ? ordered(l, k->at, y, x, true) : ordered(l, k->at, x, y, true));
        set(l, k->at, k->r, truth(!way));
        emit(l, k->at, I_BREAK);
        l->out = o;
    }
}
/* Does a come before b? sorting: also nan has a place then, at the end. */
static Atom ordered(L *l, const Node *n, Atom a, Atom b, bool sorting) {
    Type *t = a.type;
    if (is_float(t) && sorting)
        return either_way(l, n, op2(l, n, O_LT, t, FLAG, a, b),
                          op2(l, n, O_AND, FLAG, FLAG, op2(l, n, O_NE, t, FLAG, b, b), op2(l, n, O_EQ, t, FLAG, a, a)));
    if (is_num(t) || is_text(t)) return op2(l, n, O_LT, t, FLAG, a, b);
    if (t == FLAG) return op2(l, n, O_AND, FLAG, FLAG, op1(l, n, O_NOT, FLAG, FLAG, a), b);
    Atom v[2] = {a, b}, out;
    if (asked(l, n, "before", v, 2, FLAG, &out) || by_itself(l, n, "beforeas", v, 2, FLAG, &out)) return out;
    if (t->kind == T_ARRAY) { /* as words in a dictionary */
        Atom x = op1(l, n, O_SIZE, INT, INT, a), y = op1(l, n, O_SIZE, INT, INT, b),
             r = of(let(l, n, O_COPY, FLAG, FLAG, 1, op2(l, n, O_LT, INT, FLAG, x, y))->out);
        r.v->var = true;
        Alike k = {n, a, b, r.v};
        counted(l, n, NULL, coerce(l, n, whole(l, 0), INT), op2(l, n, O_MIN, INT, INT, x, y), NULL, true,
                first_difference, &k);
        return r;
    }
    if (is_tuple(t)) { /* the first part decides, and if those are the same, the next one */
        Atom r = {0};
        for (int i = t->nfield; i--;) {
            const Atom x = get(l, n, a, i), y = get(l, n, b, i), less = ordered(l, n, x, y, true);
            r = i == t->nfield - 1 ? less : either_way(l, n, less, op2(l, n, O_AND, FLAG, FLAG, same(l, n, x, y), r));
        }
        return r;
    }
    if (t->stands) {
        if (from_promise(l, n, "before", v, 2, &out) || from_promise(l, n, "<", v, 2, &out)) return out;
        not_promised(l, n, "<", v, 2);
    }
    AT(l, n, "%s has no order yet, so nobody can say which comes first. To give it one: (a: %s) < (b: %s) = ...",
       type_text(l, t), type_text(l, t), type_text(l, t));
}
/* ---- a number that is the same for values that are the same, so that they can be found again */
static const long long HASH_STEP = 0x5851F42D4C957F2D;
static Atom stir(L *l, const Node *n, Atom h, Atom more) {
    Type *t = &ly_type[T_U64];
    Atom a = op2(l, n, O_WMUL, t, t, op2(l, n, O_BXOR, t, t, h, more), coerce(l, n, whole(l, HASH_STEP), t));
    return op2(l, n, O_BXOR, t, t, a, op2(l, n, O_SHR, t, t, a, coerce(l, n, whole(l, 32), t)));
}
static Atom hash_of(L *, const Node *, Atom);
static void stir_one(L *l, void *p) {
    Alike *k = p;
    set(l, k->at, k->r,
        stir(l, k->at, of(k->r),
             hash_of(l, k->at, op2(l, k->at, O_LOAD, NULL, k->a.type->elem, k->a, of(l->loop->i)))));
}
static Atom hash_of(L *l, const Node *n, Atom a) {
    Type *t = a.type, *u = &ly_type[T_U64];
    Atom out, start = coerce(l, n, whole(l, t->nfield + 7), u);
    if (is_num(t) || t == FLAG || is_text(t)) return op1(l, n, O_HASH, t, u, a);
    if (asked(l, n, "hash", &a, 1, u, &out) || by_itself(l, n, "hashas", &a, 1, u, &out)) return out;
    if (t->kind == T_ARRAY) {
        Atom size = op1(l, n, O_SIZE, INT, INT, a),
             r = of(let(l, n, O_COPY, u, u, 1, op1(l, n, O_HASH, INT, u, size))->out);
        r.v->var = true;
        Alike k = {n, a, a, r.v};
        counted(l, n, NULL, coerce(l, n, whole(l, 0), INT), size, NULL, true, stir_one, &k);
        return r;
    }
    if (t->stands) return made_up(l, n, u); /* like ==, this works for everything */
    if (t->arrow || t->calls)
        AT(l, n, "a function has no hash, because nobody can tell whether two functions are the same");
    if (t->kind == T_STRUCT) {
        for (int i = 0; i < t->nfield; i++) start = stir(l, n, start, hash_of(l, n, get(l, n, a, i)));
        return start;
    }
    Atom r = later(l, n, u);
    Instr *x = match_on(l, n, a);
    Block *o = l->out;
    for (int i = 0; i < x->narm; i++) {
        Atom p = arm_begin(l, x, i), which = coerce(l, n, whole(l, i + 1), u);
        set(l, n, r.v, p.type == NOTHING ? which : stir(l, n, which, hash_of(l, n, p)));
    }
    l->out = o;
    l->dead = false;
    return r;
}

/* The conditions a type puts on its fields, as in value: Int where 0 <= value < 7 */
static Atom keeps_own(L *l, const Node *at, Atom a, const char **text) {
    Type *t = a.type;
    const Node *fs = t->def->kid[3]->kid[0];
    Space *was = enter(l->g, t->home);
    Bind *env = l->env;
    TypeBind *types = l->types;
    l->env = NULL;
    l->types = NULL;
    Atom r = truth(true);
    bool first = true;
    Buf b = {0};
    for (int i = 0; i < t->nfield; i++) bind_atom(l, t->field[i], get(l, at, a, i));
    for (int i = 0; i < t->nfield; i++)
        for (int k = 0; k < fs->kid[i]->kid[3]->n; k++) {
            const Node *w = fs->kid[i]->kid[3]->kid[k];
            if (layout_word(w, fs, false)) continue; /* settled while compiling */
            Atom c = condition(l, w);
            r = first ? c : op2(l, at, O_AND, FLAG, FLAG, r, c);
            buf_fmt(&b, first ? "" : ", ");
            node_show(&b, w);
            first = false;
        }
    *text = arena_text(l->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    l->env = env;
    l->types = types;
    enter(l->g, was);
    return r;
}
static Atom keeps(L *l, const Node *at, Atom a) {
    Atom r = truth(true);
    const char *s;
    if (a.type->arrow) return r;
    if (a.type->kind == T_CHOICE) {
        Atom v = later(l, at, FLAG);
        Instr *x = match_on(l, at, a);
        Block *o = l->out;
        for (int i = 0; i < x->narm; i++) {
            Atom p = arm_begin(l, x, i);
            set(l, at, v.v, p.type == NOTHING ? truth(true) : keeps(l, at, p));
        }
        l->out = o;
        l->dead = false;
        return v;
    }
    if (a.type->kind != T_STRUCT || a.type->loops) return r; /* what is inside a tree was checked when it was made */
    if (a.type->rules) r = keeps_own(l, at, a, &s);
    for (int i = 0; i < a.type->nfield; i++)
        if (a.type->ftype[i]->kind >= T_STRUCT) r = op2(l, at, O_AND, FLAG, FLAG, r, keeps(l, at, get(l, at, a, i)));
    return r;
}
/* A value that did not come from Lily, but from bytes, from C or from a program around this one, has passed none of the conditions of
   its type. So they are checked when it comes in, also inside of lists: nowhere else can a wrong value get into a type that refuses it. */
static bool has_rules(const Type *t) {
    if (is_list(t)) return has_rules(t->elem);
    if (t->kind != T_STRUCT || t->loops || t->calls) return false;
    bool any = t->rules;
    for (int i = 0; i < t->nfield && !any; i++) any = has_rules(t->ftype[i]);
    return any;
}
static void check_rules(L *l, const Node *at, Atom v, const char *from);
static void hold_rules(L *l, const Node *at, Atom v, const char *from, Value *held);
typedef struct {
    const Node *at;
    Atom list;
    const char *from;
    Value *held;
} Incoming;
static void check_one(L *l, void *p) {
    Incoming *k = p;
    hold_rules(l, k->at, op2(l, k->at, O_LOAD, NULL, k->list.type->elem, k->list, of(l->loop->i)), k->from, k->held);
}
static void check_rules(L *l, const Node *at, Atom v, const char *from) { hold_rules(l, at, v, from, NULL); }
/* held: a yes-or-no that becomes no if a condition does not hold. Without it the program stops there. */
static void hold_rules(L *l, const Node *at, Atom v, const char *from, Value *held) {
    Type *t = v.type;
    if (!t || !has_rules(t)) return;
    if (is_list(t)) {
        Incoming k = {at, v, from, held};
        counted(l, at, NULL, coerce(l, at, whole(l, 0), INT), op1(l, at, O_SIZE, INT, INT, v), NULL, true,
                check_one, &k);
        return;
    }
    const char *text;
    if (t->rules) {
        Atom ok = keeps_own(l, at, v, &text);
        if (held) set(l, at, held, op2(l, at, O_AND, FLAG, FLAG, of(held), ok));
        else
            act(l, at, I_CHECK,
                arena_fmt(l->ly->arena, "this %s comes from %s, and '%s' does not hold for it", type_text(l, t), from,
                          text),
                1, ok);
    }
    for (int i = 0; i < t->nfield; i++)
        if (has_rules(t->ftype[i])) hold_rules(l, at, get(l, at, v, i), from, held);
}
/* x == none asks whether something is there, so it is also the answer to the possibility that nothing is */
static Atom is_none(L *l, const Node *n, const Node *x) {
    Atom a = expr(l, x, NULL);
    if (!a.type || a.type->kind != T_CHOICE) return truth(a.type == &ly_none);
    Atom r = later(l, n, FLAG);
    Instr *m = match_on(l, n, a);
    Block *o = l->out;
    for (int i = 0; i < m->narm; i++) {
        arm_begin(l, m, i);
        set(l, n, r.v, truth(a.type->ftype[i] == &ly_none));
    }
    l->out = o;
    l->dead = false;
    return r;
}
static Atom compare(L *l, const Node *n) {
    const Node *ops = n->kid[0], *xs = n->kid[1];
    Atom r = {0};
    if (ops->n == 1 && is_same(ops->kid[0]->text, "in")) {
        const Node *over = xs->kid[1];
        if (over->kind != N_BINARY || strncmp(over->kid[0]->text, "..", 2)) { /* also 0..10 by 2 */ /* x in xs is contains(xs, x) */
            Atom v[2] = {expr(l, over, NULL), {0}};
            sure(l, over, v[0]);
            v[1] = expr(l, xs->kid[0], is_list(v[0].type) ? v[0].type->elem : NULL);
            sure(l, xs->kid[0], v[1]);
            l->via = l->g->base;
            return call(l, n, "contains", v, NULL, 2, FLAG, true);
        }
        Atom v = expr(l, xs->kid[0], NULL), a = expr(l, over->kid[1], v.type), b = expr(l, over->kid[2], v.type);
        Type *t = join(l, n, v, a.type ? a : b, NULL);
        v = coerce(l, xs->kid[0], v, t);
        Atom lo = op2(l, n, O_LE, t, FLAG, coerce(l, over->kid[1], a, t), v),
             hi = op2(l, n, over->kid[0]->text[2] ? O_LT : O_LE, t, FLAG, v, coerce(l, over->kid[2], b, t));
        return op2(l, n, O_AND, FLAG, FLAG, lo, hi);
    }
    const bool equal = is_same(ops->kid[0]->text, "=="), none = is_name(xs->kid[1], "none");
    if (ops->n == 1 && (equal || is_same(ops->kid[0]->text, "!=")) && (none || is_name(xs->kid[0], "none")) && !find(l->env, "none")) {
        r = is_none(l, n, xs->kid[!none]);
        return equal ? r : op1(l, n, O_NOT, FLAG, FLAG, r);
    }
    Atom *v = arena_get(l->ly->arena, (size_t)xs->n * sizeof *v);
    Atom typed = {.kind = A_INT};
    for (int i = 0; i < xs->n; i++) {
        v[i] = expr(l, xs->kid[i], NULL);
        sure(l, xs->kid[i], v[i]);
        if (v[i].type) {
            if (typed.type && typed.type != v[i].type && typed.type->kind == T_CHOICE && accepts(typed.type, v[i].type))
                continue;
            Type *more = typed.type ? both_are(l, typed.type, v[i].type, n) : NULL;
            if (more && more != typed.type && more != v[i].type) {
                typed.type = more;
                continue;
            }
            if (more && more == v[i].type) typed.type = more;
            if (more && is_num(more)) continue;
            if (typed.type && typed.type != v[i].type &&
                !(v[i].type->kind == T_CHOICE && accepts(v[i].type, typed.type)))
                AT(l, n,
                   typed.type->kind >= T_STRUCT && v[i].type->kind >= T_STRUCT && !is_text(typed.type) &&
                           !is_text(v[i].type)
                       ? "'%s' compares %s with %s, which are two different types; if both belong to one choice, say "
                         "so where the first gets its name, as in d: Door = ..."
                       : "'%s' mixes %s and %s; convert one of them, so everyone can see it",
                   show(l, n), type_text(l, typed.type), type_text(l, v[i].type));
            typed = v[i];
        } else if (!typed.type && v[i].kind == A_FLOAT) typed.kind = A_FLOAT;
    }
    Type *t = natural(typed);
    for (int i = 0; i < xs->n && is_int(t) && promotes(l); i++) /* n < 2.5 */
        if (!v[i].type && v[i].kind == A_FLOAT) t = REAL;
    for (int i = 0; i < xs->n; i++) as_number(l, xs->kid[i], &v[i], t);
    for (int i = 0; i < xs->n; i++) v[i] = coerce(l, xs->kid[i], v[i], t);
    for (int i = 0; i < ops->n; i++) {
        const char *o = ops->kid[i]->text;
        Op op = is_same(o, "==")   ? O_EQ
                : is_same(o, "!=") ? O_NE
                : is_same(o, "<")  ? O_LT
                : is_same(o, "<=") ? O_LE
                : is_same(o, ">")  ? O_GT
                                   : O_GE;
        if (is_same(o, "in")) AT(l, n, "'in' cannot be chained");
        if (op == O_EQ || op == O_NE) {
            Atom c = same(l, n, v[i], v[i + 1]);
            if (op == O_NE) c = op1(l, n, O_NOT, FLAG, FLAG, c);
            r = i ? op2(l, n, O_AND, FLAG, FLAG, r, c) : c;
            continue;
        }
        bool turned = op == O_GT || op == O_LE;
        Atom c = is_num(t) || is_text(t) ? op2(l, n, op, t, FLAG, v[i], v[i + 1])
                                           : ordered(l, n, turned ? v[i + 1] : v[i], turned ? v[i] : v[i + 1], false);
        if (!is_num(t) && !is_text(t) && (op == O_LE || op == O_GE)) c = op1(l, n, O_NOT, FLAG, FLAG, c);
        r = i ? op2(l, n, O_AND, FLAG, FLAG, r, c) : c;
    }
    return r;
}
static Atom logic(L *l, const Node *n) { /* the right side runs only when it matters */
    bool both = n->kid[0]->text[0] == 'a';
    Atom a = condition(l, n->kid[1]);
    Instr *x = let(l, n, O_COPY, FLAG, FLAG, 1, a);
    Value *v = x->out;
    v->var = true;
    Atom go = both ? a : op1(l, n, O_NOT, FLAG, FLAG, a);
    Block *o = l->out, *b = new_block(l);
    l->out = b;
    set(l, n, v, condition(l, n->kid[2]));
    l->out = o;
    Instr *c = emit(l, n, I_IF);
    c->arg = arena_get(l->ly->arena, sizeof(Atom));
    c->arg[0] = go;
    c->narg = 1;
    c->yes = b;
    return of(v);
}
