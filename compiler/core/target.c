/* Reading a context. It is a module like others, and here only what the interface asks for is looked at (contexts/interface.lil). tests/targets.py compares the sizes with those of a C compiler for it. */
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
static const Script *shelved(const char *s, size_t n) {
    for (size_t i = 0; i < MOST_KNOWN; i++)
        if (!interface(&known[i]) && strlen(known[i].name) == n && !memcmp(known[i].name, s, n)) return &known[i];
    return NULL;
}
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
    const bool bare = !strcmp(sys_name(), "bare"), known_one = shelved(sys_name(), strlen(sys_name())) != NULL;
    buf_fmt(b, "use %s\nabout = \"this computer\"\nsystem = \"%s\"\ntype Pointer = u%d\ntype Long = i%d\nalignment = %d\nhighfirst = %s\n",
            bare ? "computer" : known_one ? sys_name() : "system", sys_name(), 8 * (int)sizeof(void *), 8 * (int)sizeof(long), ALIGNED(int64_t), HIGH);
}
static bool marked_public(const Node *marks) {
    for (int i = 0; i < marks->n; i++)
        if (!strcmp(marks->kid[i]->text, "public")) return true;
    return false;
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
static Unit *facts(Ly *ly, Target *t, const char *name, const char *file, const char *text, int deep) {
    for (int i = 0; i < t->nlayer; i++)
        if (!strcmp(t->layer[i]->file, file)) return t->layer[i]; /* two contexts can stand on the same one */
    Unit *const u = layer_of(name, file, text);
    ly->file = u->file;
    ly->src = u->src;
    ly->len = u->len;
    Node *const tree = ly_parse(ly, u->src, u->len), *const lines = tree->kid[0], *const rest = node_new(ly, N_LIST, 1, 1, 0);
    for (int i = 0; i < lines->n; i++) {
        Node *n = lines->kid[i];
        if (n->kind == N_USE) {
            for (int k = 0; k < n->kid[0]->n; k++) {
                const Node *m = n->kid[0]->kid[k];
                const char *s = m->kind == N_NAME ? m->kid[0]->text : "";
                const Script *other = shelved(s, strlen(s));
                const bool here = !strcmp(s, "here");
                if (deep == MOST_ALIKE) ly_fail(ly, m->line, m->col, "these contexts stand on each other in a circle");
                Unit *v = NULL;
                if (other || here) {
                    Buf mine = {0};
                    if (here) computer(&mine);
                    const char *whole = here ? arena_text(kept, mine.data, mine.len) : other->text;
                    buf_free(&mine);
                    v = facts(ly, t, s, here ? "here" : other->file, whole, deep + 1);
                    ly->file = u->file;
                    ly->src = u->src;
                    ly->len = u->len;
                } else v = (Unit *)library_unit(s);
                if (!v) ly_fail(ly, m->line, m->col, "I know no context or module of the library named '%s'", s);
                PUSH(kept, u->use, u->nuse, u->capuse, v);
            }
            continue;
        }
        const bool value = n->kind == N_ASSIGN && n->kid[2]->kind == N_NAME && !strcmp(n->kid[1]->text, "="),
                   told = n->kind == N_DECLARE && n->kid[4]->kind != N_NONE, type = n->kind == N_TYPE && n->kid[1]->kind == N_NAME;
        if (!value && !told && n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_CONCEPT && n->kind != N_CLAIM && n->kind != N_LIBRARY)
            ly_fail(ly, n->line, n->col, "a context is a module, so it only defines things. This line does something, and nobody would run it");
        const char *word = value ? n->kid[2]->kid[0]->text : told ? n->kid[1]->text : type ? n->kid[1]->kid[0]->text : NULL;
        const Node *v = value ? n->kid[3] : told ? n->kid[4] : type ? n->kid[3] : NULL, *line = word ? interface_line(word) : NULL;
        Fact f = {.name = word ? arena_text(kept, word, strlen(word)) : NULL};
        const bool plain = v && v->kind != N_NONE && plain_fact(t, v, &f);
        if (line && (!plain || (int)f.kind != fact_kind(line)))
            ly_fail(ly, n->line, n->col,
                    line->kind == N_TYPE ? "every context has to say what %s is, and it is a number with a width, as in type %s = i32"
                                         : "every context has to say what %s is, as a plain value: a %s%.0s",
                    word, line->kind == N_TYPE ? word : line->kid[2]->kid[0]->text, "");
        if (plain && (line || (!type && marked_public(n->kid[0])))) state(t, f);
        if (word && (!strcmp(word, "Int") || !strcmp(word, "Real"))) continue; /* these two are known everywhere, without `use` */
        node_add(ly, rest, n);
    }
    u->tree = node_new(ly, N_PROGRAM, 1, 1, 1, rest);
    u->level = t->nlayer + 1;
    PUSH(kept, t->layer, t->nlayer, t->caplayer, u);
    return u;
}
/* of: " 2 4 8 ", what the compiler can work with */
static long long said(Ly *ly, const Target *t, const char *name, const char *of) {
    const Fact *f = target_fact(t, name);
    char word[32];
    if (f->kind == FACT_TYPE) snprintf(word, sizeof word, " %s ", ly_type[f->number].name);
    else snprintf(word, sizeof word, " %lld ", f->number);
    if (of && !strstr(of, word)) ly_fail(ly, 0, 0, "%s can only be one of%s so far", name, of);
    return f->number;
}
static void complete(Ly *ly, Target *t) { /* everything that the interface asks for is there, here or in a context below */
    for (int i = 0; i < asked->n; i++) {
        const Node *n = asked->kid[i];
        const bool type = n->kind == N_TYPE;
        const char *name = type ? n->kid[1]->kid[0]->text : n->kid[1]->text;
        if (target_fact(t, name)) continue;
        Fact f = {.name = name};
        if (!type && n->kid[4]->kind != N_NONE && plain_fact(t, n->kid[4], &f)) state(t, f);
        else
            ly_fail(ly, 0, 0, "this is no context yet: it does not say what %s is. `use chip` or `use computer` has a good start, or say it yourself: %s%s = ...",
                    name, type ? "type " : "", name);
    }
}
static const Target *read_it(const char *name, const char *file, const char *text, Buf *why) {
    if (!kept) kept = arena_new();
    for (const Target *t = all; t; t = t->next)
        if (!strcmp(t->name, name) && !strcmp(t->text, text)) return t;
    Arena *const room = arena_new();
    Ly *const ly = arena_get(room, sizeof *ly);
    Context *const plain = arena_get(room, sizeof *plain), *const was = context_enter(plain);
    context_begin(plain, NULL);
    ly->arena = kept; /* the trees stay, and so do the names in them */
    Target *const t = arena_get(kept, sizeof *t);
    volatile bool good = false;
    if (setjmp(ly->escape)) {
        if (why) ly_tell(ly, why);
    } else {
        ly_know_words(ly);
        read_interface(ly);
        facts(ly, t, name, file, text, 0);
        complete(ly, t);
        t->name = arena_text(kept, name, strlen(name));
        t->text = arena_text(kept, text, strlen(text));
        t->about = target_fact(t, "about")->text;
        t->system = target_fact(t, "system")->text;
        t->whole = (int)said(ly, t, "Int", " i32 i64 ");
        t->real = (int)said(ly, t, "Real", " f32 f64 ");
        const long long p = said(ly, t, "Pointer", " u16 u32 u64 ");
        t->pointer = p == T_U16 ? 2 : p == T_U32 ? 4 : 8;
        t->longs = said(ly, t, "Long", " i32 i64 ") == T_I32 ? 4 : 8;
        t->align = (int)said(ly, t, "alignment", " 1 2 4 8 ");
        t->high_first = said(ly, t, "highfirst", NULL);
        t->memory = said(ly, t, "memory", NULL);
        t->constants = said(ly, t, "constants", NULL);
        t->growing = said(ly, t, "growing", NULL);
        state(t, (Fact){.name = "name", .kind = FACT_TEXT, .text = t->name});
        t->next = all;
        all = t;
        good = true;
    }
    context_enter(was);
    arena_free(ly->scratch);
    arena_free(room);
    return good ? t : NULL;
}
const Target *target_read(const char *name, const char *text, Buf *why) {
    one_at_a_time();
    const Target *t = read_it(name, name, text, why);
    next_one();
    return t;
}
const Target *target_here(void) {
    static const Target *here;
    const Target *t = __atomic_load_n(&here, __ATOMIC_ACQUIRE);
    if (t) return t;
    Buf b = {0};
    computer(&b);
    t = target_read("here", b.data, NULL);
    buf_free(&b);
    __atomic_store_n(&here, t, __ATOMIC_RELEASE);
    return t;
}
static const Target *from_file(const char *path, Buf *why) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        buf_fmt(why, "I can't open '%s', which should describe a context", path);
        return NULL;
    }
    Buf text = {0};
    char some[4096];
    for (size_t k; text.len <= MOST_LETTERS && (k = fread(some, 1, sizeof some, f)) > 0;) buf_add(&text, some, k);
    fclose(f);
    buf_add(&text, "", 1);
    const char *name = path + strlen(path);
    while (name > path && name[-1] != '/' && name[-1] != '\\') name--;
    Buf shown = {0};
    buf_add(&shown, name, strlen(name) - 4);
    buf_add(&shown, "", 1);
    const Target *t = NULL;
    if (text.len > MOST_LETTERS) buf_fmt(why, "'%s' is too long to be the description of a context", path);
    else {
        one_at_a_time();
        t = read_it(shown.data, path, text.data, why);
        next_one();
    }
    buf_free(&text);
    buf_free(&shown);
    return t;
}
const Target *target_named(const char *s, size_t n, Buf *why) {
    if (n == 4 && !memcmp(s, "here", 4)) return target_here();
    const Script *k = shelved(s, n);
    if (k) return target_read(k->name, k->text, why);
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
bool target_is_name(const char *name) {
    for (size_t i = 0; i < MOST_KNOWN; i++) {
        const char *a = known[i].name, *b = name;
        if (interface(&known[i])) continue;
        while (*a && (*a == *b || (*a == '-' && *b == '_'))) a++, b++;
        if (!*a && !*b) return true;
    }
    return false;
}
void target_names(Buf *b) { /* those that only say what others have in common have no `about` */
    for (size_t i = 0; i < MOST_KNOWN; i++) {
        const char *about = strstr(known[i].text, "about = \"");
        if (about && !interface(&known[i])) buf_fmt(b, "  %-12s %.*s\n", known[i].name, (int)strcspn(about + 9, "\""), about + 9);
    }
}
