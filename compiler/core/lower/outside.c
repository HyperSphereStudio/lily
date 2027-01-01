/* A part of lower.c. Functions of other libraries.

       library m:                                           the name of the library; library z("libz.so.1, z") if its file is called otherwise
           cos(x: Real) -> Real                             one line for each function, as the documentation of the library has it
           frexp(x: Real, power: var i32) -> Real           var: C gets the place of it, and may change it
           printf(format: Text, ...) -> i32                 after ... come as many values as the caller likes
       print(m.cos(1))                                      and a call like any other
       library blas(find_blas()):                           any expression can say where it is. It is asked once, when the library is first needed

   A library becomes a place with functions in it, like a file that one uses. The signature is fixed, so each value is converted to what C wants,
   or refused. For Core, each function is one line: cos(x: f64) -> f64 = foreign("m", "cos"). Everything after that, such as finding the
   function or writing a bridge for it, knows only this form. */

static bool is_dots(const Node *p) { return p->kind == N_CONST; }
static Node *body_in_core(Ly *ly, const Node *at, const char *file, const char *finder, const char *symbol,
                          int before_dots) { /* foreign("m", "cos") */
    int line = at->line, col = at->col;
    Node *where =
        finder ? node_new(ly, N_CALL, line, col, 2, node_new(ly, N_NAME, line, col, 1, node_str(ly, finder, line, col)),
                          node_new(ly, N_LIST, line, col, 0))
               : node_new(ly, N_TEXT, line, col, 1, node_str(ly, file, line, col));
    Node *xs =
        node_new(ly, N_LIST, line, col, 2, where,
                 node_new(ly, N_TEXT, line, col, 1, node_str(ly, arena_fmt(ly->arena, "\"%s\"", symbol), line, col)));
    if (before_dots >= 0)
        node_add(ly, xs,
                 node_new(ly, N_NUM, line, col, 1, node_str(ly, arena_fmt(ly->arena, "%d", before_dots), line, col)));
    return node_new(ly, N_CALL, line, col, 2, node_new(ly, N_NAME, line, col, 1, node_str(ly, "foreign", line, col)),
                    xs);
}
static const char *show_all(Ly *ly, const Node *n) {
    Buf b = {0};
    if (n->kind != N_LIST) node_show(&b, n);
    for (int i = 0; n->kind == N_LIST && i < n->n; i++) {
        node_show(&b, n->kid[i]);
        buf_add(&b, ",", 1);
    }
    const char *s = arena_text(ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    return s;
}
static Space *library_in(const Space *s, const char *name) {
    for (Space *o = s->libraries; o; o = o->next_library)
        if (is_same(o->unit->name, name)) return o;
    return NULL;
}
static bool has_function(const G *g, const Space *library, const char *s) {
    for (const Def *d = defs_of(g, s); d; d = d->next)
        if (d->home == library && !d->filled) return true;
    return false;
}
/* A library can have a list in several files: one of this file's own, and public ones in the files it uses. The own list comes first. */
static Space *library_named(const G *g, const char *name) {
    Space *own = library_in(g->now, name);
    for (int i = 0; !own && i < g->now->unit->nuse; i++) {
        own = library_in(g->now->use[i], name);
        if (own && !own->open) own = NULL;
    }
    return own;
}
static Space *library_with(L *l, const Node *at, const char *name, const char *s) {
    const G *g = l->g;
    Space *found = library_in(g->now, name);
    if (found && has_function(g, found, s)) return found;
    found = NULL;
    for (int i = 0; i < g->now->unit->nuse; i++) {
        Space *o = library_in(g->now->use[i], name);
        if (!o || !o->open || !has_function(g, o, s)) continue;
        if (found)
            AT(l, at, "%s.%s is in both %s and %s; use only one of them, or list it here, in a library %s: of your own",
               name, s, found->unit->file, o->unit->file, name);
        found = o;
    }
    return found ? found : library_named(g, name);
}
static void add_library(G *g, Space *s, const Node *n) {
    Ly *ly = g->ly;
    const Node *h = n->kid[1], *b = n->kid[3];
    const bool named =
        h->kind == N_CALL && h->kid[0]->kind == N_NAME && h->kid[1]->n == 1 && h->kid[1]->kid[0]->kind != N_NAMED;
    if ((h->kind != N_NAME && !named) || b->kind != N_BLOCK)
        ly_fail(ly, n->line, n->col,
                "a library has a name and then its functions, as in library m: and below it cos(x: Real) -> Real; if "
                "its file has another name, library z(\"libz.so.1\"):");
    const char *name = str(named ? h->kid[0] : h), *file = arena_fmt(ly->arena, "\"%s\"", name);
    const Node *where = named ? h->kid[1]->kid[0] : NULL;
    const bool asks = where && (where->kind != N_TEXT || strchr(str(where), '{'));
    if (where) file = asks ? show_all(ly, where) : str(where);
    Space *in = library_in(s, name);
    if (in && named && !is_same(in->file, file))
        ly_fail(ly, n->line, n->col, "%s is %s in one place and %s here; to have both, give one of them another name",
                name, in->file, file);
    if (!in) {
        Unit *u = arena_get(g->keep, sizeof *u);
        *u = *s->unit; /* it may do what this file may do */
        u->name = name;
        in = arena_get(g->keep, sizeof *in);
        *in = (Space){.unit = u, .next_library = s->libraries, .file = file};
        s->libraries = in;
        if (asks) { /* place_of_blas() -> Text = find_blas() */
            int line = where->line, col = where->col;
            in->finder = arena_fmt(ly->arena, "place_of_%s", name);
            Node *none = node_new(ly, N_LIST, line, col, 0);
            add_def(g,
                    node_new(ly, N_DEFINE, line, col, 5, none,
                             node_new(ly, N_CALL, line, col, 2,
                                      node_new(ly, N_NAME, line, col, 1, node_str(ly, in->finder, line, col)), none),
                             node_new(ly, N_NAME, line, col, 1, node_str(ly, "Text", line, col)), none, (Node *)where));
            Def *f = g->order[--g->norder];
            f->home = in;
            f->signature = true;
        }
    } /* otherwise this goes on with the list from further up */
    in->open |= marked(n->kid[0], "public");
    file = in->file;
    const Node *xs = b->kid[0];
    for (int i = 0; i < xs->n; i++) {
        const Node *d = xs->kid[i], *f = d->kind == N_DEFINE ? d->kid[1] : d->kind == N_EXPR ? d->kid[0] : d;
        if (f->kind != N_CALL || f->kid[0]->kind != N_NAME ||
            (d->kind == N_DEFINE && (d->kid[4]->kind != N_NONE || d->kid[3]->n || d->kid[0]->n)))
            ly_fail(ly, d->line, d->col,
                    "in a library, each line is a function as C has it: its name, what it takes and what it gives, as "
                    "in cos(x: Real) -> Real");
        const Node *ps = f->kid[1];
        Node *params = node_new(ly, N_LIST, f->line, f->col, 0);
        int dots = -1;
        bool open = false;
        for (int k = 0; k < ps->n; k++) {
            const Node *p = ps->kid[k];
            if (is_dots(p)) {
                if (dots >= 0) ly_fail(ly, p->line, p->col, "one ... is enough");
                dots = params->n;
                open = k == ps->n - 1;
                continue;
            }
            if (p->kind != N_NAMED)
                ly_fail(ly, p->line, p->col,
                        "C needs to know what kind of value this is, so give it a name and a type, as in %s(x: i32)",
                        str(f->kid[0]));
            node_add(ly, params, (Node *)p);
        }
        const char *symbol = str(f->kid[0]);
        Node *ret = d->kind == N_DEFINE && d->kid[2]->kind != N_NONE
                        ? d->kid[2]
                        : node_new(ly, N_NAME, f->line, f->col, 1, node_str(ly, "nothing", f->line, f->col));
        Node *none = node_new(ly, N_LIST, f->line, f->col, 0);
        add_def(g, node_new(ly, N_DEFINE, f->line, f->col, 5, none,
                            node_new(ly, N_CALL, f->line, f->col, 2, f->kid[0], params), ret, none,
                            body_in_core(ly, f, file, in->finder, symbol, dots)));
        Def *now = g->order[--g->norder]; /* only what is called becomes a part of the program */
        for (const Def *o = now->next; o; o = o->next) {
            if (o->home != in) continue;
            bool equal = o->nparam == now->nparam && o->open_end == open &&
                         is_same(show_all(ly, o->params), show_all(ly, params)) &&
                         is_same(show_all(ly, o->node->kid[2]), show_all(ly, ret));
            if (!equal)
                ly_fail(ly, d->line, d->col,
                        "%s.%s has another signature on line %d, and a C function has only one; the documentation of "
                        "the library knows which. To use it in two ways, give the library a second name, as in library "
                        "%s_2(%s):",
                        name, symbol, o->node->line, name, file);
        }
        now->home = in;
        now->shared = true;
        now->signature = true;
        now->open_end = open;
    }
}
/* What is handed over becomes what C wants. Whole numbers are checked on the way, and nothing is cut off. */
static Atom as_c_wants(L *l, const Node *at, Atom a, Type *want, const char *f) {
    sure(l, at, a);
    if (!a.type) { /* a bare number takes the type by itself, if it fits. A type with a number in it takes it as an Int */
        if (is_num(want)) return coerce(l, at, a, want);
        a = settle(l, at, a, NULL);
    }
    if (a.type == want) return a;
    if (is_num(a.type) && is_num(want)) {
        if (is_float(a.type) && is_int(want))
            AT(l, at, "%s wants a whole number here, and '%s' is %s; say how to get there, as in round(%s)", f,
               show(l, at), type_text(l, a.type), show(l, at));
        return op1(l, at, O_FROM, want, want, a);
    }
    if (!special(a.type) && !special(want)) return a;
    Type **arg = arena_get(l->g->keep, sizeof *arg);
    *arg = want;
    Type *as = make_struct(l, type_in(l->g->base, "Type"), arg, at);
    Block *now = l->out;
    int before = now->n;
    Atom v[2] = {of(let(l, at, O_MAKE, as, as, 0)->out), a};
    l->via = l->g->base;
    Atom r = call(l, at, "convert", v, NULL, 2, want, false);
    if (r.type == want) return r;
    now->n = before;
    return a;
}
static Atom library_call(L *l, const Node *n, const Space *from, const char *s, Type *want) {
    G *g = l->g;
    Ly *ly = l->ly;
    const Node *args = n->kid[1];
    Def *d = defs_of(g, s);
    while (d && d->home != from) d = d->next;
    if (!d)
        AT(l, n,
           "'%s' is not in the list of library %s; add it there as its documentation has it, as in %s(x: i32) -> i32",
           s, from->unit->name, s);
    const Unit *u = l->g->now->unit;
    if (u->package && !u->foreign) /* also if the list is in a file of Lily's own */
        AT(l, n,
           "the package %s calls other libraries, which can do anything at all, but was not approved for that; if that "
           "is wanted, approve it again with --allow=foreign",
           u->name);
    const char *name = show(l, n->kid[0]);
    if (d->open_end ? args->n < d->nparam : args->n != d->nparam)
        AT(l, n, "%s takes %s%d value%s, and here are %d", name, d->open_end ? "at least " : "", d->nparam,
           d->nparam == 1 ? "" : "s", args->n);
    if (args->n > 32) AT(l, n, "I can hand over at most 32 values to another library");
    Atom v[33];
    Node *more = NULL;
    Buf key = {0};
    for (int i = 0; i < args->n; i++) {
        const Node *a = args->kid[i], *x = bare(a);
        if (a->kind == N_NAMED) AT(l, a, "a C function knows its values by their order, without names");
        bool var = is_var(a), takes_var = false;
        const Node *p = i < d->nparam ? pattern(d->params->kid[i], &takes_var) : NULL;
        Space *here = enter(l->g, d->from); /* the types mean what they mean in the file with the list */
        Type *w = p ? resolve(l, p, true) : NULL;
        enter(l->g, here);
        int had = l->out->n, temps = l->temps;
        v[i] = expr(l, x, w);
        if (v[i].type == NOTHING) AT(l, x, "'%s' gives no value to hand over", show(l, x));
        if (p && !var && !takes_var) v[i] = as_c_wants(l, x, v[i], w, name);
        if (!p) { /* after the ..., nothing says what it should be */
            sure(l, x, v[i]);
            if (!v[i].type && v[i].kind == A_INT)
                AT(l, x, "nothing says which size of whole number %s takes here, so say it, as in i32(%s)", name,
                   show(l, x));
            v[i] = settle(l, x, v[i], NULL);
            buf_fmt(&key, "%s%p ", var ? "var " : "", (void *)v[i].type);
        }
        if (var && x->kind != N_NAME && root_of(x)->kind == N_NAME) { /* only its type was wanted */
            for (int q = had; q < l->out->n; q++)
                if (l->out->at[q]->kind == I_LET) names_drop(&l->names, l->out->at[q]->out->name);
            l->out->n = had;
            l->temps = temps;
        }
    }
    if (args->n > d->nparam) { /* one signature for each way to fill the ... */
        const char *which = symbol_entry(ly, key.data, key.len)->text;
        Def *o = d->fuller;
        while (o && o->filled != which) o = o->fuller;
        if (!o) {
            Arena *was = ly->arena;
            ly->arena = g->keep;
            more = node_new(ly, N_LIST, n->line, n->col, 0);
            o = arena_get(g->keep, sizeof *o);
            *o = *d;
            for (int i = 0; i < args->n; i++) {
                if (i < d->nparam) {
                    node_add(ly, more, d->params->kid[i]);
                    continue;
                }
                const char *letter = arena_fmt(g->keep, "type %d", i);
                o->types = bind_type(g->keep, o->types, letter, v[i].type);
                Node *t = node_new(ly, N_NAME, n->line, n->col, 1, node_str(ly, letter, n->line, n->col));
                if (is_var(args->kid[i]))
                    t = node_new(ly, N_UNARY, n->line, n->col, 2, node_str(ly, "var", n->line, n->col), t);
                node_add(ly, more,
                         node_new(ly, N_NAMED, n->line, n->col, 2,
                                  node_str(ly, arena_fmt(g->keep, "x%d", i + 1), n->line, n->col), t));
            }
            o->params = more;
            o->nparam = args->n;
            o->made = NULL;
            o->fuller = d->fuller;
            o->filled = which;
            d->fuller = o;
            Def **at = place_of_defs(g, s);
            while (*at) at = &(*at)->next;
            o->next = NULL;
            *at = o;
            ly->arena = was;
        }
        d = o;
    }
    buf_free(&key);
    l->via = d->home;
    l->only = d;
    l->handed = args;
    return call(l, n, s, v, NULL, args->n, want, true);
}
