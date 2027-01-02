/* A part of lower.c. Names, guesses for "did you mean ...?", and making instructions. */

/* ---- small helpers */
static const char *show(L *l, const Node *n) {
    Buf b = {0};
    node_show(&b, n);
    const char *s = b.data ? b.data : "";
    size_t k = strlen(s);
    const char *r = k > 80 ? arena_fmt(l->ly->arena, "%.77s...", s) : arena_text(l->ly->arena, s, k);
    buf_free(&b);
    return r;
}
static bool sees(const Space *a, const Space *b);
static void need(L *l, const Node *at, const char *what);
static unsigned hash(const char *s) {
    unsigned h = 2166136261u;
    while (*s) h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}
/* every definition with this name, whichever file it is from */
static Def **place_of_defs(G *g, const char *name) {
    int i = symbol_number(g->ly, name);
    if (i >= g->cdefs) {
        int cap = 2 * i + 1024;
        Def **more = arena_get(g->keep, (size_t)cap * sizeof *more);
        if (g->cdefs) memcpy(more, g->defs, (size_t)g->cdefs * sizeof *more);
        g->defs = more;
        g->cdefs = cap;
    }
    return &g->defs[i];
}
static Def *defs_of(const G *g, const char *name) {
    int i = symbol_number(g->ly, name);
    return i < g->cdefs ? g->defs[i] : NULL;
}
static bool names_add(Arena *a, Names *s, const char *n) { /* false if already there */
    if ((s->n + 1) * 2 > s->cap) {
        Names old = *s;
        s->cap = old.cap ? old.cap * 2 : 16;
        s->n = 0;
        s->at = arena_get(a, (size_t)s->cap * sizeof *s->at);
        for (int i = 0; i < old.cap; i++)
            if (old.at[i]) names_add(a, s, old.at[i]);
    }
    unsigned i = hash(n) & (unsigned)(s->cap - 1);
    while (s->at[i]) {
        if (is_same(s->at[i], n)) return false;
        i = (i + 1) & (unsigned)(s->cap - 1);
    }
    s->at[i] = n;
    s->n++;
    return true;
}
static void names_drop(Names *s, const char *n) {
    unsigned mask = (unsigned)(s->cap - 1), i = hash(n) & mask;
    while (s->at[i] && !is_same(s->at[i], n)) i = (i + 1) & mask;
    if (!s->at[i]) return;
    s->at[i] = NULL;
    s->n--;
    for (unsigned j = (i + 1) & mask; s->at[j]; j = (j + 1) & mask) {
        unsigned want = hash(s->at[j]) & mask;
        if (((j - want) & mask) >= ((j - i) & mask)) {
            s->at[i] = s->at[j];
            s->at[j] = NULL;
            i = j;
        }
    }
}
static bool names_have(const Names *s, const char *n) {
    for (unsigned i = s->cap ? hash(n) & (unsigned)(s->cap - 1) : 0; s->cap && s->at[i];
         i = (i + 1) & (unsigned)(s->cap - 1))
        if (is_same(s->at[i], n)) return true;
    return false;
}
static const char *unique(Arena *a, Names *s, const char *n) {
    const char *c = n;
    /* area, area_2, area_3 ...: the first number that is free, found by halves, since there can be thousands */
    char with[300];
    size_t k = strlen(n);
    if (k > 280) {
        for (int i = 2; !names_add(a, s, c); i++) c = arena_fmt(a, "%s_%d", n, i);
        return c;
    }
    if (names_add(a, s, c)) return c;
#define TAKEN(i) (snprintf(with, sizeof with, "%s_%d", n, i), names_have(s, with))
    int low = 1, high = 2;
    while (TAKEN(high)) low = high, high *= 2;
    while (high - low > 1) {
        int middle = low + (high - low) / 2;
        if (TAKEN(middle)) low = middle;
        else high = middle;
    }
#undef TAKEN
    c = arena_fmt(a, "%s_%d", n, high);
    names_add(a, s, c);
    return c;
}
static bool is_var(const Node *n) { return n->kind == N_UNARY && is_same(n->kid[0]->text, "var"); }
static const Node *bare(const Node *n) { return is_var(n) ? n->kid[1] : n; }
/* ---- "did you mean ...?" */
static int far(const char *a, const char *b) { /* letters to change, add, drop or swap, up to 3 */
    size_t n = strlen(a), m = strlen(b);
    if (n > 40 || m > 40 || n > m + 2 || m > n + 2) return 3;
    int d[42][42];
    for (size_t i = 0; i <= n; i++) d[i][0] = (int)i;
    for (size_t j = 0; j <= m; j++) d[0][j] = (int)j;
    for (size_t i = 1; i <= n; i++)
        for (size_t j = 1; j <= m; j++) {
            int c = (a[i - 1] | 32) != (b[j - 1] | 32), x = d[i - 1][j - 1] + c;
            if (d[i - 1][j] + 1 < x) x = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < x) x = d[i][j - 1] + 1;
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && d[i - 2][j - 2] + 1 < x)
                x = d[i - 2][j - 2] + 1;
            d[i][j] = x;
        }
    return d[n][m];
}
typedef struct {
    const char *want, *best;
    int d;
} Guess;
static void guess(Guess *g, const char *s) {
    if (!s || !*s || is_same(s, g->want)) return;
    int d = far(g->want, s), most = strlen(g->want) < 5 ? 1 : 2;
    if (strlen(g->want) > 1 && strlen(s) > 1 && d <= most &&
        (d < g->d || (d == g->d && g->best && !strncmp(s, g->want, strlen(g->want)) &&
                      strncmp(g->best, g->want, strlen(g->want))))) {
        g->best = s;
        g->d = d;
    }
}
static const char *known(const char *s) { /* the same thing under its name elsewhere */
    static const char *const same[][2] = {
        {"null", "none"},       {"nil", "none"},     {"None", "none"},    {"NULL", "none"},
        {"True", "true"},       {"False", "false"},  {"len", "length"},  {"indices", "eachindex"}, {"filled", "fill(value, n)"},
        {"println", "print"},   {"printf", "print"}, {"puts", "print"},   {"echo", "print"},
        {"int", "Int"},         {"integer", "Int"},  {"float", "Real"},   {"double", "Real"},
        {"number", "Real"},     {"bool", "Bool"},    {"boolean", "Bool"}, {"string", "Text"},
        {"String", "Text"},     {"str", "Text"},     {"range", "0..<n"},  {"end", "last"},   {"begin", "first"}, {"part", "slice"}, {"Long", "Clong"}, {"Size", "Csize"}, {"size_t", "Csize"}, {"substring", "slice"},   {"linspace", "spaced"}, {"linrange", "spaced"},  {"parse", "read(Int, ...)"},
        {"toString", "\"{x}\""}, {"some", "any"}, {"every", "all"}, {"exists", "any"}, {"reduce", "fold"}, {"foldl", "fold"}, {"maximum", "max"}, {"minimum", "min"}, {"append", "add"}, {"push", "add"}, {"pop", "takelast"}, {"reversed", "reverse"}, {"sorted", "sort"}, {"numbered", "enumerate"}, {"indexed", "enumerate"}, {"foreach", "for x in xs: ..."},
        {"dimensions", "ndims"}, {"flatten", "vec"}, {"permute", "permutedims"}, {"tile", "repeat"}, {"roll", "circshift"}, {"row", "g[i, ..]"}, {"column", "g[.., j]"}, {"collapse", "mapslices"}, {"eachline", "mapslices"}, {"runningsum", "cumsum"}, {"runningproduct", "cumprod"}, {"difference", "diff"}, {"repeated", "repeat"}, {"determinant", "det"}, {"trace", "tr"}, {"diagonal", "diag"}, {"kronecker", "kron"}, {"pseudoinverse", "pinv"}, {"condition", "cond"}, {"eigenvalues", "eigvals"}, {"singularvalues", "svdvals"}, {"exponential", "exp"}, {"expm", "exp"}, {"upper", "triu"}, {"lower", "tril"}, {"shape", "size"}, {"concatenate", "[a; b]"}, {"vstack", "vcat"}, {"hstack", "hcat"}, {"dstack", "cat"}, {"argwhere", "findall"}, {"eye", "identity"}};
    for (size_t i = 0; i < sizeof same / sizeof *same; i++)
        if (is_same(same[i][0], s)) return same[i][1];
    return NULL;
}
static const char *mean(L *l, const char *s, bool values, bool functions, bool types) {
    if (no_base(l->g)) return arena_fmt(l->ly->arena, ". The context '%s' loads no library for everyone. Nearly all do, with this line: public use base", ly_target->name);
    Guess g = {s, known(s), 9};
    static const char *const ours[] = {"print", "sum",   "product", "length", "first", "last", "eachindex", "zip",
                                       "min",   "max",   "abs",     "pow",    "sqrt",  "sin",  "cos",     "exp",
                                       "log",   "floor", "round",   "fill", "add",   "copy"};
    if (!g.best) {
        if (values) {
            for (Bind *b = l->env; b; b = b->next) guess(&g, b->name);
            for (Bind *b = l->g->now->consts; b; b = b->next) guess(&g, b->name);
        }
        if (functions) {
            for (int i = 0; i < l->g->norder; i++)
                if (l->g->order[i]->home == l->g->now ||
                    (l->g->order[i]->shared && sees(l->g->now, l->g->order[i]->home)))
                    guess(&g, l->g->order[i]->name);
            for (size_t i = 0; i < sizeof ours / sizeof *ours; i++) guess(&g, ours[i]);
        }
        if (types) {
            for (TypeDef *t = l->g->now->types; t; t = t->next) guess(&g, t->name);
            static const char *const base[] = {"Int", "Real", "Bool", "Text", "Array"};
            for (int i = 0; i < 5; i++) guess(&g, base[i]);
        }
    }
    const char *in = functions && !g.best ? library_offering(s) : NULL;
    if (in) return arena_fmt(l->ly->arena, ". The library has one in '%s'; to have it here, write 'use %s' at the top", in, in);
    return g.best ? arena_fmt(l->ly->arena, ". Did you mean '%s'?", g.best) : "";
}
static const char *str(const Node *n) { return n->kid[0]->text; }
static bool is_name(const Node *n, const char *s) { return n->kind == N_NAME && is_same(str(n), s); }
static bool marked(const Node *marks, const char *s) {
    for (int i = 0; i < marks->n; i++)
        if (is_same(marks->kid[i]->text, s)) return true;
    return false;
}
void type_say(Buf *b, const Type *t) {
    if (t->arrow) { /* (Int, Int) -> Bool */
        const Arrow *a = t->arrow;
        if (a->n != 1) buf_fmt(b, "(");
        for (int i = 0; i < a->n; i++) {
            if (i) buf_fmt(b, ", ");
            type_say(b, a->takes[i]);
        }
        buf_fmt(b, a->n != 1 ? ") -> " : " -> ");
        type_say(b, a->gives);
        return;
    }
    if (t->stands) {
        buf_fmt(b, "%s", str(t->def->kid[1]));
        return;
    }
    if (is_list(t)) {
        buf_fmt(b, "Array[");
        type_say(b, t->elem);
        buf_fmt(b, "]");
        return;
    }
    if (t->tuple) { /* (Int, Text), and NTuple[Int, 5] */
        bool one = t->nfield > 3;
        for (int i = 1; i < t->nfield; i++) one = one && t->arg[i] == t->arg[0];
        buf_fmt(b, one ? "NTuple[" : "(");
        for (int i = 0; i < (one ? 1 : t->nfield); i++) {
            if (i) buf_fmt(b, ", ");
            type_say(b, t->arg[i]);
        }
        if (one) buf_fmt(b, ", %d]", t->nfield);
        else buf_fmt(b, t->nfield == 1 ? ",)" : ")");
        return;
    }
    if ((t->kind == T_STRUCT || t->kind == T_CHOICE) && t->narg && t->def) {
        buf_fmt(b, "%s[", str(t->def->kid[1]->kind == N_INDEX ? t->def->kid[1]->kid[0] : t->def->kid[1]));
        for (int i = 0; i < t->narg; i++) {
            if (i) buf_fmt(b, ", ");
            type_say(b, t->arg[i]);
        }
        buf_fmt(b, "]");
        return;
    }
    if (!can_fail(t)) {
        buf_fmt(b, "%s", t->calls && !strncmp(t->name, "in_place", 8) ? "function" : type_said(t));
        return;
    }
    bool maybe = false;
    for (int i = 0; i < t->nfield; i++) maybe |= t->ftype[i] == &ly_none;
    const bool several = maybe && t->nfield > 2; /* (A or B)?, as it is written */
    if (several) buf_fmt(b, "(");
    for (int i = 0, said = 0; i < t->nfield; i++) {
        if (t->ftype[i] == &ly_none) continue;
        if (said++) buf_fmt(b, " or ");
        type_say(b, t->ftype[i]);
    }
    buf_fmt(b, "%s%s", several ? ")" : "", maybe ? "?" : "");
}
static const char *type_text(L *l, const Type *t) {
    Buf b = {0};
    type_say(&b, t);
    const char *s = arena_text(l->ly->arena, b.data, b.len);
    buf_free(&b);
    return s;
}
static Bind *find(Bind *b, const char *n) {
    while (b && !is_same(b->name, n)) b = b->next;
    return b;
}

/* ---- making instructions */
static Instr *emit(L *l, const Node *at, InstrKind k) {
    if (l->dead) AT(l, at, "nothing gets this far, because the lines above always leave first");
    Instr *x = arena_get(l->ly->arena, sizeof *x);
    x->kind = k;
    x->line = at->line;
    PUSH(l->ly->arena, l->out->at, l->out->n, l->out->cap, x);
    return x;
}
static Block *new_block(L *l) { return arena_get(l->ly->arena, sizeof(Block)); }
static Value *new_value(L *l, const char *name, Type *t, bool var) {
    Value *v = arena_get(l->ly->arena, sizeof *v);
    v->name = unique(l->ly->arena, &l->names, name);
    v->type = t;
    v->var = var;
    v->id = l->fn->nvalue++;
    return v;
}
static Value *temp(L *l, Type *t, bool var) {
    Value *v = new_value(l, arena_fmt(l->ly->arena, "_%d", ++l->temps), t, var);
    l->newest = v->name;
    return v;
}
static Atom of(Value *v) { return (Atom){.kind = A_VALUE, .v = v, .type = v->type}; }
static Atom whole(L *l, long long i) {
    return (Atom){.kind = A_INT, .i = i, .f = (double)i, .text = arena_fmt(l->ly->arena, "%lld", i)};
}
static Atom truth(bool b) { return (Atom){.kind = A_BOOL, .b = b, .type = FLAG, .text = b ? "true" : "false"}; }
static Instr *let(L *l, const Node *at, Op op, Type *works_in, Type *gives, int n, ...) {
    Instr *x = emit(l, at, I_LET);
    x->op = op;
    x->type = works_in;
    x->out = temp(l, gives, false);
    x->arg = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof(Atom));
    x->narg = n;
    va_list v;
    va_start(v, n);
    for (int i = 0; i < n; i++) x->arg[i] = va_arg(v, Atom);
    va_end(v);
    return x;
}
static Atom op1(L *l, const Node *at, Op op, Type *t, Type *r, Atom a) {
    Instr *x = let(l, at, op, t, r, 1, a);
    x->text = show(l, at);
    return of(x->out);
}
static Atom op2(L *l, const Node *at, Op op, Type *t, Type *r, Atom a, Atom b) {
    Instr *x = let(l, at, op, t, r, 2, a, b);
    x->text = show(l, at);
    return of(x->out);
}
static void set(L *l, const Node *at, Value *v, Atom a) {
    Instr *x = emit(l, at, I_SET);
    x->out = v;
    x->arg = arena_get(l->ly->arena, sizeof(Atom));
    x->arg[0] = a;
    x->narg = 1;
}
static void act(L *l, const Node *at, InstrKind k, const char *text, int n, ...) {
    Instr *x = emit(l, at, k);
    x->text = text;
    x->arg = arena_get(l->ly->arena, ((size_t)n + 1) * sizeof(Atom));
    x->narg = n;
    va_list v;
    va_start(v, n);
    for (int i = 0; i < n; i++) x->arg[i] = va_arg(v, Atom);
    va_end(v);
}
static void when(L *l, const Node *at, Atom c) {
    Instr *x = emit(l, at, I_IF);
    x->arg = arena_get(l->ly->arena, sizeof(Atom));
    x->arg[0] = c;
    x->narg = 1;
    l->out = x->yes = new_block(l);
}
static void leave_if(L *l, const Node *at, Atom c) {
    Block *o = l->out;
    when(l, at, c);
    emit(l, at, I_BREAK);
    l->out = o;
}
