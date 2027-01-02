/* Reading a context. Its lines are those of a module, and here only what the interface asks for is looked at (contexts/interface.lil). tests/targets.py compares the sizes with those of a C compiler for it. */
#include "target.h"
#include "ir.h"
#include "packages.h"
#include "system.h"
#include <stdlib.h>

static const Script known[] = {
#include "contexts.inc"
};
enum { MOST_KNOWN = sizeof known / sizeof *known, MOST_LETTERS = 64 << 10, MOST_ALIKE = 8 };

/* What was read stays, because programs for it may live long. Compilers in several threads may ask at once, so one after the other. */
static const Target *all;
static Arena *kept;
static char busy;
static void one_at_a_time(void) {
    while (__atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) {}
}
static void next_one(void) { __atomic_clear(&busy, __ATOMIC_RELEASE); }

const Fact *target_fact(const Target *t, const char *name) {
    for (int i = 0; i < t->nfact; i++)
        if (is_same(t->fact[i].name, name)) return &t->fact[i];
    return NULL;
}
static void state(Target *t, Fact f) { /* a later word counts more than an earlier one, so a machine can differ from the one it is like */
    for (int i = 0; i < t->nfact; i++)
        if (is_same(t->fact[i].name, f.name)) {
            t->fact[i] = f;
            return;
        }
    PUSH(kept, t->fact, t->nfact, t->capfact, f);
}
static bool interface(const Script *s) { return !strcmp(s->name, "interface"); }
static void computer(Buf *b) { /* this one, as its file would say it */
#define ALIGNED(t)                                                                                                     \
    (int)offsetof(                                                                                                     \
        struct {                                                                                                       \
            char c;                                                                                                    \
            t x;                                                                                                       \
        },                                                                                                             \
        x)
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define HIGH "true"
#else
#define HIGH "false"
#endif
    const bool bare = !strcmp(sys_name(), "bare"), known_one = target_is_name(sys_name());
    buf_fmt(b, "context here on %s:\n", bare ? "digital" : known_one ? sys_name() : "system");
    if (!known_one) buf_fmt(b, "    system = \"%s\"\n", sys_name());
    if (bare) buf_fmt(b, "    type Int = i64\n    type Real = f64\n    open type Pointer = u64\n    open type Clong = i64\n");
    buf_fmt(b, "    about = \"this computer\"\n    extend type Pointer = u%d\n    extend type Clong = i%d\n    extend alignment = %d\n    extend highfirst = %s\n",
            8 * (int)sizeof(void *), 8 * (int)sizeof(long), ALIGNED(int64_t), HIGH);
}
static bool has_mark(const Node *marks, const char *s) {
    for (int i = 0; i < marks->n; i++)
        if (!strcmp(marks->kid[i]->text, s)) return true;
    return false;
}
/* Which context said a name first, and may others change it? The same rule as for functions: only what is open. */
typedef struct Said {
    struct Said *next;
    const char *name;
    const Unit *by;
    bool open;
} Said;
static bool same_name(const char *in_code, const char *s) { /* linux-x64 is linux_x64 where a name is needed */
    while (*s && (*in_code == *s || (*in_code == '_' && *s == '-'))) in_code++, s++;
    return !*in_code && !*s;
}
static const Node *block_of(const Node *tree, const char *name) { /* context gpu on chip: ... */
    const Node *lines = tree->kid[0];
    for (int i = 0; i < lines->n; i++)
        if (lines->kid[i]->kind == N_CONTEXT && same_name(lines->kid[i]->kid[0]->text, name)) return lines->kid[i];
    return NULL;
}
static const Node *asked; /* the lines of the interface */
static const Node *interface_line(const char *name) {
    for (int i = 0; i < asked->n; i++) {
        const Node *n = asked->kid[i];
        if (!strcmp(n->kind == N_TYPE ? n->kid[1]->kid[0]->text : n->kid[1]->text, name)) return n;
    }
    return NULL;
}
static void read_interface(Ly *ly) {
    for (size_t i = 0; i < MOST_KNOWN && !asked; i++) {
        if (!interface(&known[i])) continue;
        ly->file = known[i].file;
        ly->src = known[i].text;
        ly->len = strlen(ly->src);
        asked = ly_parse(ly, ly->src, ly->len)->kid[0]->kid[0]->kid[3]->kid[0]; /* concept Context: and its block */
    }
}
/* A plain value, or a type with a name of its own. false if it has to be worked out, as everywhere else */
static bool plain_fact(const Target *t, const Node *v, Fact *f) {
    const char *s = v->n ? v->kid[0]->text : NULL;
    if (v->kind == N_NUM && strspn(s, "0123456789") == strlen(s) && strlen(s) < 19) {
        f->kind = FACT_NUMBER;
        f->number = atoll(s);
    } else if (v->kind == N_TEXT && !strpbrk(s, "{\\")) {
        f->kind = FACT_TEXT;
        f->text = arena_text(kept, s + 1, strlen(s) - 2);
    } else if (v->kind == N_NAME && (!strcmp(s, "true") || !strcmp(s, "false"))) {
        f->kind = FACT_YESNO;
        f->number = *s == 't';
    } else if (v->kind == N_NAME) { /* i32, or one that the interface has, such as Int */
        const Fact *before = target_fact(t, s);
        f->kind = FACT_TYPE;
        f->number = -1;
        for (int k = 0; k <= T_BOOL; k++)
            if (!strcmp(ly_type[k].name, s)) f->number = k;
        if (before && before->kind == FACT_TYPE) f->number = before->number;
        return f->number >= 0;
    } else return false;
    return true;
}
static int fact_kind(const Node *line) { /* what the interface wants there */
    if (line->kind == N_TYPE) return FACT_TYPE;
    const char *s = line->kid[2]->kid[0]->text;
    return !strcmp(s, "Text") ? FACT_TEXT : !strcmp(s, "Bool") ? FACT_YESNO : FACT_NUMBER;
}
static Unit *layer_of(const char *name, const char *file, const char *text) { /* a context as a file of a program */
    Unit *u = arena_get(kept, sizeof *u);
    char *mine = arena_text(kept, name, strlen(name));
    for (char *c = mine; *c; c++)
        if (*c == '-') *c = '_'; /* linux-x64 is linux_x64 where a name is needed */
    *u = (Unit){.name = mine, .file = arena_text(kept, file, strlen(file)), .print = true, .context = true};
    u->len = strlen(text);
    u->src = arena_text(kept, text, u->len);
    return u;
}
/* Where a context finds the one it stands on: in the same file, in a file beside it, or among those that Lily brings along. */
typedef struct {
    const char *name, *file, *text;
    bool mine; /* read from a disk, so it may stand on others that are there */
} Found;
static char *slurp(const char *path) { /* NULL if it is not there; longer than MOST_LETTERS is for the caller to complain about */
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    Buf text = {0};
    char some[4096];
    for (size_t k; text.len <= MOST_LETTERS && (k = fread(some, 1, sizeof some, f)) > 0;) buf_add(&text, some, k);
    fclose(f);
    buf_add(&text, "", 1);
    char *s = arena_text(kept, text.data, text.len - 1);
    buf_free(&text);
    return s;
}
static bool find_below(const Unit *u, bool mine, const char *s, Found *out) {
    *out = (Found){.name = s};
    if (!strcmp(s, "here")) {
        Buf b = {0};
        computer(&b);
        *out = (Found){"here", "here", arena_text(kept, b.data, b.len), false};
        buf_free(&b);
        return true;
    }
    if (mine) {
        const char *slash = NULL;
        for (const char *c = u->file; *c; c++)
            if (*c == '/' || *c == '\\') slash = c;
        const char *path = slash ? arena_fmt(kept, "%.*s/%s.lil", (int)(slash - u->file), u->file, s) : arena_fmt(kept, "%s.lil", s);
        const char *text = strcmp(path, u->file) ? slurp(path) : NULL;
        if (text) {
            *out = (Found){s, path, text, true};
            return true;
        }
    }
    for (size_t i = 0; i < MOST_KNOWN; i++)
        if (!interface(&known[i]) && same_name(s, known[i].name)) {
            *out = (Found){known[i].name, known[i].file, known[i].text, false};
            return true;
        }
    return false;
}
static void back_to(Ly *ly, const Unit *u) {
    ly->file = u->file;
    ly->src = u->src;
    ly->len = u->len;
}
static Node *shared_marks(Ly *ly, const Node *n, bool yes) {
    return yes ? node_new(ly, N_LIST, n->line, n->col, 1, node_str(ly, "public", n->line, n->col)) : node_new(ly, N_LIST, n->line, n->col, 0);
}
static Unit *facts(Ly *ly, Target *t, Said **all_said, const Found *at, int deep) {
    Unit *const u = layer_of(at->name, at->file, at->text);
    for (int i = 0; i < t->nlayer; i++)
        if (!strcmp(t->layer[i]->file, u->file) && !strcmp(t->layer[i]->name, u->name)) return t->layer[i]; /* two contexts can stand on the same one */
    back_to(ly, u);
    Node *const tree = ly_parse(ly, u->src, u->len), *const rest = node_new(ly, N_LIST, 1, 1, 0);
    const Node *const self = block_of(tree, at->name);
    if (!self)
        ly_fail(ly, 0, 0, "%s does not say what the context %s is. It has to begin like this: context %s on chip: ...", u->file, u->name, u->name);
    for (int i = 0; i < self->kid[1]->n; i++) { /* on chip */
        const Node *m = self->kid[1]->kid[i];
        const char *s = m->kid[0]->text;
        Found below;
        Unit *v = NULL;
        if (deep == MOST_ALIKE) ly_fail(ly, m->line, m->col, "these contexts stand on each other in a circle");
        if (strcmp(s, u->name) && block_of(tree, s)) below = (Found){s, at->file, at->text, at->mine};
        else if (!find_below(u, at->mine, s, &below))
            ly_fail(ly, m->line, m->col, "I know no context named '%s', and there is no %s.lil beside this file", s, s);
        v = facts(ly, t, all_said, &below, deep + 1);
        back_to(ly, u);
        PUSH(kept, u->use, u->nuse, u->capuse, v);
    }
    const int before_these = t->nloaded;
    bool works = false; /* does it define things, which need the libraries it names? One that only says what there is reads none of them */
    const Node *const lines = self->kid[2]->kind == N_BLOCK ? self->kid[2]->kid[0] : self->kid[1];
    for (int i = self->kid[2]->kind == N_BLOCK ? 0 : lines->n; i < lines->n; i++) {
        Node *n = lines->kid[i];
        if (n->kind == N_USE) {
            for (int k = 0; k < n->kid[0]->n; k++) {
                const Node *m = n->kid[0]->kid[k];
                const char *s = m->kind == N_NAME ? m->kid[0]->text : "";
                Found other;
                if (*s && !library_has(s) && find_below(u, false, s, &other))
                    ly_fail(ly, m->line, m->col, "%s is a context, and a context stands on another one; say so where it begins: context %s on %s: ...", s, u->name, s);
                if (!library_has(s)) ly_fail(ly, m->line, m->col, "I know no library named '%s'. So far a context can load only those that came with Lily", s);
                if (!strcmp(s, "base") && !n->kid[1]->n) ly_fail(ly, m->line, m->col, "base is what the signs of the language are made with, so it is for everyone: public use base");
                PUSH(kept, t->loaded, t->nloaded, t->caploaded, ((struct Loaded){arena_text(kept, s, strlen(s)), n->kid[1]->n > 0}));
            }
            continue;
        }
        const bool value = n->kind == N_ASSIGN && n->kid[2]->kind == N_NAME && !strcmp(n->kid[1]->text, "="),
                   told = n->kind == N_DECLARE && n->kid[4]->kind != N_NONE, type = n->kind == N_TYPE && n->kid[1]->kind == N_NAME;
        if (!value && !told && n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_CONCEPT && n->kind != N_CLAIM && n->kind != N_LIBRARY)
            ly_fail(ly, n->line, n->col, "a context only defines things, as a module does. This line does something, and nobody would run it");
        const char *word = value ? n->kid[2]->kid[0]->text : told ? n->kid[1]->text : type ? n->kid[1]->kid[0]->text : NULL;
        const Node *v = value ? n->kid[3] : told ? n->kid[4] : type ? n->kid[3] : NULL, *line = word ? interface_line(word) : NULL;
        const bool extend = word && has_mark(n->kid[0], "extend"), open = word && (has_mark(n->kid[0], "open") || extend), seen = line || open || (word && has_mark(n->kid[0], "public"));
        if (word && strcmp(word, "about")) { /* about: each speaks for itself only */
            const Said *before = *all_said;
            while (before && strcmp(before->name, word)) before = before->next;
            const char *kind = type ? "type " : "";
            if (before && !extend && (line || seen))
                ly_fail(ly, n->line, n->col,
                        before->open ? "%s says already what %s is, and lets others change it. To do that, write: extend %s%s = ..."
                                     : "%s says already what %s is, and for good: the line there does not say 'open'",
                        before->by->name, word, kind, word);
            if (extend && !before)
                ly_fail(ly, n->line, n->col, "'extend' changes what a context below says, and none says what %s is. Without 'extend', this line is the first to say it", word);
            if (extend && !before->open)
                ly_fail(ly, n->line, n->col, "%s says what %s is, and for good: the line there does not say 'open'", before->by->name, word);
            if (seen) {
                Said *one = arena_get(kept, sizeof *one);
                *one = (Said){*all_said, arena_text(kept, word, strlen(word)), u, open};
                *all_said = one;
            }
        }
        Fact f = {.name = word ? arena_text(kept, word, strlen(word)) : NULL};
        const bool plain = v && v->kind != N_NONE && plain_fact(t, v, &f);
        if (line && (!plain || (int)f.kind != fact_kind(line)))
            ly_fail(ly, n->line, n->col,
                    line->kind == N_TYPE ? "%s is a number with a width, as in type %s = i32" : "for a context, %s is a plain value: a %s",
                    word, line->kind == N_TYPE ? word : line->kid[2]->kid[0]->text);
        if (plain && (line || (!type && seen))) state(t, f);
        if (word && (!strcmp(word, "Int") || !strcmp(word, "Real"))) continue; /* these two are known everywhere, without `use` */
        works |= !line && !plain;
        if (word && !line) n->kid[0] = shared_marks(ly, n, seen);
        else if (word) n->kid[0] = shared_marks(ly, n, has_mark(n->kid[0], "public"));
        node_add(ly, rest, n);
    }
    for (int i = before_these; i < t->nloaded && works; i++)
        if (strcmp(t->loaded[i].name, "base")) PUSH(kept, u->use, u->nuse, u->capuse, (Unit *)library_unit(t->loaded[i].name));
    u->tree = node_new(ly, N_PROGRAM, 1, 1, 1, rest);
    u->level = t->nlayer + 1;
    PUSH(kept, t->layer, t->nlayer, t->caplayer, u);
    return u;
}
/* of: " 2 4 8 ", what the compiler can work with */
static long long said(Ly *ly, const Target *t, const char *name, const char *of) {
    const Fact *f = target_fact(t, name);
    if (!f) return -1; /* whoever needs it will say so: see target_lacks */
    char word[32];
    if (f->kind == FACT_TYPE) snprintf(word, sizeof word, " %s ", ly_type[f->number].name);
    else snprintf(word, sizeof word, " %lld ", f->number);
    if (of && !strstr(of, word)) ly_fail(ly, 0, 0, "%s can only be one of%s so far", name, of);
    return f->number;
}
/* Nothing has to be complete before somebody needs it. What the interface gives a value is said here. Only the two kinds of number that
   every line of a program is made of are needed as soon as something is to run. */
static void fill_up(Ly *ly, Target *t) {
    for (int i = 0; i < asked->n; i++) {
        const Node *n = asked->kid[i];
        const bool type = n->kind == N_TYPE;
        const char *name = type ? n->kid[1]->kid[0]->text : n->kid[1]->text;
        if (target_fact(t, name)) continue;
        Fact f = {.name = name};
        if (!type && n->kid[4]->kind != N_NONE && plain_fact(t, n->kid[4], &f)) state(t, f);
        else if (!strcmp(name, "Int") || !strcmp(name, "Real"))
            ly_fail(ly, 0, 0, "nothing can run here yet, because no line says what %s is. To stand on a context that says it is a good start, as in context mine on chip: ... "
                    "Or say it: type %s = ...", name, name);
    }
}
const char *target_lacks(const Target *t, const char *name) {
    if (target_fact(t, name)) return NULL;
    const Node *n = interface_line(name);
    return !n ? NULL : n->kind == N_TYPE ? "type " : "";
}
static bool as_before(const Target *a, const Target *b) {
    bool same = a->nlayer == b->nlayer;
    for (int i = 0; same && i < a->nlayer; i++) same = !strcmp(a->layer[i]->file, b->layer[i]->file) && !strcmp(a->layer[i]->src, b->layer[i]->src);
    return same;
}
static const Target *read_it(const char *name, const char *file, const char *text, bool mine, Buf *why) {
    if (!kept) kept = arena_new();
    for (const Target *t = all; t; t = t->next)
        if (!strcmp(t->name, name) && !strcmp(t->text, text) && !strcmp(t->file, file) && !mine) return t;
    Arena *const room = arena_new();
    Ly *const ly = arena_get(room, sizeof *ly);
    Context *const plain = arena_get(room, sizeof *plain), *const was = context_enter(plain);
    context_begin(plain, NULL);
    ly->arena = kept; /* the trees stay, and so do the names in them */
    Target *const t = arena_get(kept, sizeof *t);
    volatile bool good = false;
    const Target *volatile same = NULL;
    if (setjmp(ly->escape)) {
        if (why) ly_tell(ly, why);
    } else {
        ly_know_words(ly);
        read_interface(ly);
        Said *said_so = NULL;
        facts(ly, t, &said_so, &(Found){name, file, text, mine}, 0);
        fill_up(ly, t);
        for (const Target *o = all; o && !same; o = o->next) /* read before, and nothing it stands on has changed on the disk since */
            if (!strcmp(o->name, name) && as_before(o, t)) same = o;
        t->name = arena_text(kept, name, strlen(name));
        t->text = arena_text(kept, text, strlen(text));
        t->file = arena_text(kept, file, strlen(file));
        t->about = target_fact(t, "about")->text;
        t->system = target_fact(t, "system") ? target_fact(t, "system")->text : "bare";
        t->whole = (int)said(ly, t, "Int", " i32 i64 ");
        t->real = (int)said(ly, t, "Real", " f32 f64 ");
        const long long p = said(ly, t, "Pointer", " u16 u32 u64 ");
        t->pointer = p == T_U16 ? 2 : p == T_U32 ? 4 : 8;
        t->longs = said(ly, t, "Clong", " i32 i64 ") == T_I32 ? 4 : 8;
        t->align = (int)said(ly, t, "alignment", " 1 2 4 8 ");
        if (t->align < 0) t->align = 8;
        t->high_first = said(ly, t, "highfirst", NULL) == 1;
        t->memory = said(ly, t, "memory", NULL);
        t->constants = said(ly, t, "constants", NULL);
        t->growing = said(ly, t, "growing", NULL);
        t->promotion = said(ly, t, "promotion", NULL);
        state(t, (Fact){.name = "name", .kind = FACT_TEXT, .text = t->name});
        if (!same) {
            t->next = all;
            all = t;
        }
        good = true;
    }
    context_enter(was);
    arena_free(ly->scratch);
    arena_free(room);
    return good ? same ? same : t : NULL;
}
const Target *target_read(const char *name, const char *file, const char *text, Buf *why) {
    one_at_a_time();
    const Target *t = read_it(name, file, text, true, why);
    next_one();
    return t;
}
const Target *target_here(void) {
    static const Target *here;
    const Target *t = __atomic_load_n(&here, __ATOMIC_ACQUIRE);
    if (t) return t;
    Buf b = {0};
    computer(&b);
    Buf why = {0};
    t = target_read("here", "here", b.data, &why);
    buf_free(&b);
    if (!t) { /* only if one that came with Lily is broken */
        fputs(why.data, stderr);
        exit(2);
    }
    __atomic_store_n(&here, t, __ATOMIC_RELEASE);
    return t;
}
static const Target *from_file(const char *path, Buf *why) {
    const char *name = path + strlen(path), *t_name;
    while (name > path && name[-1] != '/' && name[-1] != '\\') name--;
    const Target *t = NULL;
    one_at_a_time();
    if (!kept) kept = arena_new();
    const char *text = slurp(path);
    t_name = arena_text(kept, name, strlen(name) - 4);
    if (!text) buf_fmt(why, "I can't open '%s', which should describe a context", path);
    else if (strlen(text) >= MOST_LETTERS) buf_fmt(why, "'%s' is too long to be the description of a context", path);
    else t = read_it(t_name, path, text, true, why);
    next_one();
    return t;
}
const Target *target_named(const char *s, size_t n, Buf *why) {
    if (n == 4 && !memcmp(s, "here", 4)) return target_here();
    if (n > 8 && !memcmp(s, "context ", 8)) { /* no name but the thing itself, made by whoever asks: context board on chip: ... */
        one_at_a_time();
        if (!kept) kept = arena_new();
        const char *const text = arena_text(kept, s, n), *const name = arena_text(kept, text + 8, strspn(text + 8, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"));
        const Target *t = read_it(name, name, text, true, why);
        next_one();
        return t;
    }
    for (size_t i = 0; i < MOST_KNOWN; i++)
        if (!interface(&known[i]) && strlen(known[i].name) == n && !memcmp(known[i].name, s, n)) {
            one_at_a_time();
            const Target *t = read_it(known[i].name, known[i].file, known[i].text, false, why);
            next_one();
            return t;
        }
    if (n > 4 && !memcmp(s + n - 4, ".lil", 4)) {
        Buf path = {0};
        buf_add(&path, s, n);
        buf_add(&path, "", 1);
        const Target *t = from_file(path.data, why);
        buf_free(&path);
        return t;
    }
    buf_fmt(why, "I don't know a context named '%.*s'. A file such as mychip.lil can be one, and these are the ones I know:\n", (int)n, s);
    target_names(why);
    return NULL;
}
const Unit *target_layer(const Target *t, const char *name) {
    for (int i = 0; i < t->nlayer; i++)
        if (is_same(t->layer[i]->name, name)) return t->layer[i];
    return NULL;
}
static bool loads(const Target *t, const char *library) {
    for (int i = 0; i < t->nloaded; i++)
        if (!strcmp(t->loaded[i].name, library)) return true;
    return false;
}
const char *target_without(const Target *t, const Unit *u) {
    if (!library_has(u->name)) return NULL; /* a part of Lily's own commands */
    if (!loads(t, u->name)) return u->name;
    for (int i = 0; i < u->nuse; i++) {
        const char *s = target_without(t, u->use[i]);
        if (s) return s;
    }
    return NULL;
}
bool target_everyone(const Target *t, const char *library) {
    for (int i = 0; i < t->nloaded; i++)
        if (t->loaded[i].everyone && !strcmp(t->loaded[i].name, library)) return true;
    return false;
}
void target_having(Buf *b, const char *library) {
    const Target *has[MOST_KNOWN];
    int n = 0;
    for (size_t i = 0; i < MOST_KNOWN; i++) {
        if (interface(&known[i]) || !strstr(known[i].text, "about = \"")) continue; /* one that is only for others to stand on */
        const Target *t = target_named(known[i].name, strlen(known[i].name), NULL);
        if (t && loads(t, library)) has[n++] = t;
    }
    for (int i = 0; i < n; i++) buf_fmt(b, "%s%s", i ? i + 1 == n ? " and " : ", " : "", has[i]->name);
}
bool target_is_name(const char *name) {
    for (size_t i = 0; i < MOST_KNOWN; i++)
        if (!interface(&known[i]) && same_name(name, known[i].name)) return true;
    return false;
}
void target_names(Buf *b) { /* those that only say what others have in common have no `about` */
    for (size_t i = 0; i < MOST_KNOWN; i++) {
        const char *about = strstr(known[i].text, "about = \"");
        if (about && !interface(&known[i])) buf_fmt(b, "  %-12s %.*s\n", known[i].name, (int)strcspn(about + 9, "\""), about + 9);
    }
}
