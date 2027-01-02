/* A part of lower.c. One copy of a function for each set of types, and what it gives back. */

/* ---- functions */
static bool part_ways(L *l, Block *b, int id) {
    for (int i = 0; b && i < b->n; i++) {
        Instr *x = b->at[i];
        Block *in = NULL;
        Value *v = NULL;
        int at = 0;
        if (x->kind == I_LET && x->out->id == id) {
            if (x->out->var) return false;
            v = x->out;
            in = b;
            at = i + 1;
        }
        for (int k = 0; k < x->narm && !v; k++)
            if (x->bind[k] && x->bind[k]->id == id) {
                v = x->bind[k];
                in = x->arm[k];
            }
        if (!v) {
            if (part_ways(l, x->yes, id) || part_ways(l, x->no, id)) return true;
            for (int k = 0; k < x->narm; k++)
                if (part_ways(l, x->arm[k], id)) return true;
            continue;
        }
        Value *w = arena_get(l->ly->arena, sizeof *w);
        *w = (Value){.name = unique(l->ly->arena, &l->names, "shared"), .type = v->type, .id = l->fn->nvalue++};
        if (at) x->out = w;
        else
            for (int k = 0; k < x->narm; k++)
                if (x->bind[k] == v) x->bind[k] = w;
        Instr *y = arena_get(l->ly->arena, sizeof *y);
        y->kind = I_LET;
        y->op = O_CLONE;
        y->line = x->line;
        y->type = v->type;
        y->out = v;
        y->arg = arena_get(l->ly->arena, sizeof(Atom));
        y->arg[0] = of(w);
        y->narg = 1;
        y->text = "a copy";
        PUSH(l->ly->arena, in->at, in->n, in->cap, y);
        for (int k = in->n - 1; k > at; k--) in->at[k] = in->at[k - 1];
        in->at[at] = y;
        return true;
    }
    return false;
}
/* A value that shares a list with a var gets a copy of its own if that var changes while it is still needed. */
static void unshare(L *l) {
    Function *f = l->fn;
    for (int id; (id = core_stale(l->ly, f)) >= 0;)
        if (!part_ways(l, f->body, id))
            ly_fail(l->ly, f->line, 0,
                    "in %s, a list that can change is shared in a way I can't follow yet; copy will help", f->name);
}
static void finish(G *g, Function *f) {
    f->done = true;
    core_check(g->ly, f);
    if (g->m->finished && !f->early) g->m->finished(g->m, f);
    if (g->m->forget) core_forget(f);
}
static Function *new_function(G *g, const char *name, int nparam, int line) {
    Function *f = arena_get(g->keep, sizeof *f);
    f->name = unique(g->keep, &g->fn_names, name);
    f->param = arena_get(g->keep, ((size_t)nparam + 1) * sizeof(Param));
    f->nparam = nparam;
    f->line = line;
    f->file = g->ly->file;
    f->ret = NOTHING;
    f->away = !g->now->unit->root;
    f->voice = g->now->unit->std ? AS_ITS_CALLER : g->now->unit->print ? MAY_WRITE : MAY_NOT_WRITE;
    PUSH(g->keep, g->m->fn, g->m->nfn, g->m->capfn, f);
    return f;
}
/* The result type of a function that does not state it, from what it gives back and how it can fail. */
static Type *worked_out(L *l, const Node *n) {
    Type **g = NULL, **bad = NULL, *plain = NULL, *made = NULL;
    int ng = 0, cg = 0, nb = 0, cb = 0;
    const char *who = l->fn->name;
    for (int i = 0; i < l->ngiven; i++) {
        Type *t = l->given[i];
        if (can_fail(t)) {
            add_type(l, &g, &ng, &cg, t->ftype[0]);
            for (int k = 1; k < t->nfield; k++) add_type(l, &bad, &nb, &cb, t->ftype[k]);
        } else if (t == &ly_none && l->ngiven + l->nfail > 1) add_type(l, &bad, &nb, &cb, t);
        else add_type(l, &g, &ng, &cg, t);
    }
    for (int i = 0; i < l->nfail; i++) add_type(l, &bad, &nb, &cb, l->fails[i]);
    for (int i = 0; i < ng; i++)
        if (g[i]->kind != T_STRUCT && g[i]->kind != T_CHOICE) {
            if (plain)
                AT(l, n, "%s gives %s in one place and %s in another", who, type_text(l, plain), type_text(l, g[i]));
            plain = g[i];
        } /* a number is never a way to fail; a type of its own may be */
    for (int i = 0; i < ng && !plain; i++) {
        Type *more = made ? both_are(l, made, g[i], n) : NULL;
        if (more) {
            made = more;
            continue;
        }
        if (made)
            AT(l, n, "%s gives %s or %s, so say which is the result: -> %s or %s", who, type_text(l, made),
               type_text(l, g[i]), type_text(l, g[i]), type_text(l, made));
        made = g[i];
    }
    Type *r = plain ? plain : made ? made : NOTHING;
    for (int i = 0; i < ng; i++)
        if (g[i] != r && !(r->kind == T_CHOICE && r->named && accepts(r, g[i]))) add_type(l, &bad, &nb, &cb, g[i]);
    if (!nb) return r;
    Type **all = arena_get(l->ly->arena, ((size_t)nb + 1) * sizeof *all);
    all[0] = r;
    memcpy(all + 1, bad, (size_t)nb * sizeof *all);
    return make_choice(l, n, all, nb + 1, NULL, NULL);
}
static bool one_body(G *g, Instance *in, bool open) { /* false: the result type is only known now, so do it again */
    Function *f = in->fn;
    const Node *n = in->def->node;
    Ly *ly = g->ly;
    f->arena = arena_new();
    ly->arena = f->arena;
    L l0 = {.g = g,
            .ly = ly,
            .fn = f,
            .types = in->types,
            .self = in->def,
            .open_ret = open,
            .generic = in->types != NULL,
            .whole = n->kid[4],
            .within =
                in->def->from == g->base && (is_same(in->def->name, "sameas") || is_same(in->def->name, "writeout") ||
                                             is_same(in->def->name, "beforeas") || is_same(in->def->name, "hashas"))
                    ? in->arg[0]
                    : NULL,
            .outer = in->def->outer},
      *l = &l0;
    l->out = f->body = new_block(l);
    for (int i = 0; i < in->def->nparam; i++) l->generic |= in->def->params->kid[i]->kind != N_NAMED;
    for (int i = 0; i < f->nparam; i++) {
        names_add(ly->arena, &l->names, f->param[i].v->name);
        if (f->param[i].size && !find(l->env, f->param[i].size->name)) {
            names_add(ly->arena, &l->names, f->param[i].size->name);
            bind(l, f->param[i].size->name, f->param[i].size, false);
        }
        bind(l, f->param[i].v->name, f->param[i].v, false);
    }
    if (f->result) {
        names_add(ly->arena, &l->names, f->result);
        if (find(l->env, f->result)) AT(l, n, "'%s' names both a value and the result", f->result);
    }
    if (!f->proven) {
        if (f->result)
            for (int i = 0; i < n->kid[3]->n; i++)
                if (mentions(n->kid[3]->kid[i], f->result))
                    AT(l, n->kid[3]->kid[i], "I can only keep promises about results in proven functions so far");
        requirements(l, n->kid[3], NULL, f->name);
        for (int i = 0; f->shared && i < f->nparam; i++) /* C may call this one, and hand over anything */
            check_rules(l, n, of(f->param[i].v), "whoever calls this function");
    }
    if (in->def->each) {
        Atom *v = arena_get(ly->arena, ((size_t)f->nparam + 1) * sizeof *v);
        for (int i = 0; i < f->nparam; i++) v[i] = of(f->param[i].v);
        Atom a = jump(l, n, in->def->each, in->def->each_home, v, NULL, f->nparam, in->def->each_at, NULL);
        if (!l->dead && a.type != NOTHING) {
            a = settle(l, n, a, NULL);
            add_type(l, &l->given, &l->ngiven, &l->cgiven, a.type);
            give_back(l, n, a);
        }
    } else if (n->kid[4]->kind == N_FOR) { /* f(xs) = for x in xs: ... gives the list */
        l->where = n->kid[3]->n ? n->kid[3] : NULL;
        Atom a = expr(l, n->kid[4], open ? NULL : f->ret);
        if (!open) a = coerce(l, n, a, f->ret);
        if (open) add_type(l, &l->given, &l->ngiven, &l->cgiven, a.type);
        give_back(l, n->kid[4], a);
    } else {
        l->where = n->kid[3]->n ? n->kid[3] : NULL;
        block(l, n->kid[4], RETURN, f->ret);
    }
    if (open) {
        if (!l->dead) add_type(l, &l->given, &l->ngiven, &l->cgiven, NOTHING);
        f->ret = worked_out(l, n);
        bool right = !l->nfail;
        for (int i = 0; i < l->ngiven; i++) right &= l->given[i] == f->ret;
        if (!right) return false;
    }
    if (no_result(f->ret) && !l->dead) give(l, n, NULL, false);
    if (!f->proven) unshare(l);
    return true;
}
/* Anyone may leave out how a function can fail. In a library it helps readers to say so: this is advice, never an error. */
static void advise(G *g, Instance *in) {
    const Function *f = in->fn;
    const Node *n = in->def->node;
    if (!g->m->advice || !f->exported || n->kid[2]->kind != N_NONE || !can_fail(f->ret) || in->next) return;
    bool exact = !in->types;
    for (int i = 0; i < in->def->nparam; i++) exact &= in->def->params->kid[i]->kind == N_NAMED;
    Buf *b = g->m->advice;
    buf_fmt(b, "%s:%d: a small tip: '%s' is public and can fail with ", g->ly->file, n->line, in->def->name);
    for (int i = 1; i < f->ret->nfield; i++) {
        if (i > 1) buf_fmt(b, " or ");
        type_say(b, f->ret->ftype[i]);
    }
    buf_fmt(b, ". Its readers would love to know that");
    if (exact) {
        buf_fmt(b, "; you could add -> ");
        type_say(b, f->ret);
    }
    buf_fmt(b, "\n");
}
static void body(G *g, Instance *in) {
    Function *f = in->fn;
    Ly *ly = g->ly;
    Arena *was = ly->arena;
    in->state = 1;
    int values = f->nvalue;
    Space *here = enter(g, in->def->from);
    const Making *up = ly->making;
    in->making.up = up == &in->making ? NULL : (Making *)up;
    if (in->def->nparam && in->def != g->general && !in->def->pass && in->making.line) ly->making = &in->making;
    if (!one_body(g, in, in->def->node->kid[2]->kind == N_NONE && f->ret->kind == T_NOTHING)) {
        ly->arena = was;
        core_forget(f);
        f->nvalue = values;
        one_body(g, in, false);
    }
    ly->arena = was;
    in->state = 2;
    if (!g->now->unit->package) advise(g, in);
    finish(g, f);
    ly->making = up;
    enter(g, here);
}
static bool for_all(const Def *d) {
    for (int i = 0; i < d->nparam; i++)
        if (d->params->kid[i]->kind == N_NAMED) return false;
    return true;
} /* open area(shape) -> Real speaks for every shape */
/* cos(x: Real) -> Real = foreign("m"): a function of another library, by its own name or by the second text. A number says how
   many values come before the ... of the C function. C promises nothing, so everything that crosses over has to be plain. */
static bool foreign(const Node *def) {
    const Node *b = def->kid[4];
    return b->kind == N_CALL && is_name(b->kid[0], "foreign") && b->kid[1]->n &&
           (b->kid[1]->kid[0]->kind == N_TEXT ||
            (b->kid[1]->kid[0]->kind == N_CALL && b->kid[1]->n > 1 && b->kid[1]->kid[1]->kind == N_TEXT));
}
/* What can cross over: a number, a Text, a struct that C could have, and a list of numbers or structs. On the way in, a type that
   holds one thing counts as that thing: type Window: handle: u64 */
static const Type *held_by(const Type *t) {
    while (t->kind == T_STRUCT && t->nfield == 1 && !t->rules && !t->calls) t = t->ftype[0];
    return t;
}
static bool has_small(const Type *t) { /* i2, i4, u2 or u4, anywhere in it */
    if (is_list(t)) return has_small(t->elem);
    if (t->kind == T_STRUCT && !t->calls && !t->arrow && !t->loops && !t->stands)
        for (int i = 0; i < t->nfield; i++)
            if (has_small(t->ftype[i])) return true;
    return is_int(t) && type_bits(t) < 8;
}
static const char *cannot_cross(L *l, const Type *t, bool var, bool result) { /* NULL, or why not */
    const Type *in = held_by(t);
    int size, align;
    const char *wrong = NULL;
    if (has_small(t)) return "C has no number of fewer than 8 bits; use i8 or u8";
    if (is_num(in) || (is_text(in) && !var)) return NULL;
    if (t->stands) return NULL;
    if (t == FLAG) return "C has no one way to hand over a Bool; use i32, and compare it with 0";
    if (is_text(in)) return "a Text never changes; let C write into an Array[u8]";
    if (is_list(t) && result)
        return "C gives back only where a list is; use Address, and read(Array[u8], address, n) for what is there";
    const Type *w = is_list(t) ? t->elem : is_list(in) && !(t->layout && t->layout->count[0] >= 0) ? in->elem : t;
    if (w == FLAG) return "C has no list of Bool; use Array[u8]";
    if (core_in_c(l->g->keep, w, &size, &align, &wrong)) return NULL;
    if (!strncmp(wrong, "the field", 9) || !strncmp(wrong, w->name, strlen(w->name))) return wrong;
    return "C can take numbers, Text, types made of those with a fixed size, and lists of numbers or of such types";
}
static void elsewhere(L *l, const Def *d, Function *f) {
    const Node *n = d->node, *xs = n->kid[4]->kid[1];
    const Unit *u = d->from->unit;
    if (u->package && !u->foreign)
        AT(l, n,
           "the package %s calls other libraries, which can do anything at all, but was not approved for that; if that "
           "is wanted, approve it again with --allow=foreign",
           u->name);
    const char *s[2] = {NULL, d->name};
    f->before_dots = f->nparam;
    if (f->proven) AT(l, n, "proven code can't call other libraries, since nothing is known about what they do");
    for (int i = 0; i < xs->n; i++) {
        const Node *x = xs->kid[i];
        if (x->kind == N_NUM && i == xs->n - 1 && i) {
            f->before_dots = atoi(str(x));
            continue;
        }
        if (!i && x->kind == N_CALL) { /* foreign(place_of_z(), "crc32"): a function says where the library is */
            Def *o = x->kid[0]->kind == N_NAME ? defs_of(l->g, str(x->kid[0])) : NULL;
            while (o && (o->home != d->home || o->nparam)) o = o->next;
            if (!o) AT(l, x, "I need a function here that takes nothing and says where the library is");
            f->finder = instance(l->g, o, NULL, NULL, x, l);
            if (!is_text(f->finder->ret))
                AT(l, x, "where a library is, is a Text, and this gives %s", type_text(l, f->finder->ret));
            s[0] = d->home->unit->name;
            continue;
        }
        if (x->kind != N_TEXT || i > 1)
            AT(l, x,
               "foreign takes the library, and then the name there if it is another one, as in foreign(\"m\", "
               "\"cos\")");
        s[i] = (const char *)(intptr_t)text_atom(l, x, arena_text(l->ly->arena, str(x) + 1, strlen(str(x)) - 2)).i;
    }
    f->library = s[0];
    f->symbol = s[1];
    for (const char *c = f->symbol; *c || c == f->symbol;
         c++) /* these go into C files and to the linker, so they are names and nothing else */
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '_' ||
              (c > f->symbol && *c >= '0' && *c <= '9')))
            AT(l, n, "'%s' is no name that a C function could have", f->symbol);
    for (const char *c = f->library; *c || c == f->library; c++)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
              (*c && strchr("_.+-/\\:, ", *c))) ||
            (*c == '-' && (c == f->library || strchr(", ", c[-1]))))
            AT(l, n, "'%s' is no name that a library could have; it has letters, digits and _ . + - / in it",
               f->library);
    if (f->nparam > 32) AT(l, n, "I can hand over at most 32 values to another library");
    for (int i = 0; i < f->nparam; i++) {
        const char *wrong = cannot_cross(l, f->param[i].v->type, f->param[i].v->var, false);
        if (wrong) AT(l, n, "I can't hand over '%s' to another library: %s", f->param[i].v->name, wrong);
    }
    const Type *t = f->ret;
    if (t->kind == T_CHOICE && t->nfield == 2 && is_text(t->ftype[0]) && t->ftype[1] == &ly_none) t = ly_text;
    const char *wrong = t->kind == T_NOTHING ? NULL : cannot_cross(l, t, false, true);
    if (wrong) AT(l, n, "another library can't give back %s: %s", type_text(l, f->ret), wrong);
    if (n->kid[2]->kind == N_NONE)
        AT(l, n, "say what '%s' gives back, since I can't look inside another library; -> nothing if that is so",
           d->name);
}
static int nested(const Type *t) { /* how deep types are inside each other: Array[Array[Int]] is 2 */
    int deep = 0;
    for (; t->kind == T_ARRAY && t->elem && deep <= 40; t = t->elem) deep++;
    int most = 0;
    for (int i = 0; i < t->narg && deep + most <= 40; i++) {
        int k = nested(t->arg[i]) + 1;
        if (k > most) most = k;
    }
    return deep + most;
}
static Function *instance(G *g, Def *d, Type **arg, TypeBind *env, const Node *at, L *from) {
    Type *gives = NULL;
    const Node *asked_for = d->node->kid[2]->kind == N_NAMED ? d->node->kid[2]->kid[1] : d->node->kid[2];
    if (d->made && has_letter(from, asked_for)) { /* two callers may want different things from the same values */
        Space *now = enter(g, d->from);
        TypeBind *was = from->types;
        from->types = env;
        gives = resolve(from, asked_for, false);
        from->types = was;
        enter(g, now);
    }
    for (Instance *i = d->made; i; i = i->next) {
        bool same = !gives || !i->gives || i->gives == gives;
        for (int k = 0; k < d->nparam; k++) same &= i->arg[k] == arg[k];
        if (same) {
            if (i->state == 1 && d->node->kid[2]->kind == N_NONE)
                AT(from, at, "'%s' calls itself, so I can't work out what it gives back; tell me, as in %s(...) -> f64",
                   d->name, d->name);
            if (i->state == 0 && !i->queued) { /* so far only a claim has asked whether it is there */
                PUSH(g->keep, g->queue, g->nq, g->cq, i);
                i->queued = true;
            }
            return i->fn;
        }
    }
    for (int k = 0; k < d->nparam; k++)
        if (nested(arg[k]) > 40)
            AT(from, at,
               "'%s' is asked for with ever larger types, so this would never end; does it call itself with something "
               "that wraps its own value?",
               d->name);
    if (g->instances++ > 200000)
        AT(from, at,
           "this program needs more than 200,000 copies of functions for different types, and that is more than I can "
           "take");
    const Node *n = d->node;
    Arena *was = g->ly->arena;
    const char *asked = g->ly->file;
    int line = at->line;
    Space *here = enter(g, d->from);
    g->ly->arena = g->keep;
    L l0 = *from, *l = &l0;
    l->types = env;
    if (n->kid[4]->kind == N_NONE)
        AT(from, at, "'%s' does not say what to do yet; add = ... or some steps after ':'", d->name);
    Instance *in = arena_get(g->keep, sizeof *in);
    in->arg = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof(Type *));
    for (int k = 0; k < d->nparam; k++) in->arg[k] = arg[k];
    in->types = env;
    in->def = d;
    in->making = (Making){NULL,    d->name,   asked,
                          in->arg, d->nparam, at == n ? 0 : line}; /* line 0: checked by itself, so nobody called it */
    in->next = d->made;
    d->made = in;
    bool op = !((d->name[0] | 32) >= 'a' && (d->name[0] | 32) <= 'z') && d->name[0] != '_' &&
              (unsigned char)d->name[0] < 0x80;
    const char *base = !op                 ? d->name
                       : d->name[0] == '+' ? "plus"
                       : d->name[0] == '-' ? "minus"
                       : d->name[0] == '*' ? "times"
                       : d->name[0] == '/' ? "over"
                                           : "remainder";
    Function *f = in->fn = new_function(g, base, d->nparam, n->line);
    f->called = d->name;
    f->shared = marked(n->kid[0], "public") && d->from->unit->root;
    f->proven = marked(n->kid[0], "proven");
    f->exported = marked(n->kid[0], "public") && d->from->unit->root;
    f->early = d->early;
    if (d->gives) f->ret = d->gives;
    for (int k = 0; k < d->nparam; k++) {
        const Node *p = d->params->kid[k];
        bool var;
        const Node *t = pattern(p, &var);
        Param *q = &f->param[k];
        q->fixed = -1;
        q->v = arena_get(g->keep, sizeof(Value));
        *q->v = (Value){.name = param_name(from, p), .type = arg[k], .id = f->nvalue++, .var = var};
        if (var) {
            if (f->proven && arg[k]->kind != T_ARRAY)
                AT(from, p, "only arrays can be handed over to be changed in proven code");
            q->v->grows = arg[k]->kind == T_ARRAY && !f->proven &&
                          (is_text(arg[k]) || core_holds(arg[k]->elem) || resized(from, n->kid[4], q->v->name, 0));
            q->v->lent = arg[k]->kind != T_ARRAY || q->v->grows;
        }
        for (int j = 0; j < k; j++)
            if (is_same(f->param[j].v->name, q->v->name))
                AT(from, p, "there are two things named '%s' here; please rename one", q->v->name);
        if (f->proven && !t) AT(from, p, "'%s' needs a type; proven code leaves nothing out", q->v->name);
        if (t && t->kind == N_INDEX && arg[k]->kind == T_ARRAY && t->kid[1]->n == 2) {
            const Node *z = t->kid[1]->kid[1];
            if (z->kind == N_NUM) q->fixed = strtoll(str(z), NULL, 10);
            else if (z->kind == N_NAME) {
                for (int j = 0; j < k; j++)
                    if (f->param[j].size && is_same(f->param[j].size->name, str(z))) q->size = f->param[j].size;
                if (!q->size) {
                    q->size = arena_get(g->keep, sizeof(Value));
                    *q->size = (Value){.name = str(z), .type = f->proven ? &ly_type[T_I32] : INT, .id = f->nvalue++};
                }
            } else AT(from, z, "an array length is a number or a name");
        }
    }
    const Node *r = n->kid[2];
    if (r->kind == N_NAMED) {
        f->result = r->kid[0]->text;
        r = r->kid[1];
    }
    if (f->proven && !f->result)
        AT(from, n, "the result of a proven function needs a name and a type, as in -> (out: i32)");
    if (r->kind != N_NONE && !is_name(r, "nothing")) {
        f->ret = in->gives = resolve(l, r, true);
        if (f->ret->kind == T_ARRAY && f->proven) AT(from, r, "proven code cannot give back lists yet");
        if (f->ret->kind == T_ARRAY && r->kind == N_INDEX && r->kid[1]->n == 2)
            AT(from, r, "the length of a list that is given back cannot be promised yet; write Array[%s]",
               type_text(from, f->ret->elem));
    }
    bool lists = core_holds(f->ret);
    for (int k = 0; k < d->nparam; k++)
        lists |= f->param[k].v->grows || (arg[k]->kind != T_ARRAY && core_holds(arg[k])) ||
                 (arg[k]->kind == T_ARRAY && core_holds(arg[k]->elem));
    if (lists) f->exported = false; /* C has no list stack to put it on */
    if (f->proven) {
        f->where = n->kid[3]->kid;
        f->nwhere = n->kid[3]->n;
    }
    g->ly->arena = was;
    if (d->open) { /* everyone who calls an open function relies on the result it promised */
        const Def *o = defs_of(g, d->name);
        while (o && !(o->home == d->home && marked(o->node->kid[0], "open") && for_all(o))) o = o->next;
        if (o && o != d && o->node->kid[2]->kind != N_NONE && !has_letter(l, o->node->kid[2])) {
            enter(g, o->from);
            l->types = NULL;
            Type *t = resolve(l, o->node->kid[2], true);
            enter(g, d->from);
            if (r->kind == N_NONE) f->ret = t;
            else if (f->ret != t)
                ly_fail(g->ly, n->line, n->col, "'%s' promises %s to everyone who calls it, so this cannot give %s",
                        d->name, type_text(l, t), type_text(l, f->ret));
        }
    }
    if (foreign(n)) {
        g->ly->arena = g->keep; /* its name there outlives the function that asks for it first */
        elsewhere(l, d, f);
        g->ly->arena = was;
        in->state = 2;
        f->done = true;
        if (g->m->finished) g->m->finished(g->m, f);
        enter(g, here);
        return f;
    }
    enter(g, here);
    if (r->kind != N_NONE || f->ret->kind != T_NOTHING) {
        PUSH(g->keep, g->queue, g->nq, g->cq, in);
        f->waiting = in;
        in->queued = true;
    } else body(g, in);
    return f;
}
static const char *const user_ops[] = {"+", "-", "*", "/", "%"};
/* A file may add an answer only for a type it made itself. So no package can change what already works between others. */
static bool owns(G *g, const Node *p) {
    if (p->kind == N_NAMED) p = p->kid[1];
    if (p->kind == N_UNARY) p = p->kid[1];
    if (p->kind == N_INDEX) {
        if (owns(g, p->kid[0])) return true;
        for (int i = 0; i < p->kid[1]->n; i++)
            if (owns(g, p->kid[1]->kid[i])) return true;
        return false;
    }
    if (p->kind == N_TUPLE) {
        for (int i = 0; i < p->kid[0]->n; i++)
            if (owns(g, p->kid[0]->kid[i])) return true;
        return false;
    }
    return p->kind == N_NAME && type_in(g->now, str(p));
}
static void settle_open(G *g, Def *d) { /* once all names are known: which function does an `extend` add to? */
    Ly *ly = g->ly;
    const Node *n = d->node;
    enter(g, d->from);
    bool more = marked(n->kid[0], "extend"), mine = false;
    for (int i = 0; i < d->nparam; i++) mine |= owns(g, d->params->kid[i]);
    if (is_same(d->name, "example")) mine = owns(g, result_node(d)); /* chosen by what it gives */
    if (is_operator(d->name) && !mine && !g->now->unit->base)
        ly_fail(ly, n->line, n->col,
                "an operator can be defined only for a type made in this file; otherwise it could change how other "
                "code behaves");
    if (more) {
        const Space *home = NULL;
        for (Def *o = defs_of(g, d->name); o; o = o->next)
            if (marked(o->node->kid[0], "open") && (o->home == g->now || sees(g->now, o->home))) {
                if (home && home != o->home)
                    ly_fail(ly, n->line, n->col, "'%s' is open in both %s and %s", d->name, home->unit->name,
                            o->home->unit->name);
                home = o->home;
            }
        if (!home) ly_fail(ly, n->line, n->col, "no package used here has an open function '%s' to extend", d->name);
        if (!mine && !g->now->unit->base && !g->now->unit->std && !g->now->unit->context) /* a context may have a better way, and it counts only there */
            ly_fail(ly, n->line, n->col,
                    "this must name a type made in this file; otherwise it could change what already works for others");
        d->replaces = !mine && g->now->unit->context;
        d->home = (Space *)home;
    }
    if (n->kid[4]->kind == N_NONE && !marked(n->kid[0], "open"))
        ly_fail(ly, n->line, n->col, "'%s' does not say what to do yet; add = ... or some steps after ':'", d->name);
    for (Def *o = defs_of(g, d->name); o; o = o->next)
        if (o->home == d->home) {
            if (marked(o->node->kid[0], "open")) d->open = true;
            if (o->shared) d->shared = true;
        }
}
/* dot(a, b) where context.name == "gpu" = ... The context is known, so each such condition is settled for good: either the definition is
   not there at all, or the condition is gone and the definition goes before one that asks for less. */
static void settle_where(G *g, Def *d) {
    const Node *n = d->node, *w = n->kid[3];
    L l0 = {.g = g, .ly = g->ly}, *l = &l0;
    enter(g, d->from);
    for (int i = 0; i < w->n; i++) {
        const int is = w->kid[i]->kind == N_INDEX ? -1 : decided(l, w->kid[i]);
        if (is < 0) continue;
        d->sure++;
        d->absent |= !is;
    }
    if (d->absent) {
        Def **at = place_of_defs(g, d->name);
        while (*at && *at != d) at = &(*at)->next;
        if (*at) *at = d->next;
        return;
    }
    if (!d->sure) return;
    Node *rest = node_new(g->ly, N_LIST, w->line, w->col, 0);
    for (int i = 0; i < w->n; i++)
        if (w->kid[i]->kind == N_INDEX || decided(l, w->kid[i]) < 0) node_add(g->ly, rest, w->kid[i]);
    d->node = node_new(g->ly, N_DEFINE, n->line, n->col, 5, n->kid[0], n->kid[1], n->kid[2], rest, n->kid[4]);
}
static void add_def(G *g, Node *n) {
    const Node *h = n->kid[1];
    const char *name = NULL;
    Node *params = NULL;
    Ly *ly = g->ly;
    int line = n->line, col = n->col;
    if (h->kind == N_CALL && h->kid[0]->kind == N_NAME) {
        name = str(h->kid[0]);
        params = h->kid[1];
    } else if (h->kind == N_BINARY) {
        for (int i = 0; i < 5; i++)
            if (is_same(h->kid[0]->text, user_ops[i])) name = user_ops[i];
        if (name) {
            params = node_new(ly, N_LIST, line, col, 2, h->kid[1], h->kid[2]);
        }
    } else if (h->kind == N_UNARY && is_same(h->kid[0]->text, "-")) {
        name = "negative";
        params = node_new(ly, N_LIST, line, col, 1, h->kid[1]);
    }
    if (!name) ly_fail(ly, line, col, "I can't take this kind of definition yet");
    for (int i = 0; i < params->n; i++)
        if (params->kid[i]->kind != N_NAME && params->kid[i]->kind != N_NAMED)
            ly_fail(ly, params->kid[i]->line, params->kid[i]->col, "I need names here, as in %s(x, y)", name);
    Def *d = arena_get(g->keep, sizeof *d);
    d->name = name;
    d->node = n;
    d->from = d->home = g->now;
    d->shared = marked(n->kid[0], "public") || marked(n->kid[0], "open");
    d->params = params;
    d->nparam = params->n;
    Def **at = place_of_defs(g, name);
    d->next = *at;
    *at = d;
    PUSH(g->keep, g->order, g->norder, g->corder, d);
}
