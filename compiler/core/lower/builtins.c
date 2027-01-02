/* A part of lower.c. What becomes of the functions that the compiler itself knows, such as length(xs) and print(x). */

enum { MOST_RETRIES = 100000 };
static bool builtin(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    int k = args->n;
    const Node *a0 = k ? args->kid[0] : NULL;
    *out = (Atom){.type = NOTHING};
    if (is_same(s, "print")) {
        print(l, n, args);
        return true;
    }
    if (is_same(s, "pass") && !k) return true;
    /* Built-in names that came later give way to a package that had them first, so that a new Lily never changes an old program */
    const Space *theirs = meant(l, n, s);
    bool free = !theirs || theirs->unit->std || theirs == l->g->every || theirs == l->g->now;
    for (const struct Settled *t = l->settled; t && !free; t = t->up) free = t->call == n;
    if (free && is_same(s, "hash") && k == 1) {
        Atom a = settle(l, a0, expr(l, a0, NULL), NULL);
        sure(l, a0, a);
        if (a.type == NOTHING) AT(l, a0, "'%s' gives no value", show(l, a0));
        *out = hash_of(l, n, a);
        return true;
    }
    if (free && is_same(s, "before") && k == 2) {
        Atom a = expr(l, a0, NULL), b = expr(l, args->kid[1], a.type);
        Type *t = join(l, n, a, b, NULL);
        *out = ordered(l, n, coerce(l, a0, a, t), coerce(l, args->kid[1], b, t), true);
        return true;
    }
    if (free && is_same(s, "same") && k == 2) {
        Node *what = node_new(l->ly, N_LIST, n->line, n->col, 1, node_str(l->ly, "==", n->line, n->col));
        *out = expr(l, node_new(l->ly, N_COMPARE, n->line, n->col, 2, what, args), FLAG);
        return true;
    }
    static const char *const inner[] = {"write", "either", "leave", "trail", "divert", "stop", "gather"};
    for (int i = 0; i < 7; i++)
        if (i && !l->g->now->unit->root && !(l->g->now->unit->std && i == 6) && is_same(s, inner[i]))
            return false; /* the compiler's own words, for reading Core back */
    if (is_same(s, "either") && k <= 1 && want && want->kind == T_CHOICE) {
        *out = either(l, n, k ? expr(l, a0, NULL) : *out, want);
        return true;
    }
    if (is_same(s, "leave") && k == 1 && a0->kind == N_NAME) {
        Exit *e = l->exits;
        while (e && !is_same(e->name, str(a0))) e = e->next;
        if (!e) AT(l, n, "'%s' is not a block around this line", str(a0));
        e->left = true;
        go(l, n, e->x);
        return true;
    }
    if (is_same(s, "trail") && k == 2 && a0->kind == N_TEXT && args->kid[1]->kind == N_NUM) {
        Atom t = text_atom(l, a0, arena_text(l->ly->arena, str(a0) + 1, strlen(str(a0)) - 2)),
             h = number(l, args->kid[1]);
        if (h.kind != A_INT || h.i < 0 || h.i > TRAIL_RESUME) AT(l, n, "Core has no such step of a trail");
        Instr *x = emit(l, n, I_TRAIL);
        x->text = (const char *)(intptr_t)t.i;
        x->slot = (int)h.i;
        return true;
    }
    if (is_same(s, "gather") && !k) {
        emit(l, n, I_GATHER);
        return true;
    }
    if (is_same(s, "host") && k && a0->kind == N_NUM &&
        (l->g->now->unit->own ||
         l->g->now->unit->std)) { /* what only the C around it can do; the numbers are in ly.h */
        int which = str(a0)[0] - '0';
        Instr *x = let(l, n, O_HOST, ly_text, ly_text, 0);
        x->slot = which;
        if (k > 1) {
            Block *o = l->out;
            o->n--;
            Atom a = coerce(l, n, expr(l, args->kid[1], NULL), ly_text);
            PUSH(l->ly->arena, o->at, o->n, o->cap, x);
            x->arg = arena_get(l->ly->arena, sizeof(Atom));
            x->arg[0] = a;
            x->narg = 1;
        }
        *out = of(x->out);
        return true;
    }
    if (is_same(s, "divert") && !k) {
        emit(l, n, I_DIVERT);
        return true;
    }
    if (is_same(s, "stop") && (!k || (k == 1 && a0->kind == N_NUM))) {
        emit(l, n, I_STOP)->slot = k ? STOP_MISTAKE : STOP_FAILURE;
        l->dead = true;
        return true;
    }
    if (is_same(s, "writewords") && k == 1 && (l->g->now->unit->std || l->g->now->unit->root)) {
        Atom a = expr(l, a0, NULL);
        act(l, n, I_WRITE, NULL, 1, a);
        l->out->at[l->out->n - 1]->slot = 1;
        return true;
    } /* text as a program would write it */
    bool filled = a0 && a0->kind == N_TEXT && has_values(str(a0));
    if (is_same(s, "write") && k == 1 && !l->g->now->unit->print && strncmp(l->fn->name, "show", 4))
        AT(l, n,
           "the package %s writes on the screen, but was approved only to compute; only in extend show(...) can it "
           "write, and "
           "that goes into the text of a value",
           l->g->now->unit->name);
    if (is_same(s, "write") && k == 1 && (filled || !l->g->now->unit->root)) {
        if (a0->kind == N_TEXT) {
            Pieces p = {0};
            pieces_of(l, &p, a0);
            for (int i = 0; i < p.n; i++)
                if (p.at[i].raw) write_text(l, n, p.at[i].raw);
                else write_value(l, n, p.at[i].a);
        } else write_value(l, n, settle(l, a0, expr(l, a0, NULL), NULL));
        return true;
    }
    if (is_same(s, "write") && k == 1) {
        Atom a = a0->kind == N_TEXT ? text_atom(l, a0, arena_text(l->ly->arena, str(a0) + 1, strlen(str(a0)) - 2))
                                    : settle(l, a0, expr(l, a0, NULL), NULL);
        if (a.type && !is_num(a.type) && a.type != FLAG && !is_text(a.type)) write_value(l, n, a);
        else act(l, n, I_WRITE, NULL, 1, a);
        return true;
    }
    if (is_same(s, "check") && (k == 1 || (k == 2 && args->kid[1]->kind == N_TEXT))) {
        if (k == 2 && !l->fn->proven &&
            has_values(str(args->kid[1]))) { /* the values in the text are worked out if needed */
            const Node *why = args->kid[1];
            Atom c = op1(l, n, O_NOT, FLAG, FLAG, condition(l, a0));
            Block *o = l->out;
            when(l, n, c);
            emit(l, n, I_DIVERT);
            write_plain(l, n, arena_fmt(l->ly->arena, "%s:%d: ", l->g->now->unit->file, n->line));
            Pieces p = {0};
            pieces_of(l, &p, why);
            for (int i = 0; i < p.n; i++)
                if (p.at[i].raw) write_text(l, n, p.at[i].raw);
                else write_value(l, n, p.at[i].a);
            emit(l, n, I_STOP)->slot = STOP_MISTAKE;
            l->out = o;
            l->dead = false;
            return true;
        }
        const char *t = k == 2
                            ? (const char *)(intptr_t)text_atom(
                                  l, a0, arena_text(l->ly->arena, str(args->kid[1]) + 1, strlen(str(args->kid[1])) - 2))
                                  .i
                            : arena_fmt(l->ly->arena, "'%s' is not true", show(l, a0));
        Atom c = condition(l, a0);
        act(l, n, I_CHECK, t, 1, c);
        return true;
    }
    bool best = (is_same(s, "min") || is_same(s, "max")) && a0 && a0->kind != N_FOR;
    if ((is_same(s, "sum") || is_same(s, "product") || best) && k == 1) {
        Total t = {.want = want, .product = s[0] == 'p', .best = !best ? O_COPY : s[1] == 'i' ? O_MIN : O_MAX};
        const Node *at = n;
        Node *loop = NULL;
        if (a0->kind == N_FOR) loop = (Node *)a0;
        else { /* sum(xs) */
            Node *x = node_new(l->ly, N_NAME, a0->line, a0->col, 1, node_str(l->ly, "each value", a0->line, a0->col)),
                 *none = node_new(l->ly, N_LIST, a0->line, a0->col, 0);
            Node *names = node_new(l->ly, N_LIST, a0->line, a0->col, 1, x),
                 *body = node_new(
                     l->ly, N_BLOCK, a0->line, a0->col, 1,
                     node_new(l->ly, N_LIST, a0->line, a0->col, 1, node_new(l->ly, N_EXPR, a0->line, a0->col, 1, x)));
            loop = node_new(
                l->ly, N_FOR, a0->line, a0->col, 3,
                node_new(l->ly, N_LIST, a0->line, a0->col, 1, node_new(l->ly, N_PAIR, a0->line, a0->col, 2, names, a0)),
                body, none);
        }
        t.body = loop->kid[1];
        Block *now = l->out;
        int before = now->n;
        Atom zero = whole(l, t.product);
        zero.type = INT;
        if (best) {
            Atom xs = array(l, a0);
            if (!is_num(xs.type->elem)) {
                l->via = l->g->base;
                *out = call(l, n, s, &xs, NULL, 1, want, true);
                return true;
            }
            zero = op2(l, n, O_LOAD, NULL, xs.type->elem, xs,
                       coerce(l, n, whole(l, 0), l->fn->proven ? &ly_type[T_I32] : INT));
        }
        Type *zt = zero.type;
        t.start = let(l, at, O_COPY, zt, zt, 1, zero);
        t.start->out->var = true;
        Counter *was = l->loop;
        nest(l, loop, 0, 0, add_up, &t, true);
        l->loop = was;
        if (t.other) { /* begin again, now that it is known what these are */
            l->out = now;
            now->n = before;
            if (++l->g->retries > MOST_RETRIES)
                AT(l, n, "there are too many sums inside sums here; giving one of them its own name will help");
            Atom xs = expr(l, a0, NULL);
            l->via = l->g->base;
            *out = call(l, n, s, &xs, NULL, 1, want, true);
            return true;
        }
        *out = of(t.start->out);
        return true;
    }
    for (int i = 0; i < 7; i++)
        if (is_same(s, maths[i]) && k == 1) {
            Atom a = expr(l, a0, want);
            if (!a.type) a = coerce(l, a0, a, want && is_float(want) ? want : REAL);
            if (is_int(a.type) && promotes(l)) a = coerce(l, a0, a, REAL);
            if (!is_float(a.type))
                AT(l, a0, "%s works on real numbers, f32 and f64, not on %s", s, type_text(l, a.type));
            *out = op1(l, n, math_op[i], a.type, a.type, a);
            return true;
        }
    if (is_same(s, "abs") && k == 1) {
        Atom a = settle(l, a0, expr(l, a0, want), want);
        if (!is_num(a.type) || (is_int(a.type) && !is_signed(a.type)))
            AT(l, a0, "I don't know how to use abs on %s", type_text(l, a.type));
        *out = op1(l, n, O_ABS, a.type, a.type, a);
        return true;
    }
    if (is_same(s, "pow") && k == 2) { /* x^y by name, so the two never differ */
        *out = expr(l, node_new(l->ly, N_BINARY, n->line, n->col, 3, node_str(l->ly, "^", n->line, n->col), a0, args->kid[1]), want);
        return true;
    }
    if (is_same(s, "div") && k == 2) { /* down to the whole number below, as % counts on */
        Type *const like = want && is_int(want) ? want : NULL;
        Atom a = expr(l, a0, like), b = expr(l, args->kid[1], like);
        Type *t = join(l, n, a, b, like);
        if (!is_int(t)) AT(l, n, "div is for whole numbers, and this is %s; write floor(%s / %s)", type_text(l, t), show(l, a0), show(l, args->kid[1]));
        a = coerce(l, a0, a, t);
        b = coerce(l, args->kid[1], b, t);
        if (b.kind == A_INT && !b.i) AT(l, n, "'%s' always divides by zero", show(l, n));
        *out = op2(l, n, O_DIV, t, t, a, b);
        return true;
    }
    if ((is_same(s, "min") || is_same(s, "max")) && k == 2) {
        Atom a = expr(l, a0, want), b = expr(l, args->kid[1], want);
        Type *t = join(l, n, a, b, want);
        if (!is_num(t)) AT(l, n, "I don't know how to use %s on %s", s, type_text(l, t));
        *out = op2(l, n,
                   s[1] == 'i' ? O_MIN : O_MAX,
                   t, t, coerce(l, a0, a, t), coerce(l, args->kid[1], b, t));
        return true;
    }
    if (is_same(s, "length") && k == 1) {
        Atom xs = array(l, a0);
        Type *t = want && want->kind == T_I32 ? want : l->fn->proven ? &ly_type[T_I32] : INT;
        *out = op1(l, n, O_SIZE, t, t, xs);
        return true;
    }
    if ((is_same(s, "first") || is_same(s, "last")) && k == 1) {
        Atom xs = array(l, a0),
             i = s[0] == 'f'
                     ? coerce(l, n, whole(l, 0), l->fn->proven ? &ly_type[T_I32] : INT)
                     : index_atom(l,
                                  node_new(l->ly, N_NAME, n->line, n->col, 1, node_str(l->ly, "last", n->line, n->col)),
                                  xs);
        *out = op2(l, n, O_LOAD, NULL, xs.type->elem, xs, i);
        return true;
    }
    if (is_same(s, "load") && k == 2) {
        Atom xs = array(l, a0);
        *out = op2(l, n, O_LOAD, NULL, xs.type->elem, xs, index_atom(l, args->kid[1], xs));
        return true;
    }
    if (is_same(s, "store") && k == 3) {
        Node *none = node_new(l->ly, N_LIST, n->line, n->col, 0),
             *t = node_new(l->ly, N_INDEX, n->line, n->col, 2, a0,
                           node_new(l->ly, N_LIST, n->line, n->col, 1, args->kid[1]));
        assign(l, node_new(l->ly, N_ASSIGN, n->line, n->col, 4, none, node_str(l->ly, "=", n->line, n->col), t,
                           args->kid[2]));
        return true;
    }
    if (free && layout_question(l, n, s, args, want, out)) return true;
    bool shorter = free && is_same(s, "shorten");
    if ((shorter || is_same(s, "add")) && k == 2 && is_var(a0))
        a0 = bare(a0); /* add(xs, 1) says enough, and add(var xs, 1) is welcome too */
    if ((shorter || is_same(s, "add")) && k == 2 && root_of(a0)->kind == N_NAME && find(l->env, str(root_of(a0))) &&
        find(l->env, str(root_of(a0)))->v) { /* anything else may be a function called add in a file that is used */
        Bind *b = find(l->env, str(root_of(a0)));
        if (a0->kind == N_NAME && !is_list(b->v->type)) return false;
        Block *now = l->out;
        int before = now->n;
        if (a0->kind != N_NAME) {
            Atom xs = expr(l, a0, NULL);
            l->out = now;
            now->n = before;
            if (!is_list(xs.type)) return false;
        }
        if (l->fn->proven) AT(l, n, "in proven code every list keeps its length, so it cannot get %s", shorter ? "shorter" : "longer");
        Where w;
        find_list(l, a0, &w);
        if (!shorter && !l->g->m->context->target->growing)
            AT(l, n, "a list cannot get longer in the context '%s', which has no memory to hand out while it runs (growing = false). Make it as long as it will "
                     "ever be, as in xs = fill(0, 100), and count how much of it is used",
               l->g->m->context->target->name);
        Type *t = shorter ? INT : w.type->elem;
        Atom one = coerce(l, args->kid[1], expr(l, args->kid[1], t), t);
        act(l, n, shorter ? I_SHORTEN : I_ADD, show(l, shorter ? n : a0), 2, of(w.v), one);
        Instr *x = l->out->at[l->out->n - 1];
        x->path = way(l, x, &w, 2);
        x->npath = w.n;
        return true;
    }
    if (free && is_same(s, "ntuple") && k == 2) {
        *out = ntuple(l, n, args);
        return true;
    }
    if (is_same(s, "fill") && k == 2) { /* fill(0, 100) is a list, and fill(0, (3, 4)) has two dimensions */
        const Node *many = args->kid[1];
        Type *wanted = is_list(want) ? want->elem : in_base(l, want, "Array") ? want->ftype[0]->elem : NULL;
        Atom v = expr(l, a0, wanted);
        v = wanted && !v.type ? coerce(l, a0, v, wanted) : settle(l, a0, v, NULL);
        Atom c = expr(l, many, NULL);
        if (is_tuple(c.type)) {
            Atom both[2] = {v, c};
            l->via = l->g->base;
            *out = call(l, n, "fill", both, NULL, 2, want, true);
            return true;
        }
        if (c.kind == A_INT ? c.i < 0 || (l->fn->proven && (c.i < 1 || c.i > 1 << 20)) : l->fn->proven)
            AT(l, many,
               l->fn->proven ? "in proven code the length must be a plain number from 1 to 1048576"
                             : "a list cannot be shorter than 0");
        v = apart(l, n, v);
        Arena *was = l->ly->arena;
        l->ly->arena = l->g->keep;
        Type *t = type_array(l->ly, v.type);
        l->ly->arena = was;
        *out = op2(l, n, O_FILL, t, t, coerce(l, many, c, INT), v);
        return true;
    }
    return false;
}
