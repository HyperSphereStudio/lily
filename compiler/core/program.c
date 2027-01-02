/* One program, from its text to checked Core, with everything it uses. */
#include "compile.h"
#include "system.h"
#include <string.h>

static void begin(Program *p, const char *file, const char *source, size_t length, const Target *machine, const Runner *runner) {
    *p = (Program){0};
    p->root = arena_new();
    p->ly = (Ly){.arena = p->root, .file = file, .src = source, .len = length};
    context_begin(&p->context, machine);
    p->core.ly = &p->ly;
    p->core.context = &p->context;
    p->core.runner = runner;
}
void program_begin(Program *p, const char *file, const char *source, size_t length, const Runner *runner) {
    begin(p, file, source, length, target_here(), runner);
    ly_know_words(&p->ly);
}
void program_share(Program *p, Source *s, const Target *machine, const Runner *runner) {
    begin(p, s->file, s->src, s->len, machine, runner);
    __atomic_fetch_add(&s->users, 1, __ATOMIC_RELAXED);
    p->source = s;
    p->ly.symbols = symbols_over(p->root, s->symbols);
}
/* Reading fills an arena that belongs to the source alone. From then on nobody writes into it. */
static void read_source(Program *p) {
    Ly *ly = &p->ly;
    Arena *keep = arena_new();
    Source *s = p->source = arena_get(keep, sizeof *s);
    *s = (Source){.keep = keep, .users = 1, .len = ly->len};
    ly->file = s->file = arena_text(keep, ly->file, strlen(ly->file));
    ly->src = s->src = arena_text(keep, ly->src, ly->len);
    ly->arena = keep;
    ly->symbols = NULL;
    ly_know_words(ly);
    Node *tree = ly_parse(ly, ly->src, ly->len);
    s->unit = units_load(ly, tree, &s->units);
    s->symbols = ly->symbols;
    ly->arena = p->root;
    ly->symbols = symbols_over(p->root, s->symbols);
}
/* A few lines can ask for more than any computer has: types inside of types, or a huge list worked out beforehand. So reading a program
   may take half of the memory there is, and then stops with a message. */
static PER_THREAD Ly *reading;
static void too_much(void) {
    ly_fail(reading, 0, 0,
            "reading this program would take more memory than I may use; is there a type or a list that grows without "
            "an end?");
}
/* Lines that come after those of the program. They are read as if they stood there, so a message about them has a line number that exists */
static Node *read_after(Program *p, Unit *u, Buf *whole, const char *lines) {
    Ly *ly = &p->ly;
    whole->len = 0;
    buf_add(whole, u->src, u->len);
    if (u->len && u->src[u->len - 1] != '\n') buf_add(whole, "\n", 1);
    const size_t before = whole->len;
    buf_add(whole, lines, strlen(lines));
    Arena *const room = arena_new();
    char *t = arena_get(room, whole->len + 1);
    size_t n = 0;
    for (size_t i = 0; i < before; i++)
        if (whole->data[i] == '\n') t[n++] = '\n';
    memcpy(t + n, whole->data + before, whole->len - before);
    n += whole->len - before;
    ly->trial = room; /* let go with the program if this jumps away */
    ly->file = u->file;
    ly->src = whole->data;
    ly->len = whole->len;
    Node *tree = ly_parse(ly, t, n);
    ly->trial = NULL;
    arena_free(room);
    return tree;
}
static void only_definitions(Program *p, const Node *lines) {
    for (int i = 0; i < lines->n; i++) {
        const Node *n = lines->kid[i];
        if (n->kind == N_USE)
            ly_fail(&p->ly, n->line, n->col, "what a program uses is read once, with the program; please put this line there");
        if (n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_CONCEPT && n->kind != N_CLAIM && n->kind != N_LIBRARY && n->kind != N_CONTEXT)
            ly_fail(&p->ly, n->line, n->col, "only definitions can be added to a program; a line that does something can be run instead");
    }
}
/* ---- the files that are compiled: those of the source, and under them the contexts that the program is for */
static void put(Program *p, int *cap, const Unit *u) {
    for (int i = 0; i < p->units; i++)
        if (p->unit[i] == u) return;
    if (u->base) return; /* it goes last */
    PUSH(p->root, p->unit, p->units, *cap, (Unit *)u);
    for (int i = 0; i < u->nuse; i++)
        if (u->use[i]->std || u->context) put(p, cap, u->use[i]);
}
static const Node *said_use(const Unit *u, const char *name) { /* the place where it says so, for messages */
    const Node *xs = u->tree->kid[0];
    for (int i = 0; i < xs->n; i++)
        for (int k = 0; xs->kid[i]->kind == N_USE && k < xs->kid[i]->kid[0]->n; k++)
            if (is_same(xs->kid[i]->kid[0]->kid[k]->kid[0]->text, name)) return xs->kid[i]->kid[0]->kid[k];
    return xs;
}
static void gather(Program *p) {
    const Source *s = p->source;
    const Target *t = p->context.target;
    Ly *ly = &p->ly;
    int cap = 0;
    Unit **copy = arena_get(p->root, (size_t)s->units * sizeof *copy);
    for (int i = 0; i < s->units; i++) { /* what a file uses can depend on the context, so each gets a list of its own */
        Unit *u = s->unit[i];
        if (u->std) continue; /* the library comes in below, and only what this context has */
        copy[i] = arena_get(p->root, sizeof *u);
        *copy[i] = *u;
        u = copy[i];
        const Unit *there = i ? target_layer(t, u->name) : NULL;
        if (there && !strcmp(there->src, u->src)) continue; /* the file of this very context, which is here already */
        PUSH(p->root, p->unit, p->units, cap, u);
    }
    for (int i = 0; i < s->units; i++) {
        Unit *u = copy[i];
        bool here = false;
        for (int k = 0; k < p->units && u; k++) here |= p->unit[k] == u;
        if (!here) continue;
        u->use = arena_get(p->root, ((size_t)u->nuse + (size_t)t->nloaded + 1) * sizeof *u->use);
        int kept = 0;
        for (int k = 0; k < u->nuse; k++) {
            Unit *v = s->unit[i]->use[k];
            const char *lacks = v->std ? target_without(t, v) : NULL;
            const Unit *there = v->std ? NULL : target_layer(t, v->name);
            if (there && !v->context && strcmp(there->src, v->src)) there = NULL; /* a file of yours that only has the same name */
            if (p->core.waits && (lacks || (v->context && !there))) { /* only what is done there matters, and that may not need it */
                p->missing = v->name;
                p->core.partly = true;
                continue;
            }
            if (lacks || (v->context && !there)) {
                const Node *at = said_use(u, v->name);
                ly->file = u->file;
                ly->src = u->src;
                ly->len = u->len;
                if (lacks) {
                    Buf has = {0};
                    target_having(&has, lacks);
                    const char *where = has.len ? arena_fmt(p->root, "; %s load%s it", has.data, strchr(has.data, ' ') ? "" : "s") : "";
                    buf_free(&has);
                    if (strcmp(lacks, v->name)) ly_fail(ly, at->line, at->col, "'%s' is made with '%s', and the context '%s' does not load that%s", v->name, lacks, t->name, where);
                    ly_fail(ly, at->line, at->col, "the context '%s' does not load the library '%s'%s", t->name, lacks, where);
                }
                ly_fail(ly, at->line, at->col, "this is only for contexts that stand on %s, and '%s' does not", v->name, t->name);
            }
            for (int j = 0; j < s->units && !v->std; j++)
                if (s->unit[j] == v) v = copy[j];
            u->use[kept++] = there ? (Unit *)there : v;
        }
        for (int k = 0; k < t->nloaded; k++) { /* what the context gives to everyone is as if each file had asked for it */
            if (!t->loaded[k].everyone || !strcmp(t->loaded[k].name, "base")) continue;
            Unit *v = (Unit *)library_unit(t->loaded[k].name);
            bool has = false;
            for (int j = 0; j < kept; j++) has |= u->use[j] == v;
            if (!has) u->use[kept++] = v;
        }
        u->nuse = kept;
    }
    for (int i = 0, n = p->units; i < n; i++)
        for (int k = 0; k < p->unit[i]->nuse; k++)
            if (p->unit[i]->use[k]->std) put(p, &cap, p->unit[i]->use[k]);
    for (int i = t->nlayer - 1; i >= 0; i--) put(p, &cap, t->layer[i]);
    /* The signs of the language mean functions of base: a .. b is a Range. Without it, a place for them is there and nothing in it */
    Unit *last = (Unit *)library_unit("base");
    if (!target_everyone(t, "base")) {
        last = arena_get(p->root, sizeof *last);
        *last = (Unit){.name = "base", .file = "base", .src = "", .std = true, .base = true, .print = true};
        last->tree = node_new(ly, N_PROGRAM, 1, 1, 1, node_new(ly, N_LIST, 1, 1, 0));
    }
    PUSH(p->root, p->unit, p->units, cap, last);
}
/* ---- in context gpu: ... The contexts of one program know each other, so one can go to the next and that one back to the first */
void core_mistake(Ly *to, const Ly *from) {
    to->file = from->file;
    to->src = from->src;
    to->len = from->len;
    to->making = from->making;
    to->unsafe_text = from->unsafe_text;
    const Program *p = (const Program *)(const void *)from;
    if (p->missing && p->outer && !strncmp(from->error, "I don't know", 12))
        ly_fail(to, from->line, from->col, "%.400s. The context %s has no '%s'", from->error, p->context.target->name, p->missing);
    ly_fail(to, from->line, from->col, "%s", from->error);
}
Core *core_place(Core *from, const char *name, const Target *t) {
    Program *p = (Program *)(void *)from->ly; /* its first field */
    if (p->outer) p = p->outer;
    if (t == p->context.target) return &p->core;
    for (struct Place *q = p->places; q; q = q->next)
        if (q->target == t && is_same(q->name, name)) return &q->p->core;
    struct Place *q = arena_get(p->root, sizeof *q);
    *q = (struct Place){p->places, arena_text(p->root, name, strlen(name)), t, arena_get(p->root, sizeof(Program))};
    Program *const w = q->p;
    program_share(w, p->source, t, p->core.runner);
    p->places = q;
    w->outer = p;
    w->extra = p->extra;
    w->nextra = p->nextra;
    w->core.host = p->core.host;
    w->core.waits = true;
    w->ly.will_run = p->ly.will_run;
    if (setjmp(w->ly.escape)) core_mistake(from->ly, &w->ly);
    program_compile(w);
    return &w->core;
}
static void guarded(Program *, void (*)(Program *));
static void one_more(Program *p) { p->caught_up |= core_catch_up(&p->core); }
static void catch_up(Program *p) { /* until nobody wants anything from anybody */
    for (bool any = p->places != NULL; any;) {
        any = core_catch_up(&p->core);
        for (struct Place *q = p->places; q; q = q->next) {
            Program *const w = q->p;
            w->caught_up = false;
            if (setjmp(w->ly.escape)) core_mistake(&p->ly, &w->ly);
            guarded(w, one_more);
            any |= w->caught_up;
        }
    }
}
static void compile(Program *p) {
    if (!p->source) read_source(p);
    gather(p);
    Unit *u = p->unit[0];
    u->context = p->is_context;
    u->level = p->context.target->nlayer + 1;
    if (p->nextra) { /* the same file, and a list of its lines that can grow. The lines themselves are still those of the source */
        Node *all = arena_get(p->root, sizeof *all), *list = node_new(&p->ly, N_LIST, 1, 1, 0);
        *all = *u->tree;
        all->kid = arena_get(p->root, sizeof *all->kid);
        all->kid[0] = list;
        for (int i = 0; i < u->tree->kid[0]->n; i++) node_add(&p->ly, list, u->tree->kid[0]->kid[i]);
        u->tree = all;
        for (int k = 0; k < p->nextra; k++) {
            const Node *more = read_after(p, u, &p->text, p->extra[k])->kid[0];
            only_definitions(p, more);
            for (int i = 0; i < more->n; i++) node_add(&p->ly, list, more->kid[i]);
            u->src = arena_text(p->root, p->text.data, p->text.len);
            u->len = p->text.len;
        }
    }
    core_lower(&p->core, p->unit, p->units);
    if (!p->outer) catch_up(p);
}
static void more(Program *p) {
    Unit *u = p->unit[0];
    const char *src = u->src;
    const size_t len = u->len;
    Node *tree = read_after(p, u, &p->text, p->more.lines), *xs = tree->kid[0];
    for (int i = 0; i < xs->n; i++) {
        const NodeKind k = xs->kid[i]->kind;
        if (k == N_USE || k == N_DEFINE || k == N_TYPE || k == N_CONCEPT || k == N_CLAIM || k == N_LIBRARY || k == N_CONTEXT)
            ly_fail(&p->ly, xs->kid[i]->line, xs->kid[i]->col, "this defines something, so it has to be added to the program; only other lines can be run");
    }
    if (p->more.show) {
        Node *last = xs->n ? xs->kid[xs->n - 1] : NULL;
        if (!last || last->kind != N_EXPR) ly_fail(&p->ly, last ? last->line : 0, last ? last->col : 0, "the last line has to be a value, as in area(2)");
        Node *said = node_new(&p->ly, N_NAME, last->line, last->col, 1, node_str(&p->ly, "print", last->line, last->col));
        last->kid[0] = node_new(&p->ly, N_CALL, last->line, last->col, 2, said, node_new(&p->ly, N_LIST, last->line, last->col, 1, last->kid[0]));
    }
    u->src = p->text.data;
    u->len = p->text.len;
    p->more.made = core_more(&p->core, tree);
    if (!p->outer) catch_up(p);
    u->src = src;
    u->len = len;
}
/* Whatever reads or makes a program goes through here: with its own types, and with a limit to its memory */
static void guarded(Program *p, void (*work)(Program *)) {
    void (*asked)(void) = ly_no_memory;
    Ly *before = reading;
    Context *const was = context_enter(&p->context);
    const size_t most = arena_most, half = sys_memory() / 2;
    jmp_buf outer;
    memcpy(&outer, &p->ly.escape, sizeof outer);
    const bool failed = setjmp(p->ly.escape);
    if (!failed) {
        reading = &p->ly;
        ly_no_memory = too_much;
        arena_most = half ? __atomic_load_n(&arena_live, __ATOMIC_RELAXED) + half : 0;
        work(p);
    }
    context_enter(was);
    ly_no_memory = asked;
    reading = before;
    arena_most = most;
    memcpy(&p->ly.escape, &outer, sizeof outer);
    if (failed) longjmp(p->ly.escape, 1);
}
void program_compile(Program *p) { guarded(p, compile); }
static void needed(Program *p) { core_need(&p->core, p->needs); }
void program_need(Core *m, Function *f) {
    Program *const p = (Program *)(void *)m->ly; /* its first field */
    p->needs = f;
    guarded(p, needed);
}
Function *program_more(Program *p, const char *lines, bool show) {
    p->more.lines = lines;
    p->more.show = show;
    guarded(p, more);
    return p->more.made;
}
Source *source_read(const char *file, const char *text, size_t length, Buf *why) {
    Arena *const room = arena_new();
    Program *const p = arena_get(room, sizeof *p);
    program_begin(p, file, text, length, NULL);
    p->ly.will_run = true;
    Source *volatile s = NULL;
    if (setjmp(p->ly.escape)) ly_tell(&p->ly, why);
    else {
        guarded(p, read_source);
        s = p->source;
        __atomic_fetch_add(&s->users, 1, __ATOMIC_RELAXED);
    }
    program_end(p);
    arena_free(room);
    return s;
}
void source_leave(Source *s) { /* the last one puts out the light */
    if (s && !__atomic_sub_fetch(&s->users, 1, __ATOMIC_ACQ_REL)) arena_free(s->keep);
}
void core_show_types(Core *m, Buf *t) {
    for (int i = 0; i < m->nstruct; i++) {
        const Type *k = m->structs[i];
        if (can_fail(k)) continue;
        if (k->mutable) buf_fmt(t, "mutable ");
        buf_fmt(t, k->kind == T_CHOICE ? "type %s = " : k->nfield ? "type %s" : "type %s\n", k->name);
        if (k->kind != T_CHOICE && k->nfield) {
            core_layout_words(t, k, -1);
            buf_fmt(t, ":\n");
        }
        for (int j = 0; j < k->nfield; j++) {
            if (k->kind == T_CHOICE) {
                buf_fmt(t, "%s", j ? " or " : "");
                core_print_type(t, k->ftype[j]);
                continue;
            }
            buf_fmt(t, "    %s: ", k->field[j]);
            if (k->layout && k->layout->count[j] >= 0) { /* Array[u8, 16] */
                buf_fmt(t, "Array[");
                core_print_type(t, k->ftype[j]->elem);
                buf_fmt(t, ", %d]", k->layout->count[j]);
            } else core_print_type(t, k->ftype[j]);
            core_layout_words(t, k, j);
            buf_fmt(t, "\n");
        }
        if (k->kind == T_CHOICE) buf_fmt(t, "\n");
    }
}
static void show(Core *m, Buf *b) {
    Context *was = context_enter(m->context);
    core_show_types(m, b);
    for (int i = 0; i < m->nfn; i++)
        if (m->fn[i]->body || m->fn[i]->library) {
            buf_fmt(b, "\n");
            core_print(b, m->fn[i]);
        }
    context_enter(was);
}
void core_show_places(Core *m, Buf *b) {
    const Program *p = (const Program *)(const void *)m->ly; /* its first field */
    for (const struct Place *q = p->places; q; q = q->next) {
        Buf there = {0};
        show(&q->p->core, &there);
        buf_fmt(b, "\n# in context %s:\n", q->p->context.target->name);
        for (size_t i = 0, end; i < there.len; i = end + 1) {
            for (end = i; end < there.len && there.data[end] != '\n';) end++;
            buf_add(b, end > i ? "#     " : "#", end > i ? 6 : 1);
            buf_add(b, there.data + i, end - i);
            buf_add(b, "\n", 1);
        }
        buf_free(&there);
    }
}
void core_show(Core *m, Buf *b) {
    show(m, b);
    core_show_places(m, b);
}
void program_end(Program *p) {
    for (struct Place *q = p->places; q; q = q->next) program_end(q->p);
    contexts_end(&p->core);
    if (p->ly.tried)
        for (int i = 0; i < p->ly.tried->nfn; i++) core_forget(p->ly.tried->fn[i]); /* a mistake came in the middle */
    for (int i = 0; i < p->core.nfn; i++) core_forget(p->core.fn[i]);
    arena_free(p->ly.scratch);
    arena_free(p->ly.trial);
    source_leave(p->source);
    arena_free(p->root);
    buf_free(&p->shown);
    buf_free(&p->text);
    *p = (Program){0};
}

/* A program that claims something false does not run. After everything has compiled, each law is tried by the runner, where
   code can only compute; what it prints is thrown away. Only a counterexample refuses: not being able to try a law, or running
   out of time, proves nothing, and `check` says so. Uses its own arena and keeps nothing. */
enum { LAW_STEPS = 20000000 };
typedef struct { /* kept in an arena, because a mistake jumps past everything that C keeps in registers */
    Program w;
    Buf said, why;
    const char *doubt;
    char text[sizeof((Ly *)0)->error];
} Trial;
bool program_laws_hold(const Program *of, Buf *tell, bool tips) {
    Unit **unit = of->unit;
    const int units = of->units;
    bool any = false;
    for (int u = 0; u < units; u++)
        for (int i = 0; i < unit[u]->tree->kid[0]->n; i++) any |= unit[u]->tree->kid[0]->kid[i]->kind == N_CLAIM;
    if (!any || !of->core.runner) return true;
    Arena *const room = arena_new();
    Trial *const t = arena_get(room, sizeof *t);
    Program *const w = &t->w;
    program_share(w, of->source, of->context.target, of->core.runner);
    w->extra = of->extra;
    w->nextra = of->nextra;
    w->core.testing = w->core.only_computes = true;
    Context *const was = context_enter(&w->context);
    if (setjmp(w->ly.escape)) {
        memcpy(t->text, w->ly.error, sizeof t->text);
        t->doubt = t->text;
    } else {
        compile(w);
        if (w->core.runner->run(&w->core, &t->said, &t->why, LAW_STEPS)) t->doubt = t->why.data;
    }
    context_enter(was);
    bool good = true;
    buf_add(&t->said, "", 0);
    for (char *s = t->said.data, *e; s && *s; s = e) {
        e = strchr(s, '\n');
        e = e ? e + 1 : s + strlen(s);
        if (strncmp(s, "WRONG  ", 7)) continue;
        if (good)
            buf_fmt(tell, "%s makes a claim that has an exception, so I stopped here. This is what I found:\n",
                    of->ly.file);
        good = false;
        buf_add(tell, s + 5, (size_t)(e - s) - 5);
        while (!strncmp(e, "       ", 7)) {
            s = e;
            e = strchr(s, '\n');
            e = e ? e + 1 : s + strlen(s);
            buf_add(tell, s, (size_t)(e - s));
        }
    }
    if (good && t->doubt && tips)
        buf_fmt(tell, "%s: a small tip: I could not try every law of its claims (%s)\n", of->ly.file, t->doubt);
    program_end(w);
    buf_free(&t->said);
    buf_free(&t->why);
    arena_free(room);
    return good;
}

/* The same program for one more machine: a second compiler for the same source, which is gone at the end. So ten machines one after the
   other take no more memory than the largest of them, only more time. */
bool program_also(const Program *of, const Target *machine, Buf *why) {
    Arena *const room = arena_new();
    Program *const w = arena_get(room, sizeof *w);
    program_share(w, of->source, machine, of->core.runner);
    w->core.host = of->core.host;
    w->core.forget = w->core.whole = true;
    volatile bool good = false;
    if (setjmp(w->ly.escape)) ly_tell(&w->ly, why);
    else {
        program_compile(w);
        good = program_laws_hold(w, why, false);
    }
    program_end(w);
    arena_free(room);
    return good;
}
