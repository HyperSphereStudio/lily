/* A part of lower.c. Code as a value: quote(a + 1). */

/* ---- code as a value. quote(a + 1) is written out as the calls that build it, Call("+", [Name("a"), Whole(1)]), and then treated
   like anything else that was written. So code is ordinary data of the type Code in library/code.lil, checked like all data. */
static Node *word(L *l, const Node *at, const char *s) {
    return node_new(l->ly, N_TEXT, at->line, at->col, 1,
                    node_str(l->ly, arena_fmt(l->ly->arena, "\"%s\"", s), at->line, at->col));
}
static Node *building(L *l, const Node *at, const char *f, int n, ...) {
    Node *a = node_new(l->ly, N_LIST, at->line, at->col, 0);
    va_list v;
    va_start(v, n);
    for (int i = 0; i < n; i++) node_add(l->ly, a, va_arg(v, Node *));
    va_end(v);
    return node_new(l->ly, N_CALL, at->line, at->col, 2,
                    node_new(l->ly, N_NAME, at->line, at->col, 2, node_str(l->ly, f, at->line, at->col),
                             node_str(l->ly, "code", at->line, at->col)),
                    a);
}
static Node *array_of(L *l, const Node *at) {
    return node_new(l->ly, N_ARRAY, at->line, at->col, 1, node_new(l->ly, N_LIST, at->line, at->col, 0));
}
/* A parameter that quoted code brings along. One from a package is called package.x, which nobody can write as a name. So it means
   that parameter or nothing, even if somebody takes the function apart and uses its body somewhere else. */
static const char *parameter(L *l, const char *s) {
    const Unit *u = l->g->now->unit;
    return u->package ? arena_fmt(l->ly->arena, "%s.%s", u->name, s) : s;
}
static bool is_parameter(L *l, const char *s) {
    for (const Bound *b = l->bound; b; b = b->up)
        for (int i = 0; i < b->names->n; i++)
            if (is_same(param_name(l, b->names->kid[i]), s)) return true;
    return false;
}
static Node *coded(L *l, const Node *n) {
    Ly *ly = l->ly;
    if (++ly->depth > LILY_DEEPEST)
        AT(l, n, "this is nested deeper than I can follow; giving a part of it its own name will help");
    Node *r = NULL, *xs = array_of(l, n);
    const char *s;
    switch (n->kind) {
    case N_NUM: {
        Atom k = number(l, n);
        if (k.kind == A_INT && k.big) AT(l, n, "%s is too large to put into code", k.text);
        r = building(l, n, k.kind == A_INT ? "Whole" : "Number", 1, n);
        break;
    }
    case N_NAME: {
        s = str(n);
        if (is_parameter(l, s)) {
            r = building(l, n, "Name", 1, word(l, n, parameter(l, s)));
            break;
        }
        if (!l->script && find(l->env, s)) AT(l, n, "'%s' is a value here; to put it into the code, write $%s", s, s);
        bool outer = find(l->outer, s), fixed = !outer && (find(l->g->now->consts, s) || find(l->g->now->script, s));
        fixed |= l->g->now->unit->package && !is_same(s, "true") &&
                 !is_same(s, "false"); /* always its own, whatever is around it */
        r = fixed ? building(l, n, "Name", 2, word(l, n, s), word(l, n, l->g->now->unit->name))
                  : building(l, n, "Name", 1, word(l, n, s));
        break;
    }
    case N_TEXT:
        for (const char *c = str(n); *c; c++) {
            if (*c == '\\') c++;
            else if (*c == '{') AT(l, n, "I can't quote values inside text yet");
        }
        r = building(l, n, "Words", 1, n);
        break;
    case N_SPLICE: r = building(l, n, "code", 1, n->kid[0]); break;
    case N_NOT:
        node_add(ly, xs->kid[0], coded(l, n->kid[0]));
        r = building(l, n, "Call", 2, word(l, n, "not"), xs);
        break;
    case N_UNARY:
        s = n->kid[0]->text;
        if (*s != '-') AT(l, n, "I can't quote '%s' yet", s);
        if (n->kid[1]->kind == N_NUM) {
            r = building(l, n, number(l, n->kid[1]).kind == A_INT ? "Whole" : "Number", 1, n);
            break;
        }
        node_add(ly, xs->kid[0], coded(l, n->kid[1]));
        r = building(l, n, "Call", 2, word(l, n, "negative"), xs);
        break;
    case N_BINARY:
        s = n->kid[0]->text;
        if (is_same(s, "|>") || s[0] == '.') AT(l, n, "I can't quote '%s' yet", s);
        for (int i = 1; i < 3; i++) node_add(ly, xs->kid[0], coded(l, n->kid[i]));
        r = building(l, n, "Call", 2, word(l, n, s), xs);
        break;
    case N_COMPARE:
        for (int i = 0; i < n->kid[0]->n; i++) {
            s = n->kid[0]->kid[i]->text;
            if (is_same(s, "in")) AT(l, n, "I can't quote 'in' yet");
            Node *two = array_of(l, n);
            node_add(ly, two->kid[0], coded(l, n->kid[1]->kid[i]));
            node_add(ly, two->kid[0], coded(l, n->kid[1]->kid[i + 1]));
            Node *c = building(l, n, "Call", 2, word(l, n, s), two);
            if (r) {
                Node *both = array_of(l, n);
                node_add(ly, both->kid[0], r);
                node_add(ly, both->kid[0], c);
                r = building(l, n, "Call", 2, word(l, n, "and"), both);
            } else r = c;
        }
        break;
    case N_CALL:
        if (n->kid[0]->kind != N_NAME) AT(l, n, "I can only quote calls of a function with a name so far");
        for (int i = 0; i < n->kid[1]->n; i++) {
            if (n->kid[1]->kid[i]->kind == N_NAMED) AT(l, n, "I can't quote calls with named values yet");
            node_add(ly, xs->kid[0], coded(l, n->kid[1]->kid[i]));
        }
        {
            s = str(n->kid[0]);
            if (is_parameter(l, s)) {
                r = building(l, n, "Call", 2, word(l, n, parameter(l, s)), xs);
                break;
            }
            bool own = find(l->outer, s) && !l->g->now->unit->package;
            if (!own && !l->script && find(l->env, s))
                AT(l, n, "'%s' is a value here, and I can't call one from quoted code yet", s);
            const Space *home = own ? NULL : whose(l, n, s);
            if (home && home->unit->base && yields(s)) home = NULL;
            if (!home && !own && l->g->now->unit->package) home = l->g->now;
            r = home ? building(l, n, "Call", 3, word(l, n, s), xs, word(l, n, home->unit->name))
                     : building(l, n, "Call", 2, word(l, n, s), xs);
            break;
        }
    case N_INDEX:
        node_add(ly, xs->kid[0], coded(l, n->kid[0]));
        for (int i = 0; i < n->kid[1]->n; i++) node_add(ly, xs->kid[0], coded(l, n->kid[1]->kid[i]));
        r = building(l, n, "Call", 2, word(l, n, "[]"), xs);
        break;
    case N_FIELD: r = building(l, n, "Part", 2, coded(l, n->kid[0]), word(l, n, n->kid[1]->text)); break;
    case N_ARRAY:
        for (int i = 0; i < n->kid[0]->n; i++) node_add(ly, xs->kid[0], coded(l, n->kid[0]->kid[i]));
        r = building(l, n, "List", 1, xs);
        break;
    case N_IF: {
        if (n->kid[1]->kind == N_NONE) AT(l, n, "an 'if' inside quote needs an 'else'");
        r = coded(l, n->kid[1]);
        for (int i = n->kid[0]->n - 1; i >= 0; i--)
            r = building(l, n, "If", 3, coded(l, n->kid[0]->kid[i]->kid[0]), coded(l, n->kid[0]->kid[i]->kid[1]), r);
        break;
    }
    case N_LAMBDA:
        for (int i = 0; i < n->kid[0]->n; i++)
            node_add(ly, xs->kid[0], word(l, n, parameter(l, param_name(l, n->kid[0]->kid[i]))));
        {
            Bound b = {l->bound, n->kid[0]};
            l->bound = &b;
            r = building(l, n, "Function", 2, xs, coded(l, n->kid[1]));
            l->bound = b.up;
        }
        break;
    case N_BLOCK:
        if (n->kid[0]->n == 1 && n->kid[0]->kid[0]->kind == N_EXPR) {
            r = coded(l, n->kid[0]->kid[0]->kid[0]);
            break;
        }
        AT(l, n, "I can only quote one expression at a time so far");
    default: AT(l, n, "I can't quote '%s' yet", node_name[n->kind]);
    }
    ly->depth--;
    return r;
}
enum { MOST_CODE = 200000 };
static bool plain_name(const char *s) {
    const char *dot = strchr(s, '.'); /* package.x: a parameter */
    if (dot && dot > s && dot[1]) s = dot + 1;
    bool ok = *s && !(*s >= '0' && *s <= '9');
    for (; *s; s++)
        ok &= (unsigned char)*s >= 0x80 || *s == '_' || (*s >= '0' && *s <= '9') ||
              ((*s | 32) >= 'a' && (*s | 32) <= 'z');
    return ok;
}
static bool is_code(const Type *t) {
    const Space *s = t->kind == T_CHOICE && t->named ? t->home : NULL;
    return s && s->unit->std && is_same(s->unit->name, "code") && is_same(t->name, "Code");
}
static Node *decoded(L *l, const Node *at, const Data *c) { /* and back into source */
    if (++l->ly->depth > LILY_DEEPEST) AT(l, at, "this code is nested deeper than I can follow");
    if (++l->g->code_parts > MOST_CODE) AT(l, at, "more than %d parts of code are put into this program", MOST_CODE);
    const Data *d = c->kid[0];
    const char *k = d->type->name;
    Ly *ly = l->ly;
    int line = at->line, col = at->col;
    Node *r = NULL;
#define NEW(kind, n, ...) node_new(ly, kind, line, col, n, __VA_ARGS__)
#define TEXT_OF(s) node_str(ly, s, line, col)
#define ONE(i) decoded(l, at, d->kid[i]->type->kind == T_ARRAY ? d->kid[i]->kid[0] : d->kid[i])
    if (is_same(k, "Whole")) {
        bool minus = d->kid[0]->i < 0;
        r = NEW(N_NUM, 1,
                TEXT_OF(arena_fmt(ly->arena, "%llu",
                                  minus ? 0 - (unsigned long long)d->kid[0]->i : (unsigned long long)d->kid[0]->i)));
        if (minus) r = NEW(N_UNARY, 2, TEXT_OF("-"), r);
    } else if (is_same(k, "Number")) {
        double x = d->kid[0]->f;
        if (!isfinite(x)) AT(l, at, "there is a number in this code that is not finite, so I can't write it down");
        char s[40];
        snprintf(s, sizeof s, "%.17g", fabs(x));
        r = NEW(N_NUM, 1, TEXT_OF(arena_fmt(ly->arena, strpbrk(s, ".e") ? "%s" : "%s.0", s)));
        if (signbit(x)) r = NEW(N_UNARY, 2, TEXT_OF("-"), r);
    } else if (is_same(k, "Words")) {
        Data t = *d->kid[0];
        r = NEW(N_TEXT, 1, TEXT_OF(as_core(l, at, &t).text));
    } else if (is_same(k, "Name") && !plain_name(d->kid[0]->text))
        AT(l, at, "there is something in this code where a name belongs: '%s'", d->kid[0]->text);
    else if (is_same(k, "Name"))
        r = *d->kid[1]->text ? NEW(N_NAME, 2, TEXT_OF(d->kid[0]->text), TEXT_OF(d->kid[1]->text))
                             : NEW(N_NAME, 1, TEXT_OF(d->kid[0]->text));
    else if (is_same(k, "Part")) r = NEW(N_FIELD, 2, ONE(0), TEXT_OF(d->kid[1]->text));
    else if (is_same(k, "If")) {
        Node *arms = NEW(N_LIST, 1, NEW(N_PAIR, 2, ONE(0), ONE(1)));
        r = NEW(N_IF, 2, arms, ONE(2));
    } else if (is_same(k, "Function")) {
        Node *ps = NEW(N_LIST, 0, NULL);
        for (long long i = 0; i < d->kid[0]->n; i++) {
            const char *s = d->kid[0]->kid[i]->text;
            if (!plain_name(s))
                AT(l, at, "there is something in this code where the name of a parameter belongs: '%s'", s);
            node_add(ly, ps, NEW(N_NAME, 1, TEXT_OF(s)));
        }
        r = NEW(N_LAMBDA, 2, ps, ONE(1));
    } else {
        const Data *xs = d->kid[d->n > 1];
        Node *args = NEW(N_LIST, 0, NULL);
        for (long long i = 0; i < xs->n; i++) node_add(ly, args, decoded(l, at, xs->kid[i]));
        const char *s = d->n > 1 ? d->kid[0]->text : "";
        static const char *const cmp[] = {"==", "!=", "<", "<=", ">", ">="};
        bool compares = false;
        for (int i = 0; i < 6; i++) compares |= is_same(s, cmp[i]);
        bool sign = *s && !s[1] && strchr("+-*/%^", *s);
        if (d->n > 1 && !compares && !sign && !is_same(s, "[]") && !plain_name(s))
            AT(l, at, "this code calls '%s', which is neither a name nor an operator", s);
        if ((compares || sign || is_same(s, "and") || is_same(s, "or")) && args->n != 2)
            AT(l, at, "this code has '%s' with %d values; it needs 2", s, args->n);
        if (d->n == 1) r = NEW(N_ARRAY, 1, args);
        else if (is_same(s, "not") && args->n == 1) r = NEW(N_NOT, 1, args->kid[0]);
        else if (is_same(s, "negative") && args->n == 1) r = NEW(N_UNARY, 2, TEXT_OF("-"), args->kid[0]);
        else if (compares) r = NEW(N_COMPARE, 2, NEW(N_LIST, 1, TEXT_OF(s)), args);
        else if (sign || is_same(s, "and") || is_same(s, "or"))
            r = NEW(N_BINARY, 3, TEXT_OF(s), args->kid[0], args->kid[1]);
        else if (is_same(s, "[]")) {
            if (args->n < 2) AT(l, at, "this code has an index without a place");
            Node *in = NEW(N_LIST, 0, NULL);
            for (int i = 1; i < args->n; i++) node_add(ly, in, args->kid[i]);
            r = NEW(N_INDEX, 2, args->kid[0], in);
        } else
            r = NEW(N_CALL, 2,
                    *d->kid[2]->text ? NEW(N_NAME, 2, TEXT_OF(s), TEXT_OF(d->kid[2]->text))
                                     : NEW(N_NAME, 1, TEXT_OF(s)),
                    args);
    }
#undef NEW
#undef TEXT_OF
#undef ONE
    l->ly->depth--;
    return r;
}
static Atom early(L *l, const Node *n, Type *want) { /* @x */
    if (!l->script) not_known(l, n->kid[0]);
    Data *d = work_out(l, n, n->kid[0], l->types, NULL);
    if (d->type->kind == T_STRUCT && d->type->home && ((Space *)d->type->home)->unit->std &&
        is_same(((Space *)d->type->home)->unit->name, "code")) {
        static PER_THREAD Data whole_code;
        whole_code = (Data){.type = d->type, .n = 1, .kid = &d};
        return expr(l, decoded(l, n, &whole_code), want);
    }
    if (is_code(d->type)) return expr(l, decoded(l, n, d), want);
    if (want && want != d->type && (is_num(want) || want->kind == T_CHOICE || (want->kind == T_ARRAY && !d->n)))
        d = work_out(l, n, n->kid[0], l->types, want);
    return as_core(l, n, d);
}
