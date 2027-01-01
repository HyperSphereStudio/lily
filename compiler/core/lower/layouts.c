/* A part of lower.c. How a program says where C keeps the fields of a struct, and how it asks.

   Saying it uses `where`, which always means "this must hold":
       on a type    packed   packed(2)   bytes(64)   aligned(16)   bigendian   littleendian
       on a field   at(8)    bigendian   littleendian
   layout.c in core/ turns that into places. Asking is done with sizeof, alignof, offsetof, layout, tobytes and frombytes. */

enum { NO_WORD, W_PACKED, W_BYTES, W_ALIGNED, W_BIG_ENDIAN, W_LITTLE_ENDIAN, W_AT };
/* Is this condition a word about the layout? A field with such a name comes first: then it is an ordinary condition. */
static int layout_word(const Node *w, const Node *fields, bool on_type) {
    static const char *const words[] = {"", "packed", "bytes", "aligned", "bigendian", "littleendian", "at"};
    bool call = w->kind == N_CALL && w->kid[0]->kind == N_NAME && w->kid[1]->n == 1;
    if (!call && w->kind != N_NAME) return NO_WORD;
    const char *s = str(call ? w->kid[0] : w);
    for (int i = 0; !call && i < fields->n; i++)
        if (fields->kid[i]->kind == N_DECLARE && is_same(fields->kid[i]->kid[1]->text, s)) return NO_WORD;
    for (int i = 1; i <= W_AT; i++) {
        if (!is_same(words[i], s)) continue;
        if (i == W_BIG_ENDIAN || i == W_LITTLE_ENDIAN) return call ? NO_WORD : i;
        if (i == W_PACKED) return on_type ? i : NO_WORD;
        return call && on_type == (i != W_AT) ? i : NO_WORD;
    }
    return NO_WORD;
}
/* length: u32 where bigendian, in a type that has a field bigendian: two meanings, and the wrong one would be silent */
static void not_both(L *l, const Node *w, const Node *fields) {
    static const char *const words[] = {"packed", "bigendian", "littleendian"};
    for (int i = 0; i < 3; i++)
        if (is_name(w, words[i]))
            for (int k = 0; k < fields->n; k++)
                if (fields->kid[k]->kind == N_DECLARE && is_same(fields->kid[k]->kid[1]->text, words[i]))
                    AT(l, w,
                       "'%s' is a word about the layout and also a field here, so this could mean two things; please "
                       "pick another name for the field",
                       words[i]);
}
static int layout_number(L *l, const Node *w, int word) {
    const Node *a = w->kid[1]->kid[0];
    if (word == W_BYTES && is_name(a, "pointer")) {
        need(l, a, "Pointer");
        return BYTES_POINTER;
    }
    if (word == W_BYTES && is_name(a, "clong")) {
        need(l, a, "Clong");
        return BYTES_LONG;
    }
    long long v = -1;
    if (!plain_int(a, &v) || v < (word != W_AT))
        AT(l, a,
           word == W_AT ? "at needs the number of bytes from the start, as in at(8)"
                        : "%s needs a number of bytes, as in %s(8)",
           str(w->kid[0]), str(w->kid[0]));
    if ((word == W_PACKED || word == W_ALIGNED) && (v & (v - 1) || v > 4096))
        AT(l, a, "%s needs 1, 2, 4, 8 or another power of two", str(w->kid[0]));
    if (v > MOST_BYTES_IN_C) AT(l, a, "%s is too large; %d bytes is the most", str(w->kid[0]), MOST_BYTES_IN_C);
    return (int)v;
}
/* notes down everything that the type t says about its layout */
static void note_layout(L *l, Type *t, const Node *on_type, const Node *fields) {
    Arena *a = l->g->keep;
    for (int i = 0; i < on_type->n; i++) {
        const Node *w = on_type->kid[i];
        int word = layout_word(w, fields, true);
        Layout *k = core_asked(a, t);
        if (!word)
            AT(l, w,
               "I can't check conditions on a whole type yet; put it on a field, as in high: Int where high >= low. "
               "About its layout in C "
               "a type can say packed, bytes(64), aligned(16) and bigendian");
        if (word == W_BIG_ENDIAN || word == W_LITTLE_ENDIAN)
            memset(k->order, word == W_BIG_ENDIAN ? HIGH_FIRST : LOW_FIRST, (size_t)t->nfield);
        else if (word == W_PACKED) k->pack = w->kind == N_CALL ? layout_number(l, w, word) : 1;
        else if (word == W_BYTES) k->bytes = layout_number(l, w, word);
        else k->asked_align = layout_number(l, w, word);
    }
    bool said = on_type->n > 0;
    for (int f = 0; f < t->nfield; f++) {
        const Node *d = fields->kid[f], *type = d->kid[2];
        long long n;
        if (is_list(t->ftype[f]) && type->kind == N_INDEX && type->kid[1]->n == 2 &&
            plain_int(type->kid[1]->kid[1], &n)) {
            core_asked(a, t)->count[f] = (int)n; /* Array[u8, 16] */
        }
        for (int i = 0; i < d->kid[3]->n; i++) {
            const Node *w = d->kid[3]->kid[i];
            int word = layout_word(w, fields, false);
            if (word == W_AT) core_asked(a, t)->want[f] = layout_number(l, w, word);
            if (word == W_BIG_ENDIAN) core_asked(a, t)->order[f] = HIGH_FIRST;
            if (word == W_LITTLE_ENDIAN) core_asked(a, t)->order[f] = LOW_FIRST;
            said |= word != NO_WORD;
        }
    }
    if (said) { /* a layout that cannot be is refused where it is written, even if nobody uses it */
        const Layout *k = core_layout(a, t);
        if (k->wrong) AT(l, t->def, "%s", k->wrong);
    }
}

/* ---- asking */
static Type *type_named(L *l, const Node *n) { /* a type as the value of a function: sizeof(Header) */
    Type *t = resolve(l, n, false);
    if (!t && asks_context(l, n)) need(l, n, n->kid[1]->text);
    if (!t) AT(l, n, "a type goes here, as in sizeof(Header)");
    return t;
}
static void in_c(L *l, const Node *n, const Type *t, int *size, int *align) {
    const char *wrong = NULL;
    if (t->kind == T_STRUCT && !core_narrow(t)) need(l, n, "alignment");
    if (t->stands) *size = *align = 1;
    else if (!core_in_c(l->g->keep, t, size, align, &wrong))
        AT(l, n, strncmp(wrong, "the field", 9) && strncmp(wrong, t->name, strlen(t->name)) ? "%s %s" : "%.0s%s",
           type_text(l, t), wrong);
}
/* the layout as a table, for people */
static const char *layout_table(L *l, const Node *n, Type *t) {
    int size, align;
    in_c(l, n, t, &size, &align);
    Buf b = {0};
    buf_fmt(&b, "%s: %d byte%s, at multiples of %d\\n", type_text(l, t), size, size == 1 ? "" : "s", align);
    const Layout *k = t->kind == T_STRUCT && !core_narrow(t) ? t->layout : NULL;
    int end = 0;
    for (int i = 0; k && i <= t->nfield; i++) {
        int at = i < t->nfield ? k->at[i] : size;
        if (at > end) buf_fmt(&b, "  %4d  %4d  (nothing)\\n", end, at - end);
        if (i == t->nfield) break;
        const Type *w = t->ftype[i];
        int each, a, many = is_list(w) ? k->count[i] : 1;
        in_c(l, n, is_list(w) ? w->elem : w, &each, &a);
        buf_fmt(&b, "  %4d  %4d  %s: %s", at, each * many, t->field[i], is_list(w) ? "Array[" : "");
        buf_fmt(&b, "%s", type_text(l, is_list(w) ? w->elem : w));
        if (is_list(w)) buf_fmt(&b, ", %d]", many);
        buf_fmt(&b, k->order[i] == HIGH_FIRST ? ", bigendian\\n" : k->order[i] ? ", littleendian\\n" : "\\n");
        end = at + each * many;
    }
    const char *s = arena_text(l->g->keep, b.data, b.len - 2);
    buf_free(&b);
    return s;
}
static const Type *bytes_of_what(L *l, const Node *n, const Type *t) { /* a value, or a list of them */
    const Type *w = is_list(t) ? t->elem : t;
    int size, align;
    in_c(l, n, w, &size, &align);
    if (size > 1) need(l, n, "highfirst");
    return w;
}
/* Bytes come from outside, so they can be wrong: then the answer is BadBytes, a failure like any other. */
static Atom read_bytes(L *l, const Node *n, Atom raw, Type *t, int size) {
    Type *bad = make_struct(l, type_in(l->g->base, "BadBytes"), NULL, n), *both[2] = {t, bad};
    Type *r = make_choice(l, n, both, 2, NULL, NULL);
    const char *name = type_text(l, t);
    Atom given = later(l, n, r), many = op1(l, n, O_SIZE, INT, INT, raw), each = coerce(l, n, whole(l, size), INT);
    Atom fits = is_list(t)
                    ? op2(l, n, O_EQ, INT, FLAG, op2(l, n, O_MOD, INT, INT, many, each), coerce(l, n, whole(l, 0), INT))
                    : op2(l, n, O_EQ, INT, FLAG, many, each);
    Atom *why = arena_get(l->ly->arena, sizeof *why);
    *why = text_atom(l, n,
                     arena_fmt(l->ly->arena,
                               is_list(t) ? "in %s each one takes %d bytes, and these do not come out even"
                                          : "a %s takes %d bytes, and these are more or fewer",
                               name, size));
    set(l, n, given.v, either(l, n, make(l, n, bad, why), r));
    Block *o = l->out;
    when(l, n, fits);
    Atom v = of(let(l, n, O_FROM_BYTES, t, t, 1, raw)->out);
    if (has_rules(t)) {
        Atom held = of(let(l, n, O_COPY, FLAG, FLAG, 1, truth(true))->out);
        held.v->var = true;
        hold_rules(l, n, v, "bytes", held.v);
        why = arena_get(l->ly->arena, sizeof *why);
        *why = text_atom(l, n, arena_fmt(l->ly->arena, "these bytes break a condition of %s", name));
        set(l, n, given.v, either(l, n, make(l, n, bad, why), r));
        when(l, n, held);
    }
    set(l, n, given.v, either(l, n, v, r));
    l->out = o;
    l->calls++;
    return l->trying ? unwrap(l, n, given) : given;
}
static bool layout_question(L *l, const Node *n, const char *s, const Node *args, Type *want, Atom *out) {
    if (args->n != 1) return false;
    const Node *a = args->kid[0];
    int size, align;
    bool how_large = is_same(s, "sizeof");
    if (how_large || is_same(s, "alignof")) {
        in_c(l, a, type_named(l, a), &size, &align);
        *out = coerce(l, n, whole(l, how_large ? size : align), INT);
        return true;
    }
    if (is_same(s, "offsetof")) {
        Type *t = a->kind == N_FIELD ? resolve(l, a->kid[0], false) : NULL;
        int f = t && t->kind == T_STRUCT ? field_of(t, a->kid[1]->text) : -1;
        if (f < 0) AT(l, a, "offsetof needs a type and one of its fields, as in offsetof(Header.length)");
        in_c(l, a, t, &size, &align);
        *out = coerce(l, n, whole(l, core_narrow(t) ? 0 : t->layout->at[f]), INT);
        return true;
    }
    if (is_same(s, "layout")) {
        *out = text_atom(l, n, layout_table(l, a, type_named(l, a)));
        return true;
    }
    if (is_same(s, "tobytes") && l->g->now->unit->std) { /* what bytes(x) is made of */
        Atom v = expr(l, a, NULL);
        sure(l, a, v);
        if (!v.type)
            AT(l, a, "say what kind of number this is, as in bytes(i32(%s)); that decides how many bytes it takes",
               show(l, a));
        bytes_of_what(l, a, v.type);
        *out = of(let(l, n, O_TO_BYTES, v.type, list_of(l, n, &ly_type[T_U8]), 1, v)->out);
        return true;
    }
    if (is_same(s, "frombytes") && l->g->now->unit->std) { /* what read(T, bytes) in the library is made of */
        if (can_fail(want)) want = want->ftype[0];
        if (!want || want == NOTHING) AT(l, n, "say what these bytes are, as in read(Header, %s)", show(l, a));
        in_c(l, n, bytes_of_what(l, n, want), &size, &align);
        Type *list = list_of(l, n, &ly_type[T_U8]);
        *out = read_bytes(l, n, settle(l, a, coerce(l, a, expr(l, a, list), list), list), want, size);
        return true;
    }
    return false;
}
