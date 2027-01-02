/* A part of lower.c. Which functions a name means, before any value is looked at. */

static bool defined(G *g, const char *s);
static bool is_operator(const char *s) { return (strchr("+-*/%", *s) && !s[1]) || is_same(s, "negative"); }
/* What the compiler itself knows, without a definition in the library */
static bool knows(const char *s) {
    static const char *const f[] = {"print", "pass",   "write",   "check",    "hash",      "before", "same",
                                    "add",   "fill", "sizeof", "alignof", "offsetof", "layout", "ntuple", "div"};
    for (size_t i = 0; i < sizeof f / sizeof *f; i++)
        if (is_same(f[i], s)) return true;
    return yields(s);
}
static bool is_builtin(const G *g, const char *s) { return !no_base(g) && knows(s); } /* they come with base, so a context without it does not have them either */
/* Which function a name means. A name can have many definitions, in many files, and the values decide (see choosing.c):

       1. the definitions of this very file, if one fits
       2. all others that can be seen, in the files it uses and in Lily's library: the one whose types say most
       3. if two say equally much, nobody can know, so Lily asks

   These give the file to look in: this one, the only other one that has the name, or `every` for all of them. */
static const Space *elsewhere_named(const G *g, const char *s) {
    const Space *home = NULL;
    for (int i = 0; i < g->now->unit->nuse; i++) {
        const Space *u = g->now->use[i];
        if (!defines(g, u, s, true) || (home && home->unit->std && u->unit->std))
            continue; /* Lily's own library is one */
        if (home) return g->every;
        home = u;
    }
    bool ours = g->base != g->now && (defines(g, g->base, s, true) || is_builtin(g, s));
    if (home && !home->unit->std && ours) return g->every;
    return home ? home : defines(g, g->base, s, true) && g->base != g->now ? g->base : NULL;
}
static const Space *whose(L *l, const Node *at, const char *s) {
    (void)at;
    return is_operator(s) || defined(l->g, s) ? l->g->now : elsewhere_named(l->g, s);
}
/* The same for a call, which may say itself where the name comes from: code from a package does, and so does base.sum(...) */
static const Space *meant(L *l, const Node *call, const char *s) {
    const Node *f = call->kind == N_CALL ? call->kid[0] : NULL;
    Space *from = f && f->kind == N_NAME && f->n > 1 ? space_named(l->g, f->kid[1]->text) : NULL;
    if (!from) return whose(l, call, s);
    Space *was = enter(l->g, from);
    const Space *home = whose(l, call, s);
    enter(l->g, was);
    return home;
}
/* Is d one of the definitions that a name of `home` means here? Everything in Lily's own library counts as one: reading a file, reading
   an address and reading a number are all called read, whichever of its modules you use. */
static bool among(const G *g, const Space *home, const Def *d) {
    if (d->home == home) return true;
    if (home == g->every && home) return d->shared && sees(g->now, d->home);
    return home && home->unit->std && d->home->unit->std && d->shared && d->home != g->now && sees(g->now, d->home);
}
