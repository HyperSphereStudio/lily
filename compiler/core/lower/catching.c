/* A part of lower.c. try, catch and finally. */

/* ---- try, catch and finally */
static void add(L *l, Block *b, Instr *x) { PUSH(l->ly->arena, b->at, b->n, b->cap, x); }
static Instr *var_later(L *l, const Node *at, Value *v) {
    Instr *x = arena_get(l->ly->arena, sizeof *x);
    x->kind = I_LET;
    x->op = v->grows ? O_ROOM : O_LATER;
    x->line = at->line;
    x->out = v;
    x->type = v->type;
    return x;
}
static Atom covered(L *l, const Node *e, Type *want, bool *any) { /* a value, with every failure in it passed on */
    int was = l->trying, count = l->peeled;
    l->trying = 1;
    Atom a = expr(l, e, want);
    if (!l->dead && l->peeled == count && can_fail(a.type)) a = unwrap(l, e, a);
    l->trying = was;
    *any = l->peeled != count;
    return a;
}
static Atom attempt_catch(L *l, const Node *n, Mode mode, Type *want) {
    const Node *body = n->kid[0], *arms = n->kid[1];
    int was = l->trying;
    if (!arms->n) {
        l->trying = 1;
        Atom a = block(l, body, mode, want);
        l->trying = was;
        return a;
    }
    struct Region r = {.up = l->region, .kind = CATCH, .arms = arms, .loop = l->loop};
    Block *o = l->out, *now = new_block(l);
    Bind *env = l->env;
    Instr *done = exit_block(l, n, "done");
    Block *ends[260];
    int nend = 0;
    Choice c = {.e = n, .mode = mode, .want = want, .catching = true, .used = arena_get(l->ly->arena, (size_t)arms->n)};
    l->region = &r;
    l->out = now;
    if (body->kind == N_BLOCK) {
        l->trying = 1;
        arm_body(l, &c, body);
    } else {
        bool any;
        Atom a = covered(l, body, want, &any);
        if (!l->dead && a.type == NOTHING) c.mode = DROP;
        if (!c.want && a.type && core_holds(a.type))
            c.want = want = a.type; /* so that `catch []` knows what kind of list */
        if (c.mode == VALUE && !l->dead) {
            Result v = {l->out, a, body};
            PUSH(l->ly->arena, c.r, c.n, c.cap, v);
        }
    }
    l->trying = was;
    l->region = r.up;
    l->env = env;
    if (!l->dead) ends[nend++] = now;
    if (!r.slot && !l->generic)
        AT(l, arms->kid[0],
           "nothing in this 'try' can fail in a way this 'catch' knows; is the name of the failure right? If so, you "
           "can drop the 'catch'");
    for (Slot *s = r.slot; s;
         s = s->next) { /* one landing place for each kind of failure, so nothing is looked up while running */
        s->to->yes = now;
        now = new_block(l);
        add(l, now, s->to);
        l->out = now;
        l->dead = false;
        Atom e = of(let(l, s->at, O_COPY, s->type, s->type, 1, of(s->v))->out);
        arms_for(l, &c, arms, 0, e, s->at);
        l->env = env;
        if (!l->dead) {
            if (nend == 260) AT(l, n, "this can fail in more ways than I can keep track of");
            ends[nend++] = now;
        }
    }
    if (r.slot) all_used(l, &c, arms, "nothing here fails that way, or a line above already deals with it");
    for (Slot *s = r.slot; s; s = s->next) add(l, o, var_later(l, n, s->v));
    l->dead = false;
    Atom v = {.type = NOTHING};
    if (c.mode == VALUE && c.n) {
        l->out = o;
        v = merge(l, n, &c, want);
    }
    for (int i = 0; i < nend; i++) {
        l->out = ends[i];
        l->dead = false;
        go(l, n, done);
    }
    l->out = o;
    l->dead = false;
    done->yes = now;
    add(l, o, done);
    l->dead = !nend;
    return v;
}
static void last_words(L *l, const Node *n, bool failing) { /* one copy of a 'finally' */
    struct Region in = {.up = l->region, .kind = WITHIN_FINALLY, .loop = l->loop};
    int was = l->trying, calls = l->calls;
    Block *o = l->out, *b = new_block(l);
    l->region = &in;
    l->trying = 0;
    l->out = b;
    block(l, n->kid[2], DROP, NULL);
    if (l->dead) AT(l, n->kid[2], "this 'finally' never ends");
    l->region = in.up;
    l->trying = was;
    l->out = o;
    bool hold = failing && l->calls != calls; /* calls made while cleaning up must not write over the trail */
    if (hold) trail(l, n, TRAIL_HOLD);
    for (int i = 0; i < b->n; i++) add(l, o, b->at[i]);
    if (hold) trail(l, n, TRAIL_RESUME);
}
static Atom attempt(L *l, const Node *n, Mode mode, Type *want) {
    if (l->fn->proven) AT(l, n, "'try' and 'catch' can't be used in proven code yet");
    if (n->kid[2]->kind == N_NONE) return attempt_catch(l, n, mode, want);
    struct Region r = {.up = l->region, .kind = FINALLY, .loop = l->loop};
    Block *o = l->out, *now = new_block(l);
    Value *v = NULL;
    Bind *env = l->env;
    Instr *on = exit_block(l, n, "normal");
    l->region = &r;
    l->out = now;
    Atom a = attempt_catch(l, n, mode, want);
    bool fell = !l->dead;
    if (mode == VALUE && fell && a.type != NOTHING) {
        a = settle(l, n, a, want);
        v = holder(l, a.type);
        set(l, n, v, a);
    }
    if (fell) go(l, n, on);
    l->region = r.up;
    l->env = env;
    if (v) add(l, o, var_later(l, n, v));
    if (++l->finals > 3) AT(l, n, "a 'finally' inside a 'finally' inside a 'finally' is nested too deeply");
    for (Slot *s = r.slot; s;
         s = s->next) { /* each way out gets its own copy, so nothing has to be remembered while running */
        if (s->v) add(l, o, var_later(l, n, s->v));
        s->to->yes = now;
        now = new_block(l);
        add(l, now, s->to);
        l->out = now;
        l->dead = false;
        last_words(l, n, s->kind == GO_FAIL || (s->kind == GO_RETURN && can_fail(s->type)));
        Atom e = s->v ? of(s->v) : (Atom){.type = NOTHING};
        if (s->kind == GO_RETURN) give_back(l, s->at, e);
        else if (s->kind == GO_FAIL) fail_with(l, s->at, e, -1);
        else go_around(l, s->at, s->kind == GO_BREAK);
    }
    on->yes = now;
    add(l, o, on);
    l->out = o;
    l->dead = false;
    if (fell) last_words(l, n, false);
    l->finals--;
    l->dead = !fell;
    return v ? of(v) : (Atom){.type = NOTHING};
}
static Atom choice(L *l, const Node *e, Mode mode, Type *want) {
    Choice c = {.e = e, .mode = mode, .want = want};
    bool kinds = false;
    if (e->kind == N_MATCH) {
        c.subject = settle(l, e->kid[0], expr(l, e->kid[0], NULL), NULL);
        kinds = c.subject.type->kind >= T_STRUCT;
        if (!kinds && !is_num(c.subject.type) && c.subject.type != FLAG && !is_text(c.subject.type))
            AT(l, e->kid[0], "I can only match numbers, text, yes-or-no and choices so far, not %s",
               type_text(l, c.subject.type));
        if (c.subject.kind == A_VALUE && c.subject.v->var)
            c.subject = is_text(c.subject.type)
                            ? clone(l, e, c.subject)
                            : of(let(l, e, O_COPY, c.subject.type, c.subject.type, 1, c.subject)->out);
        else if (kinds && e->kid[0]->kind == N_NAME) c.alias = str(e->kid[0]);
    }
    Block *o = l->out, *mine = new_block(l);
    l->out = mine; /* the value is declared before this block once its type is known */
    if (kinds) {
        c.used = arena_get(l->ly->arena, (size_t)e->kid[1]->n + 1);
        if (c.subject.type->named)
            for (int i = 0; i < e->kid[1]->n; i++) { /* a misspelled case must not quietly fit everything */
                const Node *p = e->kid[1]->kid[i]->kid[0];
                if (p->kind != N_NAME || pattern_type(l, p, NULL)) continue;
                Guess g = {str(p), NULL, 9};
                for (int k = 0; k < c.subject.type->nfield; k++) {
                    const TypeDef *d = def_of(c.subject.type->ftype[k]);
                    const char *is = d ? d->name : c.subject.type->ftype[k]->name;
                    if (!strcasecmp(str(p), is)) {
                        g.best = is;
                        g.d = 0;
                    }
                    guess(&g, is);
                }
                AT(l, p, "'%s' is not a kind of %s%s. For everything else, write 'else'", str(p),
                   type_text(l, c.subject.type), g.best ? arena_fmt(l->ly->arena, "; perhaps '%s'", g.best) : "");
            }
        if (c.subject.type->kind == T_CHOICE) {
            split(l, &c, e->kid[1], 0, c.subject, e);
            all_used(l, &c, e->kid[1], "the value cannot be that, or a line above already deals with it");
        } else arms_for(l, &c, e->kid[1], 0, c.subject, e);
    } else choose(l, &c, 0);
    if (mode == VALUE && c.n == 1 && !l->dead && c.r[0].end == mine) { /* the machine has decided, so there is nothing to choose */
        l->out = o;
        for (int i = 0; i < mine->n; i++) add(l, o, mine->at[i]);
        return settle(l, e, c.r[0].a, want && !can_fail(want) ? want : NULL);
    }
    bool dead = l->dead;
    l->out = o;
    l->dead = false;
    Atom v = {.type = NOTHING};
    if (mode == VALUE && c.n) v = merge(l, e, &c, want);
    for (int i = 0; i < mine->n; i++) add(l, o, mine->at[i]);
    l->dead = dead;
    return v;
}
