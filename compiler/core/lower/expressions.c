/* A part of lower.c. One case for each kind of expression. */

/* ---- expressions */
/* xs[1..], xs[2..<5], xs[..3]: a part of a list or a text, as a copy. It is written out as part(xs, from, to), where `last` is size(xs) - 1. */
static Node *without_last(L *l, const Node *n, const Node *size) {
    if (is_name(n, "last") && !find(l->env, "last"))
        return node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "-", n->line, n->col), size,
                        node_new(l->ly, N_NUM, n->line, n->col, 1, node_str(l->ly, "1", n->line, n->col)));
    if (n->kind != N_BINARY) return (Node *)n;
    return node_new(l->ly, N_BINARY, n->line, n->col, 3, n->kid[0], without_last(l, n->kid[1], size),
                    without_last(l, n->kid[2], size));
}
static Node *ask_base(L *l, const Node *at, const char *f, Node *args) {
    return node_new(l->ly, N_CALL, at->line, at->col, 2,
                    node_new(l->ly, N_NAME, at->line, at->col, 2, node_str(l->ly, f, at->line, at->col),
                             node_str(l->ly, "base", at->line, at->col)),
                    args);
}
static bool is_range(const Node *n) {
    return n->kind == N_BINARY && (is_same(n->kid[0]->text, "..") || is_same(n->kid[0]->text, "..<"));
}
static Atom part_of(L *l, const Node *n, Atom xs, Type *want) {
    Ly *ly = l->ly;
    const Node *range = n->kid[1]->kid[0];
    int line = n->line, col = n->col;
    if (!is_text(xs.type) && !is_list(xs.type))
        AT(l, range, "a range takes a part of a list or of a text, and '%s' is %s", show(l, n->kid[0]),
           type_text(l, xs.type));
    Bind *env = l->env;
    const char *s = arena_fmt(ly->arena, " all of %d", l->temps++);
    bind_atom(l, s, xs);
    Node *all = node_new(ly, N_NAME, line, col, 1, node_str(ly, s, line, col));
    Node *size = ask_base(l, n, "size", node_new(ly, N_LIST, line, col, 1, all));
    Node *to = without_last(l, range->kid[2], size);
    if (!range->kid[0]->text[2])
        to = node_new(ly, N_BINARY, line, col, 3, node_str(ly, "+", line, col), to,
                      node_new(ly, N_NUM, line, col, 1, node_str(ly, "1", line, col)));
    Atom r = expr(
        l, ask_base(l, n, "part", node_new(ly, N_LIST, line, col, 3, all, without_last(l, range->kid[1], size), to)),
        want);
    l->env = env;
    return r;
}
/* x[i] for a type whose file says extend at(x: Mine, i: Int) = ... */
static bool at_place(L *l, const Node *n, Atom xs, Type *want, Atom *out) {
    Ly *ly = l->ly;
    const Node *args = n->kid[1];
    Bind *env = l->env;
    const char *s = arena_fmt(ly->arena, " all of %d", l->temps++);
    bind_atom(l, s, xs);
    Node *all = node_new(ly, N_NAME, n->line, n->col, 1, node_str(ly, s, n->line, n->col));
    Node *size = ask_base(l, n, "size", node_new(ly, N_LIST, n->line, n->col, 1, all));
    Atom v[9] = {xs};
    Block *now = l->out;
    int before = now->n;
    bool found = false;
    if (args->n <= 8 && takes_as_many(l->g, l->g->base, "at", args->n + 1)) {
        bool somebody = can_be_several(xs.type);
        for (const Def *d = defs_of(l->g, "at"); d && !somebody; d = d->next) { /* before the places are worked out */
            bool var;
            const Node *p = is_same(d->name, "at") && d->home == l->g->base && d->nparam == args->n + 1
                                ? pattern(d->params->kid[0], &var)
                                : NULL;
            if (!p) continue;
            Space *here = enter(l->g, d->from);
            TypeBind *e = d->types;
            somebody = fits(l, p, xs.type, &e) >= 0;
            enter(l->g, here);
        }
        for (int i = 0; somebody && i < args->n; i++) v[i + 1] = expr(l, without_last(l, args->kid[i], size), NULL);
        found = somebody && asked(l, n, "at", v, args->n + 1, want, out);
    }
    if (!found) {
        l->out = now;
        now->n = before;
    }
    l->env = env;
    return found;
}
static Atom expr_inner(L *l, const Node *n, Type *want) {
    switch (n->kind) {
    case N_NUM: return number(l, n);
    case N_NAME: {
        Type *was = l->asked;
        l->asked = want;
        Atom a = name(l, n);
        l->asked = was;
        return a;
    }
    case N_TEXT: {
        const char *s = str(n);
        if (!has_values(s)) return text_atom(l, n, arena_text(l->ly->arena, s + 1, strlen(s) - 2));
        if (l->fn->proven) AT(l, n, "proven code can't build text yet");
        Pieces p = {0};
        pieces_of(l, &p, n);
        emit(l, n, I_GATHER);
        for (int i = 0; i < p.n; i++)
            if (p.at[i].raw) write_text(l, n, p.at[i].raw);
            else write_value(l, n, p.at[i].a);
        return of(let(l, n, O_WRITTEN, ly_text, ly_text, 0)->out);
    }
    case N_QUANTITY: AT(l, n, "I can't work with units yet, such as '%s'", show(l, n));
    case N_UNARY: {
        const char *o = str(n)[0] ? n->kid[0]->text : "";
        if (is_same(o, "try")) {
            bool any;
            Atom a = covered(l, n->kid[1], want, &any);
            if (!any && !l->generic) AT(l, n, "good news: nothing here can fail, so you can drop the 'try'");
            return a;
        }
        if (is_same(o, "var")) AT(l, n, "'var' goes in front of something that is handed to a function to be changed");
        if (!is_same(o, "-")) AT(l, n, "I can't do '%s' here yet", o);
        Atom a = expr(l, n->kid[1], want);
        sure(l, n->kid[1], a);
        if (!a.type) {
            if (a.kind == A_INT) {
                if (a.big && a.i != INT64_MIN)
                    AT(l, n, "-%s is smaller than any whole number I have; the largest kind is i64", a.text);
                a.big = !a.big && a.i == INT64_MIN;
                a.i = (int64_t)(0 - (uint64_t)a.i);
            }
            a.f = -a.f;
            a.text = a.text[0] == '-' ? a.text + 1 : arena_fmt(l->ly->arena, "-%s", a.text);
            return a;
        }
        if (special(a.type)) return call(l, n, "negative", &a, NULL, 1, want, true);
        if (!is_num(a.type) || (is_int(a.type) && !is_signed(a.type)))
            AT(l, n, "%s has no negative values", type_text(l, a.type));
        return op1(l, n, O_NEG, a.type, a.type, a);
    }
    case N_NOT: return op1(l, n, O_NOT, FLAG, FLAG, condition(l, n->kid[0]));
    case N_COMPARE: return compare(l, n);
    case N_BINARY: {
        const char *o = n->kid[0]->text;
        if (is_same(o, "and") || is_same(o, "or")) return logic(l, n);
        if (is_same(o, "|>")) { /* x |> f(y) means f(x, y) */
            const Node *f = n->kid[2];
            Node *args = node_new(l->ly, N_LIST, n->line, n->col, 1, n->kid[1]);
            if (f->kind == N_CALL) {
                for (int i = 0; i < f->kid[1]->n; i++) node_add(l->ly, args, f->kid[1]->kid[i]);
                f = f->kid[0];
            }
            return expr(l, node_new(l->ly, N_CALL, n->line, n->col, 2, f, args), want);
        }
        if (strlen(o) != 1) AT(l, n, "I can't do '%s' here yet", o);
        bool num = want && is_num(want);
        Atom a = expr(l, n->kid[1], num ? want : NULL), b = expr(l, n->kid[2], num && *o != '^' ? want : NULL);
        if (a.type == NOTHING || b.type == NOTHING) AT(l, n, "'%s' uses something that gives no value", show(l, n));
        return *o == '^' ? power(l, n, a, b, num ? want : NULL) : arithmetic(l, n, o, a, b, want);
    }
    case N_CALL: return call_node(l, n, want);
    case N_INDEX: {
        Atom gave;
        l->g->line = n->line;
        if (n->kid[0]->kind == N_NAME && n->kid[1]->n == 1 && n->kid[1]->kid[0]->kind == N_OPERATOR) {
            l->asked = want;
            bool given = from_conditions(l, str(n->kid[0]), str(n->kid[1]->kid[0]), &gave);
            l->asked = NULL;
            if (given) return gave;
            AT(l, n, "nothing here promises '%s'; say it with where, as in where Monoid[T, +]", show(l, n));
        }
        Atom xs = expr(l, n->kid[0], NULL);
        sure(l, n->kid[0], xs);
        if (n->kid[1]->n == 1 && is_range(n->kid[1]->kid[0])) return part_of(l, n, xs, want);
        Atom got;
        if (xs.type && (xs.type->kind == T_STRUCT || can_be_several(xs.type)) && at_place(l, n, xs, want, &got))
            return got;
        if (xs.type && xs.type->kind == T_STRUCT) {
            Atom i = placed(l, n, xs, n->kid[1]);
            Atom data = get(l, n, xs, field_of(xs.type, "data"));
            got = op2(l, n, O_LOAD, NULL, data.type->elem, data, i);
            l->out->at[l->out->n - 1]->slot = 1; /* what the list inside has is not what the reader asked about */
            return got;
        }
        if (is_text(xs.type)) array(l, n->kid[0]);
        if (!is_list(xs.type)) AT(l, n, "'%s' is not a list, and only a list works here", show(l, n->kid[0]));
        if (n->kid[1]->n != 1) AT(l, n, "a list has one dimension; a Grid can have more");
        return op2(l, n, O_LOAD, NULL, xs.type->elem, xs, index_atom(l, n->kid[1]->kid[0], xs));
    }
    case N_FIELD: {
        if (asks_context(l, n) && !elsewhere_said(l, n)) return fact_atom(l, n);
        Space *from = n->kid[0]->kind == N_NAME && !find(l->env, str(n->kid[0])) ? place_of(l->g, n) : NULL;
        if (from) {
            const char *s = n->kid[1]->text;
            Bind *c = find(from->consts, s);
            if (c && c->shared) return known_value(l, n, c, from);
            TypeDef *d = named_type(l, n);
            if (d && !d->nparam) {
                Type *k = make_struct(l, d, NULL, n);
                if (k->kind == T_STRUCT && !k->nfield) return of(let(l, n, O_MAKE, k, k, 0)->out);
            }
            if (defines(l->g, from, s, true)) return function_value(l, n, s, from);
            AT(l, n, c ? "%s keeps '%s' to itself" : "I can't find a public value in %s named '%s'", from->unit->name,
               s);
        }
        Atom a = expr(l, n->kid[0], NULL);
        sure(l, n->kid[0], a);
        const char *s = n->kid[1]->text;
        int i = field_of(a.type, s);
        if (i >= 0) return get(l, n, a, i);
        bool function = defined(l->g, s) || is_same(s, "size") || is_same(s, "first") || is_same(s, "last") ||
                        is_same(s, "indices");
        if (!function) AT(l, n, "%s has no field named '%s'%s", type_text(l, natural(a)), s, field_hint(l, a.type, s));
        AT(l, n, "%s has no field named '%s'; if you meant the function, write %s(%s)", type_text(l, natural(a)), s, s,
           show(l, n->kid[0]));
    }
    case N_ARRAY: {
        const Node *xs = n->kid[0];
        if (can_fail(want)) { /* a list where a list or a failure goes: the one list among them is meant */
            Type *list = NULL;
            int lists = 0;
            for (int i = 0; i < want->nfield; i++)
                if (is_list(want->ftype[i])) list = want->ftype[i], lists++;
            if (lists == 1) want = list;
        }
        if (!xs->n) {
            if (!is_list(want))
                AT(l, n, "I can't tell what will go into this empty list; say so, as in var found: Array[Int] = []");
            return of(new_list(l, n, want)->out);
        }
        if (xs->kid[0]->kind == N_ARRAY &&
            !(is_list(want) &&
              is_list(want->elem))) { /* [[1, 2], [3, 4]]: numbers laid out in rows, columns and so on */
            if (l->fn->proven) AT(l, n, "proven code can't use grids yet");
            Node *all = node_new(l->ly, N_LIST, n->line, n->col, 0),
                 *shape = node_new(l->ly, N_LIST, n->line, n->col, 0);
            int dims = 0;
            long long len[32];
            for (const Node *r = n; r->kind == N_ARRAY && dims < 32; r = r->kid[0]->kid[0]) {
                len[dims++] = r->kid[0]->n;
                if (!r->kid[0]->n) AT(l, r, "a grid needs at least one value in every row");
            }
            for (int i = 0; i < dims; i++)
                node_add(l->ly, shape,
                         node_new(l->ly, N_NUM, n->line, n->col, 1,
                                  node_str(l->ly, arena_fmt(l->ly->arena, "%lld", len[i]), n->line, n->col)));
            laid_out(l, n, len, dims, all);
            {
                Node *right = node_new(l->ly, N_LIST, n->line, n->col, 0);
                long long at[32] = {0};
                for (int i = 0; i < all->n; i++) {
                    long long p = 0;
                    for (int d = 0; d < dims; d++) p = p * len[d] + at[d];
                    node_add(l->ly, right, all->kid[p]);
                    for (int d = 0; d < dims && ++at[d] == len[d]; d++) at[d] = 0;
                }
                all = right;
            } /* written row by row, kept with the first dimension together */
            Type *w = want && want->kind == T_STRUCT && field_of(want, "data") == 0 ? want->ftype[0] : NULL;
            Atom v[2] = {expr(l, node_new(l->ly, N_ARRAY, n->line, n->col, 1, all), w),
                         expr(l, node_new(l->ly, N_ARRAY, n->line, n->col, 1, shape), NULL)};
            l->via = l->g->base;
            return call(l, n, "grid", v, NULL, 2, want, true);
        }
        if (xs->n == 1 && xs->kid[0]->kind == N_FOR)
            AT(l, n, "'for' already makes a list, so you can drop the brackets");
        Atom *v = arena_get(l->ly->arena, (size_t)xs->n * sizeof *v);
        Type *t = is_list(want) ? want->elem : NULL;
        Type *like = t; /* without a type, the later ones are read as the first was: [("a", [1]), ("b", [])] */
        bool real = false;
        for (int i = 0; i < xs->n; i++) {
            v[i] = expr(l, xs->kid[i], like);
            if (!like && v[i].type && (is_list(v[i].type) || v[i].type->kind == T_STRUCT) && !v[i].type->calls)
                like = v[i].type;
            real |= v[i].kind == A_FLOAT;
        }
        for (int i = 0; i < xs->n && !t; i++) t = v[i].type;
        if (!t) t = real ? REAL : INT;
        for (int i = 0; i < xs->n && !is_list(want); i++) {
            Type *more = v[i].type ? both_are(l, t, v[i].type, n) : t;
            if (more) t = more;
        }
        if (t->kind == T_NOTHING) AT(l, n, "'%s' gives no value to put in a list", show(l, xs->kid[0]));
        for (int i = 0; i < xs->n; i++) v[i] = apart(l, xs->kid[i], coerce(l, xs->kid[i], v[i], t));
        Arena *was = l->ly->arena;
        l->ly->arena = l->g->keep;
        Type *a = type_array(l->ly, t);
        l->ly->arena = was;
        Instr *x = let(l, n, O_LIST, a, a, 0);
        x->arg = v;
        x->narg = xs->n;
        return of(x->out);
    }
    case N_COMPILE_TIME:
        if (n->kid[0]->kind == N_ARRAY && want) return as_core(l, n, work_out(l, n, n->kid[0], l->types, want));
        return early(l, n, want);
    case N_QUOTE: {
        Space *home = space_named(l->g, "code");
        TypeDef *d = home ? type_in(home, "Code") : NULL;
        if (!d || !home->unit->std || (home != l->g->now && !sees(l->g->now, home)))
            AT(l, n, "to work with code, write 'use code' at the top");
        Type *t = make_struct(l, d, NULL, n);
        return coerce(l, n, expr(l, coded(l, n->kid[0]), t), t);
    }
    case N_SPLICE: AT(l, n, "$ puts something into quoted code, so it belongs inside quote(...)");
    case N_IF:
    case N_MATCH: return choice(l, n, VALUE, want);
    case N_TRY: return attempt(l, n, VALUE, want);
    case N_ON: return on_place(l, n, VALUE);
    case N_PARALLEL: return at_once(l, n, want);
    case N_FOR_ALL: {
        Instr *x = let(l, n, O_COPY, FLAG, FLAG, 1, truth(true));
        x->out->var = true;
        Law w = {n->kid[1], x->out};
        Counter *was = l->loop;
        nest(l, n, 0, 0, hold, &w, true);
        l->loop = was;
        return of(x->out);
    }
    case N_LAMBDA: return in_place(l, n);
    case N_TUPLE: {
        TypeDef *d = named_type(l, pair_name(l, n));
        return construct(l, n, d, NULL, n->kid[0], want);
    }
    case N_FOR: {
        if (l->fn->proven) AT(l, n, "in proven code I need to know a list's length before the program runs");
        if (can_fail(want)) want = want->ftype[0];
        Type *e = is_list(want) ? want->elem : NULL;
        Made m = {n->kid[1], new_list(l, n, list_of(l, n, e ? e : INT)), e};
        Counter *was = l->loop;
        nest(l, n, 0, 0, keep_one, &m, true);
        l->loop = was;
        return of(m.list->out);
    }
    default: AT(l, n, "I can't do '%s' yet", node_name[n->kind]);
    }
}
static Atom expr(L *l, const Node *n, Type *want) {
    if (++l->ly->depth > 2 * LILY_DEEPEST)
        AT(l, n, "this is nested too deeply; if functions call each other in a long chain, state their result types");
    Atom a = expr_inner(l, n, want);
    l->ly->depth--;
    return a;
}
