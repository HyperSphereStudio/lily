/* A part of lower.c. What a call in the source means: a function, a type, a value that can be called. */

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
static int gathering(const Def *);
static Type *arg_wanted(L *l, const char *s, const Space *via, const Atom *v, int i, int n, const Node *a, Type *want) {
    if (a->kind == N_NUM || a->kind == N_TEXT || a->kind == N_LAMBDA || (a->kind == N_NAME && find(l->env, str(a))))
        return NULL;
    Type *t = NULL;
    const Space *home = via ? via : l->g->now;
    for (Def *d = defs_of(l->g, s); d; d = d->next) {
        const int from = d->nparam < n ? gathering(d) : n; /* the values from there on are its size: reshape([1, 2], 2, 1) */
        if (!among(l->g, home, d) || d->nparam > n || i >= from || d->node->kid[4]->kind == N_NONE) continue;
        bool var, fit = true;
        const Node *p = pattern(d->params->kid[i], &var);
        if (!p || p->kind == N_ARROW) return NULL;
        Space *here = enter(l->g, d->from);
        TypeBind *was = l->types, *env = d->types;
        for (int k = 0; k < from && fit; k++) {
            if (k == i) continue;
            bool other;
            const Node *q = pattern(d->params->kid[k], &other);
            if (q && v[k].type) fit = fits(l, q, v[k].type, &env) >= 0 || accepts_as(l, q, v[k].type);
        }
        if (fit) from_want(l, d, want, &env);
        for (int k = 0; k < from && fit; k++) { /* a bare 3 is an Int, if nothing says otherwise */
            bool other;
            const Node *q = k != i && !v[k].type && v[k].text ? pattern(d->params->kid[k], &other) : NULL;
            if (q && q->kind == N_NAME && unknown_letter(l, str(q)) && !lookup_type(env, str(q)))
                env = bind_type(l->ly->arena, env, str(q), natural(v[k]));
        }
        const Node *many = a->kind == N_ARRAY && p->kind == N_INDEX && p->kid[1]->n == 2 && array_name(str(p->kid[0])) ? p->kid[1]->kid[1] : NULL;
        if (many && many->kind == N_NAME && unknown_letter(l, str(many)) && !lookup_type(env, str(many)))
            env = bind_type(l->ly->arena, env, str(many), count_type(l->g, 1)); /* a list was written, which has one dimension */
        env = fit ? mixed(l, d, a, p, env) : env;
        l->types = env;
        Type *u = fit ? resolve(l, p, false) : NULL;
        l->types = was;
        enter(l->g, here);
        if (!fit) continue;
        if (u && a->kind == N_ARRAY && !is_list(u) && !(u->kind == T_STRUCT && field_of(u, "data") == 0))
            continue; /* a list was written */
        if (!u && from < n) continue;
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
        const Type *number = lookup_type(l->types, s);
        if (find(l->env, s) || find(l->g->now->consts, s) || find(l->g->now->script, s) || (number && number->counts)) return false;
        const bool many = array_name(s) || is_same(s, "NTuple"), known = lookup_type(l->types, s) || type_base(s) || many;
        TypeDef *d = f->n == 1 && !known ? named_type(l, f) : NULL;
        if (!known && !d) return false;
        if (is_same(s, "none") || (d && !d->nparam && d->node->kid[3]->kind == N_NONE))
            return false; /* a value already */
        if (a == f && ((d && d->nparam) || many)) return false;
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
