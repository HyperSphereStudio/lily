/* A part of lower.c. What a type in the source means, and choices as types: T or E, T?, and named ones. */

/* ---- types */
static Type *resolve(L *, const Node *, bool must);
static Type *resolve_choice(L *, const Node *, bool must);
static Type *make_choice(L *, const Node *, Type **, int, const char *, Type *into);
static int parts(const Node *, const Node **, int, int);
static Type *resolve_arrow(L *, const Node *, bool must);
static int function_in(L *, const Node *, Arrow *, Type *);
static TypeDef *tuple_def(G *, const Node *, int);
static Type *count_type(G *, long long);
static bool is_count(const Node *), is_ntuple(const Node *), is_tuple(const Type *), count_of(L *, const Node *, const TypeBind *, long long *);
static Type *resolve_ntuple(L *, const Node *, bool must);
static bool in_base(const L *, const Type *, const char *);
static int fits_count(L *, const Node *, Type *, TypeBind **), fits_ntuple(L *, const Node *, Type *, TypeBind **);
static TypeDef *type_in(const Space *s, const char *n) {
    TypeDef *d = s->types;
    while (d && !is_same(d->name, n)) d = d->next;
    return d;
}
static bool no_base(const G *g) { return !g->base->unit->tree->kid[0]->n; }
/* A type that the compiler needs for what somebody wrote */
static TypeDef *base_type(L *l, const Node *at, const char *s) {
    TypeDef *d = type_in(l->g->base, s);
    if (!d) AT(l, at, "this is made with %s, from the library base, and the context '%s' does not load that. For everyone there to have it, the context says: public use base", s, ly_target->name);
    return d;
}
/* A name means what this file says. Failing that, what the one package it uses says. Two packages: the reader must be told which. */
static TypeDef *typedef_of(G *g, const char *n) {
    TypeDef *d = type_in(g->now, n), *e;
    if (d) return d;
    for (int i = 0; i < g->now->unit->nuse; i++)
        if ((e = type_in(g->now->use[i], n)) && e->shared) {
            if (d)
                ly_fail(g->ly, g->line, 0, "'%s' is in both %s and %s; write %s.%s or %s.%s", n, d->from->unit->name,
                        e->from->unit->name, d->from->unit->name, n, e->from->unit->name, n);
            d = e;
        }
    if (!d && g->base && g->base != g->now && (e = type_in(g->base, n)) && e->shared) d = e;
    return d;
}
static Space *used(G *g, const Node *n) {
    if (n->kind == N_NAME && library_named(g, str(n))) return library_named(g, str(n));
    if (n->kind == N_NAME)
        for (int i = 0; i < g->now->unit->nuse; i++)
            if (is_same(g->now->use[i]->unit->name, str(n))) return g->now->use[i];
    if (is_name(n, "base")) return g->base;
    return NULL;
}
static bool defines(const G *, const Space *, const char *, bool outside);
/* context.lanes or linear.solve: where to look for it. For context it is the highest of the contexts below this code that has it */
static Space *place_of(G *g, const Node *n) {
    if (!is_name(n->kid[0], "context")) return used(g, n->kid[0]);
    const Target *t = g->m->context->target;
    const char *s = n->kid[1]->text;
    for (int i = t->nlayer - 1; i >= 0; i--)
        for (int k = 0; k < g->nspace; k++) {
            Space *const at = &g->space[k];
            if (at->unit != t->layer[i]) continue;
            const Bind *c = find(at->consts, s);
            const TypeDef *d = type_in(at, s);
            if ((c && c->shared) || (d && d->shared) || defines(g, at, s, true)) return at;
        }
    return NULL;
}
/* type Meters = f64: only another name */
static bool other_name(const TypeDef *d) {
    const Node *b = d->node->kid[3];
    return b->kind != N_NONE && b->kind != N_BLOCK && b->kind != N_CALL && !(b->kind == N_BINARY && is_same(b->kid[0]->text, "or"));
}
static TypeDef *truly(G *g, TypeDef *d) { /* if it is another name for a type of somebody's, that one */
    for (int deep = 0; d && !d->nparam && other_name(d) && d->node->kid[3]->kind == N_NAME && deep < 20; deep++) {
        Space *was = g->now;
        g->now = d->from;
        TypeDef *e = typedef_of(g, str(d->node->kid[3]));
        g->now = was;
        if (!e) break;
        d = e;
    }
    return d;
}
static TypeDef *named_type(L *l, const Node *n) { /* Sphere or shapes.Sphere */
    l->g->line = n->line;
    if (n->kind == N_NAME && n->n > 1 && is_same(n->kid[1]->text, "base")) return type_in(l->g->base, str(n));
    if (n->kind == N_NAME) return truly(l->g, typedef_of(l->g, str(n)));
    Space *s = n->kind == N_FIELD ? place_of(l->g, n) : NULL;
    if (!s) return NULL;
    TypeDef *d = type_in(s, n->kid[1]->text);
    if (d && !d->shared)
        AT(l, n, "%s keeps the type '%s' to itself; its author would have to mark it public", s->unit->name, d->name);
    return truly(l->g, d);
}
static Type *lookup_type(TypeBind *b, const char *n) {
    while (b && !is_same(b->name, n)) b = b->next;
    return b ? b->type : NULL;
}
static TypeBind *bind_type(Arena *a, TypeBind *next, const char *n, Type *t) {
    TypeBind *b = arena_get(a, sizeof *b);
    b->next = next;
    b->name = n;
    b->type = t;
    return b;
}
static Space *enter(G *g, Space *s) { /* go to another file: its names, and its text for messages */
    Space *was = g->now;
    g->now = s;
    g->ly->file = s->unit->file;
    g->ly->src = s->unit->src;
    g->ly->len = s->unit->len;
    return was;
}
/* Does a value of type t hold one of type in? A type that is still being made may. Without lists: only directly, and not where a mutable
   one lies elsewhere. Types can lead in circles, so each is looked at once. */
typedef struct { const Type **at; int n, cap; } TypesSeen;
static bool leads(Arena *a, TypesSeen *seen, const Type *t, const Type *in, bool lists) {
    if (!lists && t->mutable && t != in) return false;
    if (t == in) return true;
    if (lists && t->kind == T_ARRAY) return leads(a, seen, t->elem, in, lists);
    if (t->kind != T_STRUCT && t->kind != T_CHOICE) return false;
    if (t->nfield < 0) return true;
    for (int i = 0; i < seen->n; i++)
        if (seen->at[i] == t) return false;
    PUSH(a, seen->at, seen->n, seen->cap, t);
    for (int i = 0; i < t->nfield; i++)
        if (leads(a, seen, t->ftype[i], in, lists)) return true;
    return false;
}
static Type *part_type(const Type *t, int i) {
    return t->boxed && t->boxed[i] ? t->ftype[i]->elem : t->ftype[i];
} /* as the source sees it */
static bool same_all(Type *const *arg, int n) {
    for (int i = 1; i < n; i++)
        if (arg[i] != arg[0]) return false;
    return true;
}
static Type *make_struct(L *l, TypeDef *d, Type **arg, const Node *at) {
    G *g = l->g;
    if (other_name(d)) {
        if (++l->ly->depth > LILY_DEEPEST) AT(l, at, "'%s' is only another name for itself", d->name);
        if (d->node->kid[3]->kind == N_ARROW) AT(l, at, "a function type cannot have another name yet; please write it out where it is needed, as in f: Int -> Bool");
        TypeBind *env = l->types;
        l->types = NULL;
        for (int k = 0; k < d->nparam; k++) l->types = bind_type(g->keep, l->types, d->param[k], arg[k]);
        Space *from = enter(g, d->from);
        Type *t = resolve(l, d->node->kid[3], true);
        enter(g, from);
        l->types = env;
        l->ly->depth--;
        return t;
    }
    for (int i = 0; i < d->nmade; i++) {
        bool same = true;
        for (int k = 0; k < d->nparam; k++) same &= d->made[i]->arg[k] == arg[k];
        if (same) return d->made[i];
    }
    Arena *was = l->ly->arena;
    l->ly->arena = g->keep;
    TypeBind *env = l->types;
    l->types = NULL;
    Type *t = arena_get(g->keep, sizeof *t);
    t->kind = T_STRUCT;
    t->def = d->node;
    t->tuple = d->tuple;
    t->mutable = marked(d->node->kid[0], "mutable");
    t->narg = d->nparam;
    t->arg = arena_get(g->keep, ((size_t)d->nparam + 1) * sizeof(Type *));
    const char *name = d->name;
    for (int k = 0; k < d->nparam; k++) {
        t->arg[k] = arg[k];
        l->types = bind_type(g->keep, l->types, d->param[k], arg[k]);
        if (!d->tuple || d->nparam < 4 || !same_all(arg, d->nparam)) name = arena_fmt(g->keep, "%s_%s", name, arg[k]->name);
        else if (!k) name = arena_fmt(g->keep, "NTuple_%s_%d", arg[0]->name, d->nparam); /* NTuple[u16, 260] */
    }
    if (strlen(name) > 4000)
        AT(l, at,
           "this type is made of too many others to be of use; does a function call itself with something that wraps "
           "its own value?");
    if (!is_same(name, "none")) name = unique(g->keep, &g->type_names, name);
    t->name = name;
    t->id = g->m->nstruct;
    t->nfield = -1;
    t->home = d->from;
    Space *asked = enter(g, d->from);
    PUSH(g->keep, d->made, d->nmade, d->cap, t);
    const Node *b = d->node->kid[3];
    if (b->kind == N_BINARY && is_same(b->kid[0]->text, "or")) { /* type Figure = Circle or Box */
        const Node *p[256];
        Type *alt[256];
        int n = parts(b, p, 0, 256);
        if (n > 200) AT(l, b, "a choice can have at most 200 parts");
        if (++l->ly->depth > LILY_DEEPEST) AT(l, at, "these types are nested deeper than I can follow");
        t->kind = T_CHOICE;
        for (int i = 0; i < n; i++) {
            const Node *q = p[i]->kind == N_CALL ? p[i]->kid[0] : p[i];
            TypeDef *part = q->kind == N_NAME ? type_in(d->from, str(q)) : NULL;
            if (part && part->whole == d && part->nparam) { /* Some of Option[Int] is a Some[Int] */
                Type **its = arena_get(g->keep, (size_t)part->nparam * sizeof *its);
                for (int k = 0; k < part->nparam; k++) its[k] = lookup_type(l->types, part->param[k]);
                alt[i] = make_struct(l, part, its, at);
            } else alt[i] = resolve(l, q, true);
        }
        if (t->mutable) AT(l, b, "a choice cannot be mutable itself; the types in it can: mutable type %s: ...", str(p[0]->kind == N_CALL ? p[0]->kid[0] : p[0]));
        make_choice(l, b, alt, n, name, t);
        l->ly->depth--;
        l->types = env;
        l->ly->arena = was;
        enter(g, asked);
        return t;
    }
    if (b->kind == N_NONE)
        b = node_new(l->ly, N_BLOCK, b->line, b->col, 1,
                     node_new(l->ly, N_LIST, b->line, b->col, 0)); /* a type without parts, such as Timeout */
    if (b->kind != N_BLOCK)
        ly_fail(l->ly, d->node->line, d->node->col, "I can only do this with types made of fields so far");
    const Node *fields = b->kid[0];
    int n = fields->n;
    t->field = arena_get(g->keep, ((size_t)n + 1) * sizeof(char *));
    t->ftype = arena_get(g->keep, ((size_t)n + 1) * sizeof(Type *));
    if (++l->ly->depth > LILY_DEEPEST) AT(l, at, "these types are nested deeper than I can follow");
    for (int i = 0; i < n; i++) {
        const Node *f = fields->kid[i];
        if (f->kind != N_DECLARE) AT(l, f, "a type is made of lines like 'name: Type'");
        for (int k = 0; k < f->kid[3]->n; k++) {
            not_both(l, f->kid[3]->kid[k], fields);
            t->rules |= !layout_word(f->kid[3]->kid[k], fields, false);
        }
        for (int k = 0; k < i; k++)
            if (is_same(t->field[k], f->kid[1]->text)) AT(l, f, "'%s' has two fields named '%s'", d->name, t->field[k]);
        t->field[i] = f->kid[1]->text;
        t->ftype[i] = resolve(l, f->kid[2], true);
        if (t->ftype[i]->kind >= T_STRUCT &&
            leads(l->ly->arena, &(TypesSeen){0}, t->ftype[i], t, false)) { /* a tree: the part is kept as a list of one, which has a size */
            if (t->ftype[i]->kind == T_STRUCT)
                AT(l, f,
                   "'%s' would always contain itself, so none could ever be made; use %s? if it may be missing, or a "
                   "list",
                   d->name, type_text(l, t->ftype[i]));
            if (t->mutable) continue;
            if (!t->boxed) t->boxed = arena_get(g->keep, (size_t)n + 1);
            t->boxed[i] = true;
            t->ftype[i] = type_array(l->ly, t->ftype[i]);
        }
    }
    l->ly->depth--;
    t->nfield = n;
    for (int i = 0; i < n; i++) t->loops |= leads(l->ly->arena, &(TypesSeen){0}, t->ftype[i], t, true);
    note_layout(l, t, d->node->kid[2], fields);
    if (core_cells(t) > MOST_CELLS)
        AT(l, t->def,
           "one %s would take more than %d numbers, which is too many for a single value; keep them in a list", d->name,
           MOST_CELLS);
    t->id = g->m->nstruct;
    PUSH(g->keep, g->m->structs, g->m->nstruct, g->m->capstruct, t);
    l->types = env;
    l->ly->arena = was;
    enter(g, asked);
    return t;
}
static const Node *taken(const Node *arrow, int i, int *n) { /* (A, B) -> C: what it takes, one by one */
    const Node *a = arrow->kid[0];
    *n = a->kind == N_TUPLE ? a->kid[0]->n : 1;
    return i >= *n ? NULL : a->kind == N_TUPLE ? a->kid[0]->kid[i] : a;
}
static Type *resolve_arrow(L *l, const Node *n, bool must) {
    G *g = l->g;
    int k;
    taken(n, 0, &k);
    Type **takes = arena_get(g->keep, ((size_t)k + 1) * sizeof *takes);
    for (int i = 0; i < k; i++)
        if (!(takes[i] = resolve(l, taken(n, i, &k), must))) return NULL;
    Type *gives = is_name(n->kid[1], "nothing") ? NOTHING : resolve(l, n->kid[1], must);
    if (!gives) return NULL;
    for (Arrow *a = g->arrows; a; a = a->next)
        if (a->n == k && a->gives == gives && !memcmp(a->takes, takes, (size_t)k * sizeof *takes)) return a->type;
    Arena *was = l->ly->arena;
    l->ly->arena = g->keep;
    Arrow *a = arena_get(g->keep, sizeof *a);
    Type *t = arena_get(g->keep, sizeof *t);
    *a = (Arrow){.next = g->arrows, .type = t, .takes = takes, .gives = gives, .n = k};
    g->arrows = a;
    const char *name = "function";
    for (int i = 0; i < k; i++) name = arena_fmt(g->keep, "%s_%s", name, takes[i]->name);
    *t = (Type){.kind = T_CHOICE, .named = true, .arrow = a, .id = g->m->nstruct};
    t->name = unique(g->keep, &g->type_names, arena_fmt(g->keep, "%s_to_%s", name, gives->name));
    PUSH(g->keep, g->m->structs, g->m->nstruct, g->m->capstruct, t);
    function_in(l, n, a, &ly_none); /* nobody is ever this one, but it makes every such value the same size */
    l->ly->arena = was;
    return t;
}
static bool array_name(const char *s) { return is_same(s, "Array"); }
/* Array[T, N]: with one dimension it is a list, which the compiler knows by itself. With more it is a type of the base library. */
static Type *resolve_array(L *l, const Node *n, bool must) {
    const Node *a = n->kid[1];
    long long dims = 1;
    if (a->n > 2) AT(l, n, "Array takes the type of its values, and how many dimensions it has, as in Array[Real, 2]");
    if (a->n == 2 && !count_of(l, a->kid[1], l->types, &dims)) {
        if (must) AT(l, a->kid[1], "how many dimensions an array has is a whole number, as in Array[Real, 2], and I can't work out '%s'", show(l, a->kid[1]));
        return NULL;
    }
    if (dims < 1) AT(l, a->kid[1], "an array has at least one dimension");
    Type *e = resolve(l, a->kid[0], must);
    if (!e) return NULL;
    if (dims > 1) {
        Type *arg[2] = {e, count_type(l->g, dims)};
        return make_struct(l, base_type(l, n, "Array"), arg, n);
    }
    Arena *was = l->ly->arena;
    l->ly->arena = l->g->keep;
    Type *t = type_array(l->ly, e);
    l->ly->arena = was;
    return t;
}
static int fits(L *, const Node *, Type *, TypeBind **);
static int fits_array(L *l, const Node *p, Type *t, TypeBind **env) {
    const Node *a = p->kid[1];
    const bool more = in_base(l, t, "Array");
    if ((!is_list(t) && !more) || (more && a->n == 1)) return -1;
    const int k = fits(l, a->kid[0], more ? t->arg[0] : t->elem, env), d = a->n == 1 ? 3 : fits_count(l, a->kid[1], more ? t->arg[1] : count_type(l->g, 1), env);
    return k < 0 || d < 0 ? -1 : k == 3 && d == 3 ? 3 : 2;
}
/* which of the functions in an arrow is this? A new one is added */
static int function_in(L *l, const Node *at, Arrow *a, Type *f) {
    G *g = l->g;
    Arena *was = l->ly->arena;
    l->ly->arena = g->keep;
    Type *one = type_array(l->ly, f);
    l->ly->arena = was;
    for (int i = 0; i < a->type->nfield; i++)
        if (a->type->ftype[i] == one) return i;
    int n = a->type->nfield, c1 = a->cap, c2 = a->cap, n1 = n, n2 = n;
    l->ly->arena = g->keep;
    at = node_new(l->ly, N_NAME, at->line, at->col, 1,
                  node_str(l->ly, "the function", at->line, at->col)); /* the line itself may be gone by then */
    l->ly->arena = was;
    PUSH(g->keep, a->at, n1, c1, at);
    PUSH(g->keep, a->from, n2, c2, g->now);
    PUSH(g->keep, a->type->ftype, a->type->nfield, a->cap, one);
    return n;
}
/* what is between the brackets of a type: a type or a number */
static Type *type_part(L *l, const Node *n, bool must) {
    const Type *t = n->kind == N_NAME ? lookup_type(l->types, str(n)) : NULL;
    long long k;
    if (t && t->counts) return (Type *)t;
    return !is_count(n) ? resolve(l, n, must) : count_of(l, n, l->types, &k) ? count_type(l->g, k) : NULL;
}
static Type *resolve(L *l, const Node *n, bool must) {
    if (n->kind == N_NAME) {
        Type *t = lookup_type(l->types, str(n));
        if (t && t->counts) {
            if (must) AT(l, n, "'%s' is a number here, not a type", str(n));
            return NULL;
        }
        if (t) return t;
        if ((t = type_base(str(n)))) return t;
        TypeDef *d = typedef_of(l->g, str(n));
        if (d && !d->nparam) return make_struct(l, d, NULL, n);
        if (d && must) AT(l, n, "'%s' needs its types, as in %s[f64]", d->name, d->name);
        Concept *c = about_one(l, n);
        if (c) return any_of(l, c, n);
        if (must) AT(l, n, "I don't know a type named '%s'%s", str(n), mean(l, str(n), false, false, true));
        return NULL;
    }
    if (n->kind == N_FIELD) {
        const Fact *f = is_name(n->kid[0], "context") ? target_fact(l->g->m->context->target, n->kid[1]->text) : NULL;
        if (f && f->kind == FACT_TYPE) return &ly_type[f->number]; /* context.Pointer */
        if (must && is_name(n->kid[0], "context")) need(l, n, n->kid[1]->text);
        TypeDef *d = named_type(l, n);
        if (d && !d->nparam) return make_struct(l, d, NULL, n);
        Concept *c = about_one(l, n);
        if (c) return any_of(l, c, n);
        if (must) AT(l, n, "I don't know a type '%s'", show(l, n));
        return NULL;
    }
    if (is_ntuple(n)) return resolve_ntuple(l, n, must);
    if (n->kind == N_INDEX && (n->kid[0]->kind == N_NAME || n->kid[0]->kind == N_FIELD)) {
        const char *base = n->kid[0]->kind == N_NAME ? str(n->kid[0]) : "";
        const Node *a = n->kid[1];
        if (array_name(base) && a->n) return resolve_array(l, n, must);
        TypeDef *d = named_type(l, n->kid[0]);
        if (d && a->n == d->nparam && d->nparam) {
            Type **arg = arena_get(l->ly->arena, (size_t)a->n * sizeof *arg);
            for (int i = 0; i < a->n; i++) {
                if (!(arg[i] = type_part(l, a->kid[i], must))) return NULL;
            }
            return make_struct(l, d, arg, n);
        }
        if (must && type_base(base)) AT(l, n, "I can't work with units yet, such as '%s'", show(l, n));
    }
    if (n->kind == N_MAYBE || (n->kind == N_BINARY && is_same(n->kid[0]->text, "or")))
        return resolve_choice(l, n, must);
    if (n->kind == N_ARROW) return resolve_arrow(l, n, must);
    if (n->kind == N_TUPLE) { /* (Int, Text) */
        const Node *a = n->kid[0];
        TypeDef *d = tuple_def(l->g, n, a->n);
        Type **arg = arena_get(l->ly->arena, (size_t)a->n * sizeof *arg);
        for (int i = 0; i < a->n; i++)
            if (!(arg[i] = resolve(l, a->kid[i], must))) return NULL;
        return make_struct(l, d, arg, n);
    }
    if (must) AT(l, n, "I can't work with this type yet: '%s'", show(l, n));
    return NULL;
}
static bool unknown_letter(L *l, const char *s) {
    for (int i = 0; l->unknown && i < l->unknown->nparam; i++)
        if (is_same(l->unknown->param[i], s)) return true;
    if (strchr(s, ' ')) return true; /* some Shape: see interfaces.c */
    return s[0] && !s[1] && !type_base(s) &&
           !type_in(l->g->now, s); /* a letter stands for any type, unless this very file says otherwise */
}
static TypeDef *def_of(const Type *t) { /* where a type of somebody's own was written down */
    if (!t || (t->kind != T_STRUCT && t->kind != T_CHOICE) || !t->def || !t->home || t->calls) return NULL;
    if (t->tuple) return NULL;
    TypeDef *d = ((Space *)t->home)->types;
    while (d && d->node != t->def) d = d->next;
    return d;
}
/* Cash and Card(...) are different types, but both are a Payment, so together they are Payments. NULL if they have nothing in common */
static Type *both_are(L *l, Type *a, Type *b, const Node *at) {
    if (!a || !b || a == b) return a;
    if (promotes(l) && wider(a, b)) return wider(a, b);
    if (a->kind == T_CHOICE && accepts(a, b)) return a;
    if (b->kind == T_CHOICE && accepts(b, a)) return b;
    const TypeDef *x = def_of(a), *y = def_of(b);
    return x && y && x->whole && x->whole == y->whole && !x->whole->nparam ? make_struct(l, x->whole, NULL, at) : NULL;
}
/* The one thing that want asks for and that d makes, such as Some[Int] in Option[Int]. */
static Type *wanted_as(const TypeDef *d, Type *want) {
    if (!want || (want->kind != T_STRUCT && want->kind != T_CHOICE)) return NULL;
    if (want->def == d->node) return want;
    Type *t = NULL;
    for (int i = 0; want->kind == T_CHOICE && i < want->nfield && !t; i++) t = wanted_as(d, want->ftype[i]);
    return t;
}
/* ---- choices as types: T or E, T?, and named ones such as type Figure = Circle or Box */
static bool no_result(const Type *t) { return t->kind == T_NOTHING || (can_fail(t) && t->ftype[0]->kind == T_NOTHING); }
/* Can a value of type s be kept in a t? A result stays a result: what was asked for never turns into a failure. */
static bool accepts(const Type *t, const Type *s) {
    if (t == s) return true;
    if (t->kind != T_CHOICE) return false;
    if (t->arrow) return s->kind == T_STRUCT && s->calls;
    for (int i = 0; i < t->nfield; i++)
        if (t->ftype[i] == s || (t->ftype[i]->kind == T_CHOICE && accepts(t->ftype[i], s))) return true;
    if (s->kind != T_CHOICE || (can_fail(s) && (!can_fail(t) || !accepts(t->ftype[0], s->ftype[0])))) return false;
    for (int i = can_fail(s); i < s->nfield; i++)
        if (!accepts(t, s->ftype[i])) return false;
    return true;
}
static Type *make_choice(L *l, const Node *at, Type **alt, int n, const char *name, Type *into) {
    Arena *a = l->g->keep;
    Type **one = arena_get(a, (size_t)n * sizeof *one);
    int k = 0;
    for (int i = 0; i < n; i++) { /* the same thing twice is one thing */
        if (alt[i]->kind == T_NOTHING && (i || name)) AT(l, at, "'nothing' can only be the result, which comes first");
        if (can_fail(alt[i]) && (i || name || alt[i]->ftype[alt[i]->nfield - 1] != &ly_none))
            AT(l, at, "one result sits inside another here; list everything once, as in A or B or C");
        if (alt[i] == into) AT(l, at, "'%s' would contain itself, so it would have no size", name);
        bool again = false;
        for (int j = 0; j < k; j++) again |= one[j] == alt[i];
        if (again && i < 2) AT(l, at, "%s cannot be both the result and the way it goes wrong", type_text(l, alt[i]));
        if (!again) one[k++] = alt[i];
    }
    if (k > 200) AT(l, at, "a choice can have at most 200 parts");
    if (!name)
        for (Type *t = one[0]->choices; t; t = t->next_choice)
            if (t->nfield == k && !memcmp(t->ftype, one, (size_t)k * sizeof *one)) return t;
    Type *t = into ? into : arena_get(a, sizeof *t);
    t->kind = T_CHOICE;
    t->named = name != NULL;
    t->ftype = one;
    t->nfield = k;
    t->name = name;
    if (!name) {
        t->name = one[0]->name;
        for (int i = 1; i < k; i++) t->name = arena_fmt(a, "%s_or_%s", t->name, one[i]->name);
        t->next_choice = one[0]->choices;
        one[0]->choices = t;
    }
    t->id = l->g->m->nstruct;
    PUSH(a, l->g->m->structs, l->g->m->nstruct, l->g->m->capstruct, t);
    return t;
}
static int parts_of_or(const Node *n, const Node **out, int k, int most) {
    if (n->kind == N_BINARY && is_same(n->kid[0]->text, "or")) {
        k = parts_of_or(n->kid[1], out, k, most);
        n = n->kid[2];
    }
    if (k < most) out[k] = n;
    return k + 1;
}
/* A or B or C -> A, B, C. none goes last wherever it stands, so Int?, Int or none, and none or Int are one type */
static int parts(const Node *n, const Node **out, int k, int most) {
    k = parts_of_or(n, out, k, most);
    for (int i = 0; i + 1 < k && k <= most; i++)
        if (is_name(out[i], "none")) {
            const Node *none = out[i];
            memmove(out + i, out + i + 1, (size_t)(k - i - 1) * sizeof *out);
            out[k - 1] = none;
            break;
        }
    return k;
}
static Type *resolve_choice(L *l, const Node *n, bool must) {
    Type *t[256];
    const Node *p[256];
    int k = parts(n->kind == N_MAYBE ? n->kid[0] : n, p, 0, 256); /* (A or B)? is A, B or none */
    if (k > 200) AT(l, n, "a choice can have at most 200 parts");
    if (n->kind == N_MAYBE) t[k] = &ly_none;
    for (int i = 0; i < k; i++)
        if (!(t[i] = !i && is_name(p[i], "nothing") ? NOTHING : resolve(l, p[i], must))) return NULL;
    return make_choice(l, n, t, k + (n->kind == N_MAYBE), NULL, NULL);
}
static bool has_letter(L *l, const Node *n) {
    if (n->kind == N_NAME) return unknown_letter(l, str(n));
    if (n->kind == N_INDEX) {
        for (int i = 0; i < n->kid[1]->n; i++)
            if (has_letter(l, n->kid[1]->kid[i])) return true;
        return false;
    }
    if (n->kind == N_ARROW) return true;
    if (n->kind == N_TUPLE) {
        for (int i = 0; i < n->kid[0]->n; i++)
            if (has_letter(l, n->kid[0]->kid[i])) return true;
        return false;
    }
    if (n->kind == N_MAYBE || n->kind == N_BINARY)
        for (int i = 0; i < n->n; i++)
            if (has_letter(l, n->kid[i])) return true;
    return false;
}
/* How well a type fits a pattern: 3 exact, 2 partly known, 1 an unknown letter, -1 not at all */
/* the type that a function says it takes in place i: Int in (x: Int) => x > 0 */
static Type *says_it_takes(L *l, const Type *f, int i, int n) {
    const Def *one = NULL;
    for (const Def *d = f->home ? defs_of(l->g, f->calls) : NULL; d; d = d->next) {
        if (!is_same(d->name, f->calls) || d->home != f->home || d->nparam != f->nfield + n) continue;
        if (one) return NULL;
        one = d;
    }
    bool var;
    const Node *p = one ? pattern(one->params->kid[f->nfield + i], &var) : NULL;
    if (!p || p->kind == N_ARROW) return NULL;
    Space *here = enter(l->g, one->from);
    TypeBind *was = l->types;
    l->types = one->types;
    Type *t = resolve(l, p, false);
    l->types = was;
    enter(l->g, here);
    return t;
}
/* Nothing can be of a type with fields that was never made, and asking for one must not make it part of the program: most programs
   have nothing to do with Fixed4, but + asks for it. A choice is different, since its parts may be there already. */
static bool never_made(L *l, const Node *p) {
    const TypeDef *d = p->kind == N_NAME && !unknown_letter(l, str(p)) ? named_type(l, p) : NULL;
    return d && !d->nparam && !d->nmade && !other_name(d) && d->node->kid[3]->kind != N_BINARY;
}
static int fits(L *l, const Node *p, Type *t, TypeBind **env) {
    if (p->kind == N_TUPLE) {
        if (!is_tuple(t) || t->nfield != p->kid[0]->n) return -1;
        int r = 3;
        for (int i = 0; i < t->nfield; i++) {
            const int k = fits(l, p->kid[0]->kid[i], t->arg[i], env);
            if (k < 0) return -1;
            if (k < 3) r = 2;
        }
        return r;
    }
    if (is_count(p)) return fits_count(l, p, t, env);
    if (is_ntuple(p)) return fits_ntuple(l, p, t, env);
    if (p->kind == N_ARROW) {
        if (t->kind == T_STRUCT && t->calls) { /* f: Real -> Real; what it takes is checked where it is called */
            int many, k = 0;
            taken(p, 0, &many);
            for (int i = 0; i < many; i++) {
                const Node *q = taken(p, i, &k);
                Type *w = open_type(l, q, *env) ? says_it_takes(l, t, i, many) : NULL;
                if (w) fits(l, q, w, env);
            }
            return 2;
        }
        int n;
        taken(p, 0, &n);
        if (!t->arrow || t->arrow->n != n) return -1;
        for (int i = 0; i < n; i++)
            if (fits(l, taken(p, i, &n), t->arrow->takes[i], env) < 0) return -1;
        return is_name(p->kid[1], "nothing")                  ? (t->arrow->gives == NOTHING ? 2 : -1)
               : fits(l, p->kid[1], t->arrow->gives, env) < 0 ? -1
                                                              : 2;
    }
    if (p->kind == N_NAME && unknown_letter(l, str(p))) {
        Type *b = lookup_type(*env, str(p));
        if (b) return b == t ? 1 : -1;
        *env = bind_type(l->g->keep, *env, str(p), t);
        return 1;
    }
    if (p->kind == N_INDEX && (p->kid[0]->kind == N_NAME || p->kid[0]->kind == N_FIELD)) {
        const char *base = p->kid[0]->kind == N_NAME ? str(p->kid[0]) : "";
        const Node *a = p->kid[1];
        if (array_name(base) && a->n) return fits_array(l, p, t, env);
        TypeDef *d = named_type(l, p->kid[0]);
        if (d && d->nparam && other_name(d)) {
            if (has_letter(l, p)) AT(l, p, "%s is only another name; where a type is left open, please write out what it stands for", d->name);
            return resolve(l, p, true) == t ? 3 : -1;
        }
        if (d && d->nparam == a->n) {
            TypeDef *part = t->def != d->node ? def_of(t) : NULL;
            if (part && part->whole == d) { /* a Some[Int] where an Option[T] is asked for */
                for (int i = 0; i < part->nparam; i++)
                    for (int k = 0; k < d->nparam; k++)
                        if (is_same(part->param[i], d->param[k]) && fits(l, a->kid[k], t->arg[i], env) < 0) return -1;
                return 2;
            }
            if ((t->kind != T_STRUCT && t->kind != T_CHOICE) || t->def != d->node) return -1;
            int r = 3;
            for (int i = 0; i < a->n; i++) {
                int k = fits(l, a->kid[i], t->arg[i], env);
                if (k < 0) return -1;
                if (k < 3) r = 2;
            }
            return r;
        }
    }
    if (has_letter(l, p) && (p->kind == N_MAYBE || p->kind == N_BINARY)) { /* T or E, with unknowns in it */
        const Node *q[256];
        int n = parts(p->kind == N_MAYBE ? p->kid[0] : p, q, 0, 256);
        if (!can_fail(t) || n > 256 || t->nfield != n + (p->kind == N_MAYBE) ||
            (p->kind == N_MAYBE && t->ftype[n] != &ly_none))
            return -1;
        for (int i = 0; i < n; i++)
            if (fits(l, q[i], t->ftype[i], env) < 0) return -1;
        return 2;
    }
    if (never_made(l, p)) return -1;
    return resolve(l, p, true) == t ? 3 : -1;
}

static Atom either(L *, const Node *, Atom, Type *);
static void sure(L *, const Node *, Atom);
