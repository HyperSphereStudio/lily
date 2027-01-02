/* A part of lower.c. Ranges: a..b and a..<b, also with `by`. In a loop a range is never made: what stays is a counter, the last number and the
   step, and those that are written down as numbers need no register either. Anywhere else it is a small value, a Range or a Spaced of the
   base library, and everything that a range can do is written there. */

typedef struct {
    const Node *from, *to, *by; /* by: NULL if it is not said */
    bool with;                  /* is the end a part of it? */
} Span;
static bool is_range(const Node *n, Span *s) {
    Span own;
    if (!s) s = &own;
    s->by = NULL;
    if (n->kind == N_BINARY && is_same(n->kid[0]->text, "by")) {
        s->by = n->kid[2];
        n = n->kid[1];
    }
    if (n->kind != N_BINARY || (!is_same(n->kid[0]->text, "..") && !is_same(n->kid[0]->text, "..<"))) return false;
    s->from = n->kid[1];
    s->to = n->kid[2];
    s->with = !n->kid[0]->text[2];
    return true;
}
static bool in_base(const L *l, const Type *t, const char *s) {
    const TypeDef *d = t && t->kind == T_STRUCT ? def_of(t) : NULL;
    return d && l->g->base && d == type_in(l->g->base, s);
}
/* 5 or -5: then it is clear while compiling where a range goes, and a mistake can be told */
static bool written_down(const Node *n) {
    if (n->kind == N_UNARY && is_same(n->kid[0]->text, "-")) n = n->kid[1];
    return n->kind == N_NUM;
}
static void counts(L *l, const Node *n, const Span *s, Atom from, Atom to, Atom by, Type *t) {
    if (!is_num(t)) AT(l, n, "a range goes from one number to another, and '%s' is %s", show(l, s->from), type_text(l, t));
    const Node *const cut = s->to->kind == N_BINARY && is_same(s->to->kid[0]->text, "/") ? s->to : NULL;
    if (is_float(t) && !s->by && cut && from.kind == A_INT)
        AT(l, n, "'%s' is a real number, and this counts with whole ones; write div(%s, %s)", show(l, cut), show(l, cut->kid[1]), show(l, cut->kid[2]));
    if (is_float(t) && !s->by)
        AT(l, n, "between real numbers a range has to know how far each step goes, as in %s by 0.1. For a number of values that lie "
                 "equally far apart, write spaced(%s, %s, 11)", show(l, n), show(l, s->from), show(l, s->to));
    if (s->by && !by.type && by.f == 0) AT(l, s->by, "a step of 0 never gets anywhere");
    if (!written_down(s->from) || !written_down(s->to) || (s->by && !written_down(s->by))) return;
    const bool down = s->by && by.f < 0;
    if (down ? from.f >= to.f : from.f <= to.f) return;
    if (down) AT(l, n, "there is nothing in %s, because a step below 0 counts down; to count up, write %s%s%s by %s", show(l, n), show(l, s->from),
                 s->with ? ".." : "..<", show(l, s->to), by.text + 1);
    AT(l, n, "there is nothing in %s, because it counts up; to count down, write %s%s%s by -%s", show(l, n), show(l, s->from),
       s->with ? ".." : "..<", show(l, s->to), s->by ? show(l, s->by) : "1");
}
/* What the numbers of a range have in common. v: from, to and by, as they were read */
static Type *span_type(L *l, const Node *n, const Span *s, Atom *v, Type *like) {
    v[0] = expr(l, s->from, like);
    v[1] = expr(l, s->to, like);
    v[2] = s->by ? expr(l, s->by, like) : whole(l, 1);
    Type *t = join(l, s->by ? n->kid[1] : n, v[0], v[1], like);
    if (s->by && (v[2].type || (!v[0].type && !v[1].type)))
        t = join(l, s->by, v[0].type || (!v[1].type && v[0].kind == A_FLOAT) ? v[0] : v[1], v[2], like);
    counts(l, n, s, v[0], v[1], v[2], t);
    return t;
}
static Node *ask_base(L *l, const Node *at, const char *f, Node *args) {
    return node_new(l->ly, N_CALL, at->line, at->col, 2,
                    node_new(l->ly, N_NAME, at->line, at->col, 2, node_str(l->ly, f, at->line, at->col),
                             node_str(l->ly, "base", at->line, at->col)),
                    args);
}
/* A range as a value: stepped(from, to, by, with) in the base library. If all of it is written down, that runs now and not later. */
static Atom made_range(L *l, const Node *n, const Span *s, Atom *v, Type *t) {
    const Node *at[3] = {s->from, s->to, s->by ? s->by : n};
    Node *args = node_new(l->ly, N_LIST, n->line, n->col, 0);
    bool known = t == INT || t == REAL;
    for (int i = 0; i < 3; i++) {
        known = known && (written_down(at[i]) || (i == 2 && !s->by));
        v[i] = coerce(l, at[i], v[i], t);
        if (!known) continue;
        const char *k = arena_fmt(l->ly->arena, "%s", v[i].text);
        node_add(l->ly, args, node_new(l->ly, N_CALL, n->line, n->col, 2, node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, type_said(t), n->line, n->col)),
                                       node_new(l->ly, N_LIST, n->line, n->col, 1, *k == '-'
                                           ? node_new(l->ly, N_UNARY, n->line, n->col, 2, node_str(l->ly, "-", n->line, n->col), node_new(l->ly, N_NUM, n->line, n->col, 1, node_str(l->ly, k + 1, n->line, n->col)))
                                           : node_new(l->ly, N_NUM, n->line, n->col, 1, node_str(l->ly, k, n->line, n->col)))));
    }
    if (known) {
        node_add(l->ly, args, node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, s->with ? "true" : "false", n->line, n->col)));
        return as_core(l, n, work_out(l, n, ask_base(l, n, "stepped", args), NULL, NULL));
    }
    v[3] = truth(s->with);
    l->via = l->g->base;
    return call(l, n, "stepped", v, NULL, 4, NULL, true);
}
static Atom range_value(L *l, const Node *n, Type *want) {
    Span s;
    is_range(n, &s);
    if (l->fn->proven) AT(l, n, "proven code can use a range only in 'for' and after 'in'");
    Type *like = in_base(l, want, "Range") || in_base(l, want, "Spaced") ? want->arg[0] : NULL;
    Atom v[4];
    Type *t = span_type(l, n, &s, v, like);
    return made_range(l, n, &s, v, t);
}
/* The parts of a range. One that was just made from known parts is not needed any more. */
static void parts_of(L *l, const Node *at, Atom r, Atom *v) {
    Instr *last = l->out->n ? l->out->at[l->out->n - 1] : NULL;
    if (last && last->kind == I_LET && last->op == O_MAKE && last->out == r.v) {
        memcpy(v, last->arg, (size_t)last->narg * sizeof *v);
        l->out->n--;
        names_drop(&l->names, r.v->name);
        return;
    }
    for (int i = 0; i < r.type->nfield; i++) v[i] = get(l, at, r, i);
}
static Atom kept(L *l, const Node *at, Atom a) { /* the range is fixed before the loop starts */
    return a.kind == A_VALUE && a.v->var ? of(let(l, at, O_COPY, a.type, a.type, 1, a)->out) : a;
}
/* From `first` to `last`, which is exactly the last number there is. So a pass needs one comparison, for both directions, and never counts
   further than it has to: 250..255 works for a u8. some: NULL if it is sure that there is a first one. */
static void walk(L *l, const Node *at, const char *name, Atom first, Atom last, Atom by, bool down, const Atom *some, const Node *where,
                 bool many, Each each, void *data) {
    Block *out = l->out;
    Bind *env = l->env;
    if (some) when(l, at, *some);
    Value *i = let(l, at, O_COPY, first.type, first.type, 1, first)->out;
    i->var = true;
    rename_value(l, i, name);
    bind(l, name, i, true);
    Instr *x = emit(l, at, I_LOOP);
    l->out = x->yes = new_block(l);
    Counter c = {l->loop, i, last, by, down, true, many};
    l->loop = &c;
    if (where) facts(l, x, where);
    each(l, data);
    step(l, at, &c);
    l->loop = c.up;
    l->out = out;
    l->dead = false;
    l->env = env;
}
/* for x in 0.0..1.0 by 0.1: the passes are counted, and x comes from that count. Adding up the steps would add up their mistakes too. */
typedef struct {
    Nest *next;
    const Node *name, *at, *where;
    Atom first, last, by, parts, end;
    bool exact; /* does the last pass come out as `last` by itself? */
} Evenly;
static bool is_just(Atom a, double x) { return a.kind != A_VALUE && a.f == x; }
static void evenly(L *l, void *p) {
    const Evenly *e = p;
    Type *t = e->first.type;
    Atom k = of(l->loop->i), x = op1(l, e->at, O_FROM, t, t, k);
    if (!is_just(e->by, 1)) x = op2(l, e->at, O_MUL, t, t, x, e->by);
    if (!is_just(e->parts, 1)) x = op2(l, e->at, O_DIV, t, t, x, e->parts);
    if (!is_just(e->first, 0) || e->by.kind == A_VALUE || e->by.f < 0) x = op2(l, e->at, O_ADD, t, t, e->first, x); /* 0.0 + -0.0 is 0.0 */
    if (!e->exact) {
        Value *v = let(l, e->at, O_COPY, t, t, 1, x)->out;
        v->var = true;
        Block *o = l->out;
        when(l, e->at, op2(l, e->at, O_EQ, k.type, FLAG, k, e->end));
        set(l, e->at, v, e->last);
        l->out = o;
        x = of(let(l, e->at, O_COPY, t, t, 1, of(v))->out);
    }
    if (!is_name(e->name, "_")) define(l, e->name, str(e->name), x, false);
    if (e->where) facts(l, NULL, e->where);
    inner(l, e->next);
}
static bool comes_out(const Evenly *e, double end) {
    if (e->first.kind == A_VALUE || e->last.kind == A_VALUE || e->by.kind == A_VALUE || e->parts.kind == A_VALUE) return false;
    if (e->first.type->kind == T_F64) {
        volatile double x = end * e->by.f;
        x /= e->parts.f;
        x += e->first.f;
        return x == e->last.f;
    }
    return false;
}
static void walk_value(L *l, const Node *at, const Node *name, Atom r, Nest *next, const Node *where, bool many) {
    if (name->kind != N_NAME) AT(l, name, "a range gives one number for each pass, so it needs one name");
    Atom v[8];
    if (in_base(l, r.type, "Range")) {
        parts_of(l, at, r, v);
        Atom up = op2(l, at, O_GT, v[2].type, FLAG, v[2], coerce(l, at, whole(l, 0), v[2].type)),
             order = op2(l, at, O_LE, v[0].type, FLAG, v[0], v[1]), some = op2(l, at, O_EQ, FLAG, FLAG, up, order);
        walk(l, at, str(name), v[0], v[1], v[2], false, &some, where, many, inner, next);
        return;
    }
    parts_of(l, at, r, v);
    Evenly e = {next, name, at, where, v[0], v[1], v[2], v[3], {0}, false};
    if (v[4].kind == A_VALUE) e.end = op2(l, at, O_SUB, v[4].type, v[4].type, v[4], coerce(l, at, whole(l, 1), v[4].type));
    else {
        e.end = coerce(l, at, whole(l, v[4].i - 1), v[4].type);
        e.exact = v[4].i < 1 || comes_out(&e, (double)(v[4].i - 1));
    }
    counted(l, at, NULL, coerce(l, at, whole(l, 0), v[4].type), v[4], NULL, many, evenly, &e);
}
static bool walks(L *l, const Node *loop, const Node *name, const Node *over, Nest *next, const Node *where, bool many) {
    Span s;
    if (!is_range(over, &s)) return false;
    if (name->kind != N_NAME) AT(l, name, "a range gives one number for each pass, so it needs one name");
    Atom v[5];
    Type *t = span_type(l, over, &s, v, NULL);
    if (l->fn->proven && (s.by || s.with)) AT(l, over, "a proven 'for' needs a range such as 0..<n");
    const bool down = v[2].kind != A_VALUE && v[2].i < 0 && !v[2].big;
    if (is_float(t) || v[2].kind == A_VALUE) {
        walk_value(l, over, name, made_range(l, over, &s, v, t), next, where, many);
        return true;
    }
    Atom a = v[0], b = v[1], by = v[2];
    if (!s.with && is_just(by, 1)) {
        counted(l, loop, str(name), a, b, where, many, inner, next);
        return true;
    }
    a = kept(l, over, coerce(l, over, a, t));
    b = kept(l, over, coerce(l, over, b, t));
    const Atom by_how_much = coerce(l, s.by ? s.by : over, down ? whole(l, -by.i) : by, t);
    if (written_down(s.from) && written_down(s.to) && !a.big && !b.big) { /* the last one is known now */
        const uint64_t far = down ? (uint64_t)a.i - (uint64_t)b.i : (uint64_t)b.i - (uint64_t)a.i, m = (uint64_t)by_how_much.i;
        if (s.with || far) {
            const int64_t way = (int64_t)((far - !s.with) / m * m);
            walk(l, over, str(name), a, coerce(l, over, whole(l, down ? a.i - way : a.i + way), t), by_how_much, down, NULL, where, many, inner, next);
            return true;
        }
    }
    const Atom some = op2(l, over, down ? (s.with ? O_GE : O_GT) : s.with ? O_LE : O_LT, t, FLAG, a, b);
    Block *out = l->out;
    when(l, over, some);
    if (by_how_much.i != 1) {
        v[0] = a, v[1] = b, v[2] = by_how_much, v[3] = truth(down), v[4] = truth(s.with);
        l->via = l->g->base;
        b = call(l, over, "reach", v, NULL, 5, t, true);
    } else if (!s.with) b = op2(l, over, down ? O_ADD : O_SUB, t, t, b, by_how_much);
    walk(l, over, str(name), a, b, by_how_much, down, NULL, where, many, inner, next);
    l->out = out;
    l->dead = false;
    return true;
}
/* Inside of xs[...], `first` and `last` are the places of the first and the last one. */
static bool says(const Node *n, const char *which) {
    if (n->kind == N_NAME) return n->n == 1 && is_same(str(n), which);
    if (n->kind == N_INDEX) return says(n->kid[0], which); /* what is in there speaks of another list */
    if (n->kind == N_QUOTE) return false;
    for (int i = n->kind == N_NAMED || ((n->kind == N_CALL || n->kind == N_EACH) && n->kid[0]->kind == N_NAME); i < n->n; i++)
        if (says(n->kid[i], which)) return true;
    return false;
}
static bool says_last(const Node *n) { return says(n, "last") || says(n, "first"); }
/* The name stays until the caller puts l->env back. which: the how-manieth of `many` places this is */
static void say_last(L *l, const Node *n, Atom xs, int which, int many) {
    const Bind *b = find(l->env, "first");
    if (says(n, "first") && (!b || b->ours)) {
        bind_atom(l, "first", coerce(l, n, whole(l, 0), l->fn->proven ? &ly_type[T_I32] : INT));
        l->env->ours = true;
    }
    if (!says(n, "last")) return;
    b = find(l->env, "last");
    if (b && !b->ours) return;
    const int shape = xs.type && xs.type->kind == T_STRUCT ? field_of(xs.type, "shape") : -1;
    Atom z;
    if (is_tuple(xs.type)) {
        bind_atom(l, "last", coerce(l, n, whole(l, xs.type->nfield - 1), INT));
        l->env->ours = true;
        return;
    }
    if (is_list(xs.type)) z = size_of(l, n, xs);
    else if (in_base(l, xs.type, "Array")) z = many == 1 ? size_of(l, n, cells_of(l, n, xs)) : get(l, n, shape_of(l, n, xs), which);
    else if (shape >= 0 && is_list(xs.type->ftype[shape]) && (many > 1 || field_of(xs.type, "data") >= 0))
        z = op2(l, n, O_LOAD, NULL, INT, get(l, n, xs, shape), coerce(l, n, whole(l, which), INT));
    else {
        l->via = l->g->base;
        z = call(l, n, "length", &xs, NULL, 1, INT, true);
    }
    z = op2(l, n, O_SUB, z.type, z.type, z, coerce(l, n, whole(l, 1), z.type));
    bind_atom(l, "last", z);
    l->env->ours = true;
}
/* Does somebody say what x[i] is for this type, as in extend at(x: Mine, i) = ...? */
static bool says_at(L *l, Type *t, int places) {
    bool somebody = false;
    for (const Def *d = defs_of(l->g, "at"); d && !somebody; d = d->next) {
        bool var;
        const Node *p = is_same(d->name, "at") && d->home == l->g->base && d->nparam == places + 1 ? pattern(d->params->kid[0], &var) : NULL;
        if (!p) continue;
        Space *here = enter(l->g, d->from);
        TypeBind *e = d->types;
        somebody = fits(l, p, t, &e) >= 0;
        enter(l->g, here);
    }
    return somebody;
}
/* xs[2..<5], xs[last..0 by -1]: a part of a list or a text, as a copy. Of a type with an at it is the list for i in range: x[i] */
static Atom part_of(L *l, const Node *n, Atom xs, Type *want) {
    const Node *range = n->kid[1]->kid[0];
    Span s;
    is_range(range, &s);
    const bool range_of_base = in_base(l, xs.type, "Range") || in_base(l, xs.type, "Spaced"); /* a part of a range is a range */
    const bool own = xs.type && xs.type->kind == T_STRUCT && !range_of_base && says_at(l, xs.type, 1);
    if (!own && !is_text(xs.type) && !is_list(xs.type) && !range_of_base)
        AT(l, range, "a range takes a part of a list or of a text, and '%s' is %s", show(l, n->kid[0]),
           type_text(l, xs.type));
    Bind *env = l->env;
    say_last(l, range, xs, 0, 1);
    Atom v[3] = {xs};
    if (s.by || own) v[1] = range_value(l, range, NULL);
    else { /* without steps, two places say it all */
        v[1] = index_atom(l, s.from, xs);
        v[2] = index_atom(l, s.to, xs);
        if (s.with) v[2] = op2(l, s.to, O_ADD, INT, INT, v[2], coerce(l, s.to, whole(l, 1), INT));
    }
    l->env = env;
    l->via = l->g->base;
    return call(l, n, own ? "eachat" : "slice", v, NULL, s.by || own ? 2 : 3, want, true);
}
