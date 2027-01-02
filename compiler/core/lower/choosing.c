/* A part of lower.c. Which of many definitions a call means: the types of all its values decide. */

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
/* f(xs: Array[T]) says more than f(xs: Array[T, N]): how many parameters leave a number open? */
static int open_counts(L *l, const Def *d) {
    int k = 0;
    for (int i = 0; i < d->nparam; i++) {
        bool var;
        const Node *p = pattern(d->params->kid[i], &var);
        if (p && p->kind == N_INDEX)
            for (int j = 1; j < p->kid[1]->n; j++) k += p->kid[1]->kid[j]->kind == N_NAME && is_counting_place(l, p, j);
    }
    return k;
}
/* zeros(2, 3) is zeros((2, 3)): whole numbers side by side fill the place of an NTuple[Int, N], if nothing else fits. Which place is it? */
static int gathering(const Def *d) {
    for (int i = 0; i < d->nparam; i++) {
        bool var;
        const Node *p = pattern(d->params->kid[i], &var);
        if (p && is_ntuple(p) && p->kid[1]->n == 2 && is_name(p->kid[1]->kid[0], "Int") && p->kid[1]->kid[1]->kind == N_NAME) return i;
    }
    return -1;
}
static bool gathered(L *l, const Node *at, const char *s, const Space *home, const Atom *v, const char **label, int n, Type *want, Atom *out) {
    for (const Def *d = defs_of(l->g, s); d; d = d->next) {
        if (!among(l->g, home, d) || d->nparam > n || d->node->kid[4]->kind == N_NONE) continue;
        const int from = gathering(d), many = n - d->nparam + 1;
        bool fit = from >= 0;
        for (int i = from; fit && i < from + many; i++) fit = (v[i].type ? v[i].type == INT : v[i].kind == A_INT) && !(label && label[i]);
        if (!fit) continue;
        Block *now = l->out;
        const int before = now->n;
        Atom *w = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof *w), *in = arena_get(l->ly->arena, (size_t)many * sizeof *in);
        const char **say = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof *say);
        memcpy(in, v + from, (size_t)many * sizeof *in);
        for (int i = 0; i < d->nparam; i++) {
            const int k = i <= from ? i : i + many - 1;
            w[i] = i == from ? tuple_of(l, at, in, many) : v[k];
            say[i] = label ? label[k] : NULL;
        }
        for (int lists = 0; lists < 2; lists++) { /* reshape(0..<6, 2, 3): the range may have to become a list as well */
            if (lists && !as_lists(l, at, s, home, w, d->nparam, w)) break;
            l->via = home;
            *out = call(l, at, s, w, say, d->nparam, want, false);
            if (out->kind == A_VALUE || out->type || l->dead) return true;
        }
        l->out = now;
        now->n = before;
    }
    return false;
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
        sc[n] = 64 * (sc[n] + d->sure) - open_counts(l, d);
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
            Atom r;
            if (gathered(l, at, s, home, v, label, n, want, &r)) return r;
            Atom *w = arena_get(a, z * sizeof *w);
            if (as_lists(l, at, s, home, v, n, w)) {
                Block *now = l->out;
                const int before = now->n;
                l->via = home;
                r = call(l, at, s, w, label, n, want, false);
                if (r.kind == A_VALUE || r.type || l->dead) return r;
                l->out = now;
                now->n = before;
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
            bind_atom(l, param_name(l, p), arg[k]);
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
