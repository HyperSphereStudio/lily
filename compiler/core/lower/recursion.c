/* A part of lower.c. What a function gives that calls itself, if it does not say so:

       factorial(n) = if n == 0: 1 else: n * factorial(n - 1)

   Every function that ends has a way out that does not call it again, and that way shows what it gives: 1, so an Int. So the first time such
   a call comes up, its function is looked at without the lines that need the answer. What is found that way is used for the call, and
   in the end it has to be what all of the function really gives, or the function is asked to say it. */

static bool calls_busy(const G *g, const Node *n) { /* one of the functions that are being worked out right now */
    for (const Instance *i = g->busy; i; i = i->busy)
        if (mentions(n, i->def->name)) return true;
    return false;
}
static Node *never(Ly *ly, const Node *at) { /* `while true: continue`, which nobody leaves: what would stand here says nothing about the result */
    Node *yes = node_new(ly, N_NAME, at->line, at->col, 1, node_new(ly, N_STR, at->line, at->col, 0)), *again = node_new(ly, N_CONTINUE, at->line, at->col, 0);
    yes->kid[0]->text = symbol(ly, "true");
    return node_new(ly, N_WHILE, at->line, at->col, 3, yes, node_new(ly, N_BLOCK, at->line, at->col, 1, node_new(ly, N_LIST, at->line, at->col, 1, again)),
                    node_new(ly, N_LIST, at->line, at->col, 0));
}
static Node *ways_out(G *g, const Node *body, bool last);
/* t.size + sum(for k in t.parts: total(k)) has no way out to see. Then the side that needs no answer has to do: t.size */
static const Node *other_side(const G *g, const Node *e) {
    while (e->kind == N_BINARY && calls_busy(g, e)) e = e->kid[calls_busy(g, e->kid[1]) ? 2 : 1];
    return calls_busy(g, e) ? NULL : e;
}
static Node *choice_without(G *g, const Node *n, bool last) { /* if and match: each arm by itself */
    Ly *ly = g->ly;
    const bool match = n->kind == N_MATCH;
    const Node *arms = n->kid[match];
    Node *kept = node_new(ly, N_LIST, arms->line, arms->col, 0);
    for (int i = 0; i < arms->n; i++) {
        const Node *a = arms->kid[i];
        if (calls_busy(g, a->kid[0])) return never(ly, n);
        node_add(ly, kept, match ? node_new(ly, N_PAIR, a->line, a->col, 3, a->kid[0], a->kid[1], ways_out(g, a->kid[2], last))
                                 : node_new(ly, N_PAIR, a->line, a->col, 2, a->kid[0], ways_out(g, a->kid[1], last)));
    }
    if (match) return calls_busy(g, n->kid[0]) ? never(ly, n) : node_new(ly, N_MATCH, n->line, n->col, 2, n->kid[0], kept);
    return node_new(ly, N_IF, n->line, n->col, 2, kept, n->kid[1]->kind == N_NONE ? n->kid[1] : ways_out(g, n->kid[1], last));
}
static Node *ways_out(G *g, const Node *body, bool last) { /* last: what its last line gives is what the function gives */
    Ly *ly = g->ly;
    const Node one = {.kind = N_LIST, .line = body->line, .col = body->col, .n = 1, .kid = (Node *[]){(Node *)body}};
    const Node *steps = body->kind == N_BLOCK ? body->kid[0] : &one;
    Node *kept = node_new(ly, N_LIST, body->line, body->col, 0);
    for (int i = 0; i < steps->n; i++) {
        Node *const s = steps->kid[i];
        const Node *e = s->kind == N_EXPR ? s->kid[0] : s;
        const bool result = last && i == steps->n - 1;
        if (!calls_busy(g, s)) {
            node_add(ly, kept, body->kind == N_BLOCK ? s : node_new(ly, N_EXPR, s->line, s->col, 1, s));
            continue;
        }
        if (e->kind == N_FOR || e->kind == N_WHILE || (!result && e->kind == N_CALL)) continue; /* the next line is reached without it */
        const Node *side = g->sides && result ? other_side(g, e) : NULL;
        Node *rest = e->kind == N_IF || e->kind == N_MATCH ? choice_without(g, e, result) : side ? (Node *)side : never(ly, s);
        node_add(ly, kept, rest->kind == N_WHILE ? rest : node_new(ly, N_EXPR, s->line, s->col, 1, rest));
        if (rest->kind == N_WHILE) break;
    }
    return node_new(ly, N_BLOCK, body->line, body->col, 1, kept);
}
/* What it gives on the ways that do not call it again, or NULL if there is none */
static Type *guessed(G *g, const Instance *in) {
    Ly *ly = g->ly;
    Arena *was = ly->arena;
    Space *here = enter(g, in->def->from);
    const Node *n = in->def->node;
    ly->arena = g->keep;
    Def *d = arena_get(g->keep, sizeof *d);
    *d = *in->def;
    d->node = node_new(ly, N_DEFINE, n->line, n->col, 5, n->kid[0], n->kid[1], n->kid[2], n->kid[3], ways_out(g, n->kid[4], true));
    Function *f = arena_get(g->keep, sizeof *f);
    *f = *in->fn;
    f->ret = NOTHING;
    Instance *part = arena_get(g->keep, sizeof *part);
    *part = *in;
    part->def = d;
    part->fn = f;
    part->dry = false;
    one_body(g, part, true);
    core_forget(f);
    ly->arena = was;
    enter(g, here);
    return part->dry ? NULL : f->ret;
}
/* `in` is being worked out, and somebody asks what it gives */
static void gives_for_now(G *g, Instance *in, const Node *at, L *from) {
    const char *name = in->def->name;
    if (!in->guess && !in->guessing) {
        in->guessing = true;
        in->guess = guessed(g, in);
        if (!in->guess) {
            g->sides = true;
            in->guess = guessed(g, in);
            g->sides = false;
        }
        in->guessing = false;
        if (in->guess) in->fn->ret = in->guess;
    }
    if (!in->guess) AT(from, at, "'%s' calls itself, and I can't work out what it gives back; please say it, as in %s(...) -> Int", name, name);
    in->told |= g->busy != in; /* another function relies on it */
}
