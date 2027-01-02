/* A part of lower.c. Building text, and printing. */

/* ---- text and printing */
static Atom text_atom(L *l, const Node *at, const char *raw) { /* raw: as written, without the quotes */
    char *t = arena_get(l->ly->arena, strlen(raw) + 1), *o = t;
    for (const char *s = raw; *s; s++) {
        if (*s != '\\') {
            *o++ = *s;
            continue;
        }
        s++;
        if (*s == 'n') *o++ = '\n';
        else if (*s == 't') *o++ = '\t';
        else if (strchr("\"\\{}", *s)) *o++ = *s;
        else if (*s == 'x' && s[1] >= '0' && s[1] <= '7' && isxdigit((unsigned char)s[2])) { /* \x1b, for what nobody can see */
            *o++ = (char)strtol((char[]){s[1], s[2], 0}, NULL, 16);
            s += 2;
        } else
            AT(l, at,
               "I don't know '\\%c' in text; there are \\n, \\t, \\\", \\\\, \\{ and \\}, and \\x1b for the character with the "
               "number 1b, up to 7f",
               *s);
    }
    Atom a = {.kind = A_TEXT, .type = ly_text, .text = arena_fmt(l->ly->arena, "\"%s\"", raw)};
    a.i = (intptr_t)core_words(l->ly->arena, t, (size_t)(o - t));
    return a;
}
static void write_text(L *l, const Node *at, const char *raw) {
    if (*raw) act(l, at, I_WRITE, NULL, 1, text_atom(l, at, raw));
}
typedef struct {
    Atom xs;
    const Node *at;
} Listing;
static bool has_values(const char *s) { /* is there a { } in this text? */
    for (; *s; s++)
        if (*s == '\\') s++;
        else if (*s == '{' || *s == '}') return true;
    return false;
}
static void write_plain(L *l, const Node *at, const char *s) { /* s as it is, such as the name of a file */
    Buf b = {0};
    for (; *s; s++) buf_fmt(&b, strchr("\"\\{}", *s) ? "\\%c" : "%c", (unsigned char)*s < 32 ? '?' : *s);
    const char *t = arena_text(l->ly->arena, b.data, b.len);
    buf_free(&b);
    write_text(l, at, t);
}
static void write_element(L *l, void *p) {
    Listing *g = p;
    Atom i = of(l->loop->i), first = op2(l, g->at, O_GT, i.type, FLAG, i, coerce(l, g->at, whole(l, 0), i.type));
    Instr *x = emit(l, g->at, I_IF);
    x->arg = arena_get(l->ly->arena, sizeof(Atom));
    x->arg[0] = first;
    x->narg = 1;
    x->yes = new_block(l);
    Block *o = l->out;
    l->out = x->yes;
    write_text(l, g->at, ", ");
    l->out = o;
    write_value(l, g->at, op2(l, g->at, O_LOAD, NULL, g->xs.type->elem, g->xs, i));
}
static void write_value(L *l, const Node *at, Atom a) {
    if (a.type->loops) {
        if (l->within == a.type) l->within = NULL;
        else {
            l->via = l->g->base;
            call(l, at, "writeout", &a, NULL, 1, NULL, true);
            return;
        }
    }
    if (a.type->arrow)
        AT(l, at, "'%s' is a function; to see a result, call it, as in %s(...)", show(l, at), show(l, at));
    if (a.type->kind == T_CHOICE) {
        Instr *x = match_on(l, at, a);
        Block *o = l->out;
        for (int i = 0; i < x->narm; i++) {
            Atom v = arm_begin(l, x, i);
            if (v.type == NOTHING) write_text(l, at, "nothing");
            else write_value(l, at, v);
        }
        l->out = o;
        l->dead = false;
        return;
    }
    if (a.type == &ly_none) {
        write_text(l, at, "none");
        return;
    }
    if (is_tuple(a.type)) { /* as it is written */
        write_text(l, at, "(");
        for (int i = 0; i < a.type->nfield; i++) {
            if (i) write_text(l, at, ", ");
            write_value(l, at, get(l, at, a, i));
        }
        write_text(l, at, a.type->nfield == 1 ? ",)" : ")");
        return;
    }
    if (a.type->kind == T_STRUCT && !a.type->calls && l->g->base &&
        defines(l->g, l->g->base, "show", false)) { /* a type may say how it is printed: extend show(p: Point): ... */
        int n = l->out->n;
        bool stranger =
            a.type->home &&
            !((Space *)a.type->home)->unit->print; /* it may not write, but it may say how its value looks */
        if (stranger) emit(l, at, I_GATHER);
        l->via = l->g->base;
        Atom r = call(l, at, "show", &a, NULL, 1, NULL, false);
        if (r.kind != A_INT || r.type) {
            if (stranger) act(l, at, I_WRITE, NULL, 1, of(let(l, at, O_WRITTEN, ly_text, ly_text, 0)->out));
            return;
        }
        l->out->n = n;
    }
    if (a.type->kind == T_STRUCT && a.type->calls)
        AT(l, at, "'%s' is a function; to see a result, call it, as in %s(...)", show(l, at), show(l, at));
    if (a.type->kind == T_NOTHING) AT(l, at, "'%s' gives no value, so there is nothing to print", show(l, at));
    if (is_list(a.type)) {
        Listing g = {a, at};
        Atom size = size_of(l, at, a);
        write_text(l, at, "[");
        counted(l, at, NULL, coerce(l, at, whole(l, 0), size.type), size, NULL, true, write_element, &g);
        write_text(l, at, "]");
    } else if (a.type->kind == T_STRUCT) {
        const char *open = a.type->nfield ? "%s(" : "%s";
        write_text(l, at,
                   arena_fmt(l->ly->arena, open,
                             a.type->def->kid[1]->kind == N_INDEX ? str(a.type->def->kid[1]->kid[0])
                                                                  : str(a.type->def->kid[1])));
        for (int i = 0; i < a.type->nfield; i++) {
            write_text(l, at, arena_fmt(l->ly->arena, i ? ", %s: " : "%s: ", a.type->field[i]));
            write_value(l, at, get(l, at, a, i));
        }
        if (a.type->nfield) write_text(l, at, ")");
    } else act(l, at, I_WRITE, NULL, 1, a);
}
/* Everything to be printed is worked out first, so that a failure half way prints nothing. */
typedef struct {
    const char *raw;
    Atom a;
    const Node *at;
} Piece;
typedef struct {
    Piece *at;
    int n, cap;
} Pieces;
static void piece_text(L *l, Pieces *p, const Node *at, const char *raw) {
    if (*raw) {
        Piece x = {.raw = raw, .at = at};
        PUSH(l->ly->arena, p->at, p->n, p->cap, x);
    }
}
static void piece_value(L *l, Pieces *p, const Node *at, const Node *v) {
    Atom a = settle(l, v, expr(l, v, NULL), NULL);
    if (a.type == NOTHING) AT(l, v, "'%s' gives no value, so there is nothing to print", show(l, v));
    Piece x = {.a = a, .at = at};
    PUSH(l->ly->arena, p->at, p->n, p->cap, x);
}
static void pieces_of(L *l, Pieces *p, const Node *n) { /* "text with {values} inside" */
    const char *s = str(n) + 1, *end = s + strlen(s) - 1, *from = s;
    Arena *a = l->ly->arena;
    while (s < end) {
        if (*s == '\\') {
            s += 2;
            continue;
        }
        if (*s == '}') AT(l, n, "this '}' has nothing to close; for a plain brace, write \\}");
        if (*s != '{') {
            s++;
            continue;
        }
        piece_text(l, p, n, arena_text(a, from, (size_t)(s - from)));
        const char *e = ly_value_end(s, end, 0);
        e = e ? e - 1 : end;
        if (e >= end) AT(l, n, "this '{' needs a closing '}'; for a plain brace, write \\{");
        if (e == s + 1) AT(l, n, "put a name or a value between these braces");
        const Node *v = ly_parse_expr(l->ly, arena_text(a, s + 1, (size_t)(e - s - 1)), (size_t)(e - s - 1), n->line,
                                      n->col + (int)(s - str(n)));
        piece_value(l, p, n, v);
        s = from = e + 1;
    }
    piece_text(l, p, n, arena_text(a, from, (size_t)(end - from)));
}
static void print(L *l, const Node *at, const Node *args) {
    if (!l->g->now->unit->print)
        AT(l, at,
           "the package %s prints, but was approved only to compute; if that is wanted, approve it again with "
           "--allow=print",
           l->g->now->unit->name);
    Pieces p = {0};
    for (int i = 0; i < args->n; i++) {
        const Node *a = args->kid[i];
        if (i) piece_text(l, &p, at, " ");
        if (a->kind == N_TEXT) pieces_of(l, &p, a);
        else piece_value(l, &p, a, a);
    }
    for (int i = 0; i < p.n; i++)
        if (p.at[i].raw) write_text(l, p.at[i].at, p.at[i].raw);
        else write_value(l, p.at[i].at, p.at[i].a);
    write_text(l, at, "\\n");
}
