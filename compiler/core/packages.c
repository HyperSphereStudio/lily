/* Packages. Code from others is used only if its exact bytes were approved, by SHA-256, in lily.lock.
   Loading a package runs nothing, asks nothing of the network, and gives it no powers. */
#include "packages.h"
#include "target.h"
#include "system.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* ---- SHA-256, FIPS 180-4 */
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
static uint32_t turn(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void mix(uint32_t *h, const unsigned char *p) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++)
        w[i] = w[i - 16] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
               (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
        uint32_t a = s[7] + (turn(s[4], 6) ^ turn(s[4], 11) ^ turn(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) +
                     K[i] + w[i],
                 b = (turn(s[0], 2) ^ turn(s[0], 13) ^ turn(s[0], 22)) +
                     ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof *s);
        s[4] += a;
        s[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
}
void sha256_text(const char *data, size_t n, char out[72]) { /* "sha256:" and 64 letters */
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const unsigned char *p = (const unsigned char *)data;
    size_t k = n;
    for (; k >= 64; k -= 64, p += 64) mix(h, p);
    unsigned char end[128] = {0};
    if (k) memcpy(end, p, k);
    end[k] = 0x80;
    size_t size = k < 56 ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (int i = 0; i < 8; i++) end[size - 1 - (size_t)i] = (unsigned char)(bits >> (8 * i));
    mix(h, end);
    if (size == 128) mix(h, end + 64);
    strcpy(out, "sha256:");
    for (int i = 0; i < 8; i++) snprintf(out + 7 + i * 8, 9, "%08x", (unsigned)h[i]);
}

/* ---- the lock file: Lily data, read but never run */
/* Files that a program in C carries inside itself (lily.h) come before the files of this computer. */
static struct Carried {
    const char *path, *text;
    size_t len;
    struct Carried *next;
} *carried;
static const char *bare_path(const char *p) {
    while (p[0] == '.' && p[1] == '/') p += 2;
    return p;
}
void pack_carry(const char *path, const char *text) {
    struct Carried *c = malloc(sizeof *c);
    if (!c) {
        fputs("lily: the computer has run out of memory, so I have to stop here\n", stderr);
        exit(1);
    }
    *c = (struct Carried){bare_path(path), text, strlen(text), carried};
    carried = c;
}
static char *fetch(Ly *ly, const char *path, size_t *len, const char **why) {
    Arena *a = ly->arena;
    *why = NULL;
    for (struct Carried *c = carried; c; c = c->next)
        if (!strcmp(c->path, bare_path(path))) {
            *len = c->len;
            return arena_text(a, c->text, c->len);
        }
    char *s = sys_slurp(a, path, len, why);
    bool again = false;
    for (struct Noted *k = ly->noted; k; k = k->next) again |= !strcmp(k->path, path);
    if (s && ly->files && !again) {
        struct Noted *k = arena_get(a, sizeof *k);
        *k = (struct Noted){ly->noted, arena_text(a, path, strlen(path))};
        ly->noted = k;
        buf_fmt(ly->files, "file %s\n%llu\n", bare_path(path), (unsigned long long)*len);
        buf_add(ly->files, s, *len);
        buf_fmt(ly->files, "\n");
    }
    return s;
}
static int folder_at(const char *path) {
    size_t n = strlen(path = bare_path(path));
    for (struct Carried *c = carried; c; c = c->next)
        if (!strncmp(c->path, path, n) && c->path[n] == '/') return 1;
    return sys_folder(path);
}
typedef struct Entry {
    struct Entry *next;
    const char *name, *version, *hash;
    bool allow[4];
} Entry;
enum { PRINT, TERMINAL, FILES, FOREIGN };
static const char
    *const powers[4] = {"print", "terminal", "files", "foreign"},
           *const meaning[4] = {
               "print", "write on the screen and hear what is typed", "read, write and delete your files",
               "call other libraries, and through them do anything at all: your files, the network, other programs"};
static int power(const char *s) {
    for (int i = 0; i < 4; i++)
        if (!strcmp(powers[i], s)) return i;
    return -1;
}
static int needed(const char *s) { /* what using a part of the library needs. Who can start programs can do anything */
    static const char *const as_foreign[] = {"os", "libc", "posix", "linux", "macos", "windows", "contexts", "compiler"};
    for (size_t i = 0; i < sizeof as_foreign / sizeof *as_foreign; i++)
        if (!strcmp(as_foreign[i], s)) return FOREIGN;
    return power(s);
}
typedef struct {
    Ly *ly;
    const char *folder;
    Unit **unit;
    int n, cap;
    Entry *lock;
    bool read;
} P;
static bool good_name(const char *s) { /* so no name can point elsewhere or look like another */
    if (!(*s >= 'a' && *s <= 'z')) return false;
    for (const char *c = s; *c; c++)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_')) return false;
    return strlen(s) <= 64;
}
static const char *plain(Arena *a, const Node *n) { /* "text" without anything special in it */
    if (n->kind != N_TEXT) return NULL;
    const char *s = n->kid[0]->text;
    size_t k = strlen(s);
    if (k < 2 || strpbrk(s, "\\{}")) return NULL;
    return arena_text(a, s + 1, k - 2);
}
typedef struct {
    const char *file, *src;
    size_t len;
} Where;
static Where stand(Ly *ly, const char *file, const char *src, size_t len) {
    Where w = {ly->file, ly->src, ly->len};
    ly->file = file;
    ly->src = src;
    ly->len = len;
    return w;
}
static void back(Ly *ly, Where w) {
    ly->file = w.file;
    ly->src = w.src;
    ly->len = w.len;
}
static void read_lock(P *p) {
    if (p->read) return;
    p->read = true;
    Ly *ly = p->ly;
    Arena *a = ly->arena;
    const char *path = arena_fmt(a, "%s/lily.lock", p->folder), *why;
    size_t len;
    char *s = fetch(ly, path, &len, &why);
    if (!s) {
        if (*why) ly_fail(ly, 0, 0, "I can't use lily.lock: %s", why);
        return;
    }
    Where w = stand(ly, path, s, len);
    Node *t = ly_parse(ly, s, len)->kid[0];
    if (!t->n) {
        back(ly, w);
        return;
    }
    const Node *l = t->kid[0];
    if (t->n != 1 || l->kind != N_ASSIGN || l->kid[2]->kind != N_NAME || strcmp(l->kid[2]->kid[0]->text, "locked") ||
        l->kid[3]->kind != N_ARRAY)
        ly_fail(ly, l->line, l->col, "a lock file holds only locked = [Exact(...), ...]");
    for (int i = 0; i < l->kid[3]->kid[0]->n; i++) {
        const Node *c = l->kid[3]->kid[0]->kid[i];
        Entry *e = arena_get(a, sizeof *e);
        if (c->kind != N_CALL || c->kid[0]->kind != N_NAME || strcmp(c->kid[0]->kid[0]->text, "Exact") ||
            c->kid[1]->n != 4)
            ly_fail(ly, c->line, c->col, "expected exactly Exact(name, version, source: \"sha256:...\", allow: [])");
        for (int k = 0; k < c->kid[1]->n; k++) {
            const Node *x = c->kid[1]->kid[k];
            const char *key = x->kind == N_NAMED ? x->kid[0]->text
                              : k == 0           ? "name"
                              : k == 1           ? "version"
                                                 : "",
                       *due[] = {"name", "version", "source", "allow"};
            if ((k < 2) == (x->kind == N_NAMED) || strcmp(key, due[k]))
                ly_fail(ly, x->line, x->col,
                        "a lock entry has exactly a name, a version, source: and allow:, once each and in that order");
            if (x->kind == N_NAMED) x = x->kid[1];
            if (!strcmp(key, "name")) e->name = plain(a, x);
            else if (!strcmp(key, "version")) e->version = plain(a, x);
            else if (!strcmp(key, "source")) e->hash = plain(a, x);
            else if (!strcmp(key, "allow") && x->kind == N_ARRAY)
                for (int j = 0; j < x->kid[0]->n; j++) {
                    const Node *y = x->kid[0]->kid[j];
                    int which = y->kind == N_NAME ? power(y->kid[0]->text) : -1;
                    if (which < 0)
                        ly_fail(ly, y->line, y->col,
                                "the only permissions there are so far are print, terminal, files and foreign");
                    e->allow[which] = true;
                }
            else ly_fail(ly, x->line, x->col, "allow: needs a list, as in [], [print] or [terminal, files]");
        }
        if (!e->name || !good_name(e->name) || !e->version || !e->hash || strlen(e->hash) != 71 ||
            strncmp(e->hash, "sha256:", 7) || strspn(e->hash + 7, "0123456789abcdef") != 64)
            ly_fail(ly, c->line, c->col,
                    "a package name goes here, then a version, and source: \"sha256:\" with 64 digits");
        for (Entry *o = p->lock; o; o = o->next)
            if (!strcmp(o->name, e->name)) ly_fail(ly, c->line, c->col, "'%s' is listed twice", e->name);
        e->next = p->lock;
        p->lock = e;
    }
    back(ly, w);
}
static Entry *locked(P *p, const char *name) {
    read_lock(p);
    for (Entry *e = p->lock; e; e = e->next)
        if (!strcmp(e->name, name)) return e;
    return NULL;
}

static void uses(P *, Unit *);
static char *package_source(P *p, const char *name, const char **path, size_t *len, const char **why) {
    Arena *a = p->ly->arena;
    const char *all = arena_fmt(a, "%s/packages", p->folder), *dir = arena_fmt(a, "%s/%s", all, name);
    *path = arena_fmt(a, "%s/%s.lil", dir, name);
    *why = "";
    int k = folder_at(all);
    if (!k) return NULL;
    if (k < 0) {
        *why = "the packages folder is a link to somewhere else";
        return NULL;
    }
    if (!(k = folder_at(dir))) return NULL;
    if (k < 0) {
        *why = "its folder is a link to somewhere else";
        return NULL;
    }
    return fetch(p->ly, *path, len, why);
}
/* The library that comes with the compiler. A file of yours or a package with the same name comes first. */
static const Script shelf[] = {
#include "library.inc"
};
static void uses(P *p, Unit *u);
static const Script *hers;
static size_t nhers; /* Lily's own programs: they may use each other, and nobody else may */
void pack_scripts(const Script *xs, size_t n) {
    hers = xs;
    nhers = n;
}
static const Script *on_shelf(const Script *xs, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++)
        if (!strcmp(xs[i].name, name)) return &xs[i];
    return NULL;
}
static Unit *loaded(P *p, const Node *at, const char *file);
/* ---- the library is the same for every program, so it is read once and stays. Nobody changes it afterwards, and it has names of its
   own, so programs in several threads can use it at the same time. Only reading goes one after the other. */
static Unit *ready[sizeof shelf / sizeof *shelf];
static char reading_library;
static Unit *read_shelf(Ly *ly, const Script *s) {
    Unit **const at = &ready[s - shelf];
    if (*at) return *at;
    Arena *a = ly->arena;
    Unit *u = arena_get(a, sizeof *u);
    u->name = s->name;
    u->file = ly->file = s->file;
    u->src = ly->src = s->text;
    if (!strcmp(s->name, "compiler")) {
        Buf b = {0};
        buf_fmt(&b, "%s", s->text);
        mirror_types(&b);
        u->src = ly->src = arena_text(a, b.data, b.len);
        buf_free(&b);
    }
    u->len = ly->len = strlen(u->src);
    u->print = u->std = true;
    u->base = !strcmp(s->name, "base");
    u->tree = ly_parse(ly, u->src, u->len);
    const Node *xs = u->tree->kid[0];
    for (int i = 0; i < xs->n; i++)
        for (int k = 0; xs->kid[i]->kind == N_USE && k < xs->kid[i]->kid[0]->n; k++) {
            const Node *n = xs->kid[i]->kid[0]->kid[k];
            const Script *other = on_shelf(shelf, sizeof shelf / sizeof *shelf, n->kid[0]->text);
            if (!other || other == s) ly_fail(ly, n->line, n->col, "the library has no '%s'", n->kid[0]->text);
            PUSH(a, u->use, u->nuse, u->capuse, read_shelf(ly, other));
        }
    __atomic_store_n(at, u, __ATOMIC_RELEASE);
    return u;
}
bool library_has(const char *name) { return on_shelf(shelf, sizeof shelf / sizeof *shelf, name) != NULL; }
const Script *library_part(const char *name, size_t i) {
    return name ? on_shelf(shelf, sizeof shelf / sizeof *shelf, name) : i < sizeof shelf / sizeof *shelf ? &shelf[i] : NULL;
}
const char *library_offering(const char *function) {
    const size_t n = strlen(function);
    for (size_t i = 0; i < sizeof shelf / sizeof *shelf; i++) {
        if (!strcmp(shelf[i].name, "base")) continue;
        for (const char *s = shelf[i].text; (s = strstr(s, "\npublic ")); s++) {
            const char *at = s + 8;
            if (!strncmp(at, "open ", 5)) at += 5;
            if (!strncmp(at, function, n) && at[n] == '(') return shelf[i].name;
        }
    }
    return NULL;
}
const Unit *library_unit(const char *name) {
    const Script *s = on_shelf(shelf, sizeof shelf / sizeof *shelf, name);
    if (!s) return NULL;
    Unit *u = __atomic_load_n(&ready[s - shelf], __ATOMIC_ACQUIRE);
    if (u) return u;
    while (__atomic_test_and_set(&reading_library, __ATOMIC_ACQUIRE)) {}
    static Ly *ly;
    void (*const asked)(void) = ly_no_memory; /* what is half read here would be half read for everybody, so without memory all ends */
    const size_t most = arena_most;
    ly_no_memory = NULL;
    arena_most = 0;
    if (!ly) {
        Arena *keep = arena_new();
        ly = arena_get(keep, sizeof *ly);
        ly->arena = keep;
        ly_know_words(ly);
    }
    if (setjmp(ly->escape)) {
        ly_report(ly, stderr);
        exit(2);
    }
    u = read_shelf(ly, s);
    ly_no_memory = asked;
    arena_most = most;
    __atomic_clear(&reading_library, __ATOMIC_RELEASE);
    return u;
}
static void take_library(P *p, const Unit *u) {
    for (int i = 0; i < p->n; i++)
        if (p->unit[i] == u) return;
    PUSH(p->ly->arena, p->unit, p->n, p->cap, (Unit *)u);
    for (int i = 0; i < u->nuse; i++) take_library(p, u->use[i]);
}
static Unit *library(P *p, const Node *at, const char *name) {
    Ly *ly = p->ly;
    Arena *a = ly->arena;
    const Unit *known = library_unit(name);
    if (known) {
        take_library(p, known);
        return (Unit *)known;
    }
    const Script *s = on_shelf(hers, nhers, name);
    if (!s) return NULL;
    Unit *u = loaded(p, at, s->file);
    if (u) return u;
    u = arena_get(a, sizeof *u);
    u->name = s->name;
    u->file = s->file;
    u->src = s->text;
    u->len = strlen(u->src);
    u->print = u->std = u->busy = true;
    PUSH(a, p->unit, p->n, p->cap, u);
    Where w = stand(ly, u->file, u->src, u->len);
    u->tree = ly_parse(ly, u->src, u->len);
    uses(p, u);
    back(ly, w);
    u->busy = false;
    return u;
}
/* One that is loaded already. Which file a name means is settled first, so the order of the `use` lines changes nothing. */
static Unit *loaded(P *p, const Node *at, const char *file) {
    for (int i = 0; i < p->n; i++) {
        if (strcmp(p->unit[i]->file, file)) continue;
        if (p->unit[i]->busy)
            ly_fail(p->ly, at->line, at->col,
                    "'%s' and this file use each other, so neither can come first; move what they share into a third",
                    p->unit[i]->name);
        return p->unit[i];
    }
    return NULL;
}
static Unit *load(P *p, const Unit *from, const Node *at, const char *name) {
    Ly *ly = p->ly;
    Arena *a = ly->arena;
    if (from->std || from->own)
        return library(p, at, name); /* Lily itself is made only of what came with it, whatever lies in this folder */
    const char *mine = arena_fmt(a, "%s/%s.lil", p->folder, name), *path, *why, *why2;
    size_t len = 0, len2 = 0;
    const char *slash = strrchr(p->unit[0]->file, '/'), *self = slash ? slash + 1 : p->unit[0]->file;
    bool myself = !strcmp(self, arena_fmt(a, "%s.lil", name)); /* linear.lil may use the library's linear */
    char *own = from->package || myself ? NULL : fetch(ly, mine, &len, &why);
    if (!own && !from->package && !myself && !(why && *why)) /* or in the short form */
        own = fetch(ly, mine = arena_fmt(a, "%s/%s.lils", p->folder, name), &len, &why);
    if (from->package || myself) why = NULL;
    char *theirs = package_source(p, name, &path, &len2, &why2);
    if (!own && why && *why) ly_fail(ly, at->line, at->col, "I can't use '%s.lil': %s", name, why);
    if (why2 && *why2) ly_fail(ly, at->line, at->col, "I can't use the package '%s': %s", name, why2);
    if (own && theirs)
        ly_fail(ly, at->line, at->col,
                "'%s' is both a file of yours and a package; rename one, so that nobody can mistake them", name);
    if (own && locked(p, name))
        ly_fail(ly, at->line, at->col,
                "lily.lock says '%s' is a package, but packages/%s is missing and a file of that name lies beside the "
                "program; neither is used",
                name, name);
    if (!own && !theirs && !locked(p, name)) {
        Unit *u = library(p, at, name);
        if (u) return u;
    }
    if (!theirs && from->package)
        ly_fail(
            ly, at->line, at->col,
            "I can't find a package '%s'; a package can use only other packages and the library, never your own files",
            name);
    if (!own && !theirs)
        ly_fail(ly, at->line, at->col,
                "I can't find '%s'; I looked for %s.lil beside this program, and for packages/%s/%s.lil", name, name,
                name, name);
    Unit *u = loaded(p, at, own ? mine : path);
    if (u) return u;
    u = arena_get(a, sizeof *u);
    u->name = arena_text(a, name, strlen(name));
    u->file = own ? mine : path;
    u->src = own ? own : theirs;
    u->len = own ? len : len2;
    u->package = !own;
    u->print = true;
    u->busy = true;
    if (theirs) {
        char h[72];
        sha256_text(theirs, len2, h);
        Entry *e = locked(p, name);
        if (!e)
            ly_fail(ly, at->line, at->col,
                    "'%s' is new here, so nothing in it runs until you have approved it. To see what it wants: %slily "
                    "look %s",
                    name, strcmp(p->folder, ".") ? arena_fmt(a, "cd %s, then ", p->folder) : "", name);
        if (strcmp(e->hash, h))
            ly_fail(ly, at->line, at->col,
                    "'%s' is not the code you approved, so I did not use it: its hash is now %.23s... and not %.23s... "
                    "If you did not change it, find out who did. To see it: lily look %s",
                    name, h, e->hash, name);
        u->terminal = e->allow[TERMINAL];
        u->print = e->allow[PRINT] || u->terminal;
        u->files = e->allow[FILES];
        u->foreign = e->allow[FOREIGN];
    }
    PUSH(a, p->unit, p->n, p->cap, u);
    Where w = stand(ly, u->file, u->src, u->len);
    u->tree = ly_parse(ly, u->src, u->len);
    uses(p, u);
    back(ly, w);
    u->busy = false;
    return u;
}
/* use gpu: the names of a context. Which context this program is for is not known yet, so here it is only a place to put it, until then.
   A file of yours or a module of the library goes first, if it has that name. */
static Unit *place_named(P *p, const Unit *u, const char *name) {
    Arena *a = p->ly->arena;
    size_t n;
    const char *why;
    if (u->std || !target_is_name(name) || library_unit(name) || locked(p, name)) return NULL;
    if (!u->package && sys_slurp(a, arena_fmt(a, "%s/%s.lil", p->folder, name), &n, &why)) return NULL;
    Unit *v = arena_get(a, sizeof *v);
    *v = (Unit){.name = arena_text(a, name, strlen(name)), .context = true};
    return v;
}
static void uses(P *p, Unit *u) {
    const Node *xs = u->tree->kid[0];
    Ly *ly = p->ly;
    for (int i = 0; i < xs->n; i++)
        if (xs->kid[i]->kind == N_USE)
            for (int k = 0; k < xs->kid[i]->kid[0]->n; k++) {
                const Node *n = xs->kid[i]->kid[0]->kid[k];
                if (xs->kid[i]->kid[1]->n) ly_fail(ly, xs->kid[i]->line, xs->kid[i]->col, "only a context gives a library to everyone in it; a file uses one for itself, so write this without 'public'");
                if (n->kind != N_NAME || !good_name(n->kid[0]->text))
                    ly_fail(ly, n->line, n->col, "a package name has only small letters a to z, digits and _");
                const char *name = n->kid[0]->text;
                if (!u->own && !u->std && on_shelf(hers, nhers, name))
                    ly_fail(ly, n->line, n->col, "%s is a part of Lily itself, and not for other programs", name);
                int w = needed(name);
                if (w > PRINT && (u->package || u->stranger) &&
                    !(w == TERMINAL ? u->terminal
                      : w == FILES  ? u->files
                                    : u->foreign))
                    ly_fail(ly, n->line, n->col,
                            "the package %s wants to %s, but was not approved for that; if that is wanted, approve it "
                            "again with --allow=%s",
                            *u->name ? u->name : "in this file", meaning[w], powers[w]);
                if (ly->depth++ > 100)
                    ly_fail(ly, n->line, n->col, "these packages use each other deeper than I can follow");
                Unit *v = place_named(p, u, name);
                if (!v) v = load(p, u, n, name);
                for (int j = 0; v->tree && j < v->tree->kid[0]->n && !v->std; j++) v->context |= v->tree->kid[0]->kid[j]->kind == N_CONTEXT;
                ly->depth--;
                for (int j = 0; j < u->nuse; j++)
                    if (u->use[j] == v) ly_fail(ly, n->line, n->col, "'%s' is used twice; once is enough", v->name);
                PUSH(ly->arena, u->use, u->nuse, u->capuse, v);
            }
}
/* The package that a file belongs to, whichever way its path is written, or NULL: everything below packages/NAME, if packages/NAME/NAME.lil
   is there. main: whether it is that very file, the only one that can be approved. */
static const char *package_of(Arena *a, const char *file, const char **project, bool *main) {
    const char *full = sys_full(a, file);
    for (char *c = (char *)full; c && *c; c++)
        if (*c == '\\') *c = '/';
    for (const char *at = full; at && (at = strstr(at, "/packages/")); at += 9) {
        const char *name = at + 10, *end = strchr(name, '/');
        if (!end) return NULL;
        name = arena_text(a, name, (size_t)(end - name));
        const char *own = arena_fmt(a, "%.*s/packages/%s/%s.lil", (int)(at - full), full, name, name);
        size_t n;
        const char *why;
        if (!sys_slurp(a, own, &n, &why) && !*why) continue;
        *main = !strcmp(full, own);
        *project = at == full ? "/" : arena_text(a, full, (size_t)(at - full));
        return name;
    }
    return NULL;
}
static const char *folder_of(Arena *a, const char *file) {
    const char *s = strrchr(file, '/');
    return !s ? "." : s == file ? "/" : arena_text(a, file, (size_t)(s - file));
}
Unit **units_load(Ly *ly, Node *program, int *count) {
    Arena *a = ly->arena;
    const char *project = NULL;
    bool main = false;
    const char *package = ly->own ? NULL : package_of(a, ly->file, &project, &main);
    P p = {.ly = ly,
           .folder =
               main ? project : folder_of(a, ly->file)}; /* a package is checked as part of the project around it */
    if (package && !main && ly->will_run)
        ly_fail(ly, 0, 0,
                "this file belongs to the package '%s', and only %s.lil of a package can be approved, so I did not run "
                "it. If you have read it and "
                "trust it, copy it out of packages first",
                package, package);
    Unit *u = arena_get(a, sizeof *u);
    u->name = "";
    u->file = ly->file;
    u->src = ly->src;
    u->len = ly->len;
    u->tree = program;
    u->print = u->root = true;
    u->own = ly->own;
    if (package &&
        !ly->own) { /* Naming the file of a package does not get around its approval: reading it is free, running it is not */
        char h[72];
        sha256_text(ly->src, ly->len, h);
        Entry *e = good_name(package) ? locked(&p, package) : NULL;
        bool same = e && !strcmp(e->hash, h);
        if (!same && ly->will_run)
            ly_fail(ly, 0, 0,
                    e ? "this is the package '%s', and not the code of it that you approved, so I did not run it. To "
                        "see it: lily look %s"
                      : "this is the package '%s', and nothing in it runs until you have approved it. To see what it "
                        "wants: lily look %s",
                    package, package);
        u->terminal = same && e->allow[TERMINAL];
        u->print = same && (e->allow[PRINT] || u->terminal);
        u->files = same && e->allow[FILES];
        u->foreign = same && e->allow[FOREIGN];
        u->stranger = true;
    }
    PUSH(a, p.unit, p.n, p.cap, u);
    ly->depth = 0;
    uses(&p, u);
    p.unit[p.n - 1]->busy = false;
    *count = p.n;
    return p.unit;
}

/* ---- lily look and lily trust */
static bool prints_as(const Node *n, const char *s) { return n->kind == N_NAME && !strcmp(n->kid[0]->text, s); }
static bool prints(const Node *n) {
    if (n->kind == N_NAME && (!strcmp(n->kid[0]->text, "print") || !strcmp(n->kid[0]->text, "writeout")))
        return true; /* any mention counts: print(x), x |> print, or handing it on */
    for (int i = 0; i < n->n; i++)
        if (prints(n->kid[i])) return true;
    return false;
}
static void
strange_letters(Buf *b) { /* two letters of different alphabets can look the same, so look says which it is */
    buf_add(b, "", 1);
    b->len--;
    for (const unsigned char *c = (const unsigned char *)b->data; *c; c++)
        if (*c >= 0x80) {
            uint32_t letter;
            int k = utf8_letter(c, strlen((const char *)c), &letter);
            unsigned u = k ? letter : *c;
            buf_fmt(b, "   (with the letter U+%04X)", u);
            return;
        }
}
static bool reaches_out(const Node *n) { /* library m: or foreign("m"), wherever it stands */
    if (n->kind == N_LIBRARY) return true;
    if ((n->kind == N_CALL || n->kind == N_EACH) && prints_as(n->kid[0], "foreign")) return true;
    for (int i = 0; i < n->n; i++)
        if (reaches_out(n->kid[i])) return true;
    return false;
}
static bool has_mark(const Node *m, const char *s) {
    for (int i = 0; i < m->n; i++)
        if (!strcmp(m->kid[i]->text, s)) return true;
    return false;
}
/* What a package can do through others that it uses: their powers were approved, and it may ask them to use these. */
typedef struct Through {
    struct Through *next;
    const char *name;
    bool can[4];
} Through;
static void through(P *p, const Node *tree, Through **found, int deep) {
    Arena *a = p->ly->arena;
    for (int i = 0; i < tree->n; i++)
        for (int k = 0; tree->kid[i]->kind == N_USE && k < tree->kid[i]->kid[0]->n; k++) {
            const Node *n = tree->kid[i]->kid[0]->kid[k];
            if (n->kind != N_NAME || !good_name(n->kid[0]->text)) continue;
            const char *name = n->kid[0]->text, *path, *why;
            bool again = false;
            for (Through *t = *found; t; t = t->next) again |= !strcmp(t->name, name);
            size_t len;
            char *s = again || deep > 50 ? NULL : package_source(p, name, &path, &len, &why);
            if (!s) continue;
            Through *t = arena_get(a, sizeof *t);
            *t = (Through){.next = *found, .name = name};
            *found = t;
            Entry *e = locked(p, name);
            for (int w = 0; e && w < 4; w++) t->can[w] = e->allow[w];
            Where was = stand(p->ly, path, s, len);
            const Node *inner = ly_parse(p->ly, s, len)->kid[0];
            through(p, inner, found, deep + 1);
            back(p->ly, was);
        }
}
int pack_look(Ly *ly, const char *name) {
    P p = {.ly = ly, .folder = "."};
    ly->file = "lily look";
    ly->src = "";
    const char *path, *why;
    size_t len;
    if (!good_name(name)) ly_fail(ly, 0, 0, "'%s' is not a package name", name);
    char *s = package_source(&p, name, &path, &len, &why);
    if (!s)
        ly_fail(ly, 0, 0, "packages/%s/%s.lil %s%s", name, name, *why ? "cannot be used: " : "does not exist here",
                why);
    char h[72];
    sha256_text(s, len, h);
    Entry *e = locked(&p, name);
    stand(ly, path, s, len);
    const Node *t = ly_parse(ly, s, len)->kid[0];
    const char *full = sys_full(ly->arena, path);
    int lines = 0;
    for (size_t i = 0; i < len; i++) lines += s[i] == '\n';
    bool ask[4] = {prints(t)};
    for (int i = 0; i < t->n; i++) {
        if (t->kid[i]->kind == N_USE)
            for (int k = 0; k < t->kid[i]->kid[0]->n; k++) {
                const Node *x = t->kid[i]->kid[0]->kid[k];
                const int w = x->kind == N_NAME ? needed(x->kid[0]->text) : -1;
                if (w > PRINT) ask[w] = true;
            }
        const Node *d = t->kid[i];
        ask[FOREIGN] |= reaches_out(d);
    }
    Buf wants = {0}, flag = {0};
    for (int w = 0; w < 4; w++)
        if (ask[w]) {
            buf_fmt(&wants, "%s%s", wants.len ? "\n             " : "", meaning[w]);
            buf_fmt(&flag, " --allow=%s", powers[w]);
        }
    if (!wants.len) buf_fmt(&wants, "do nothing but compute");
    buf_add(&wants, "", 1);
    buf_add(&flag, "", 1);
    printf("%s, %d lines, read but not run\n", full, lines);
    printf(!e                    ? "  approved:  no\n"
           : !strcmp(e->hash, h) ? "  approved:  yes, version %s\n"
                                 : "  approved:  NO. This is not the code approved as version %s\n",
           e ? e->version : "");
    printf("  wants to:  %s\n", wants.data);
    Through *others = NULL;
    through(&p, t, &others, 0);
    for (Through *o = others; o; o = o->next)
        for (int w = 1; w < 4; w++)
            if (o->can[w] && !ask[w]) {
                printf("  through %s: it can %s\n", o->name, meaning[w]);
                ask[w] = true;
            }
    if (!ask[FOREIGN])
        printf("  can never: %suse the network, run other programs, or call C\n",
               ask[FILES] ? "" : "read or write files, ");
    bool code = false;
    for (int i = 0; i < t->n; i++)
        if (t->kid[i]->kind == N_USE)
            for (int k = 0; k < t->kid[i]->kid[0]->n; k++)
                code |= t->kid[i]->kid[0]->kid[k]->kind == N_NAME &&
                        !strcmp(t->kid[i]->kid[0]->kid[k]->kid[0]->text, "code");
    if (code)
        printf("  gives code: it may hand you code, which goes into your program only where you write @. Names in it "
               "are its own, never yours\n");
    for (int i = 0; i < t->n; i++)
        if (t->kid[i]->kind == N_USE)
            for (int k = 0; k < t->kid[i]->kid[0]->n; k++) {
                Buf b = {0};
                node_show(&b, t->kid[i]->kid[0]->kid[k]);
                bool ours = false;
                for (size_t z = 0; z < sizeof shelf / sizeof *shelf; z++) ours |= !strcmp(shelf[z].name, b.data);
                ours &= !folder_at(arena_fmt(ly->arena, "packages/%s", b.data));
                printf("  uses:      the %s %s\n", ours ? "library's" : "package", b.data);
                buf_free(&b);
            }
    for (int i = 0; i < t->n; i++) {
        const Node *n = t->kid[i];
        if (n->kind == N_CLAIM) {
            Buf b = {0};
            node_show(&b, n->kid[1]);
            printf("  claims     %s\n", b.data);
            buf_free(&b);
            continue;
        }
        if (n->kind == N_ASSIGN && has_mark(n->kid[0], "public")) {
            Buf b = {0};
            node_show(&b, n->kid[2]);
            buf_fmt(&b, " = ");
            node_show(&b, n->kid[3]);
            strange_letters(&b);
            printf("  value      %s\n", b.data);
            buf_free(&b);
            continue;
        }
        if (n->kind != N_DEFINE && n->kind != N_TYPE && n->kind != N_CONCEPT) continue;
        bool open = has_mark(n->kid[0], "open"), more = has_mark(n->kid[0], "extend");
        if (!has_mark(n->kid[0], "public") && !open && !more) continue;
        Buf b = {0};
        node_show(&b, n->kid[1]);
        if (n->kind == N_DEFINE && n->kid[2]->kind != N_NONE) {
            buf_fmt(&b, " -> ");
            node_show(&b, n->kid[2]);
        }
        if (n->kind == N_DEFINE)
            for (int k = 0; k < n->kid[3]->n; k++) {
                buf_fmt(&b, k ? ", " : " where ");
                node_show(&b, n->kid[3]->kid[k]);
            }
        if (n->kind == N_TYPE && n->kid[3]->kind != N_NONE) {
            buf_fmt(&b, n->kid[3]->kind == N_BLOCK ? ": " : " = ");
            const Node *in = n->kid[3]->kind == N_BLOCK ? n->kid[3]->kid[0] : NULL;
            for (int k = 0; in && k < in->n; k++) {
                if (k) buf_fmt(&b, ", ");
                node_show(&b, in->kid[k]);
            }
            if (!in) node_show(&b, n->kid[3]);
        }
        strange_letters(&b);
        printf("  %s %s\n",
               n->kind == N_TYPE      ? "type      "
               : n->kind == N_CONCEPT ? "concept   "
               : more                 ? "extends   "
               : open                 ? "open      "
                                      : "function  ",
               b.data);
        buf_free(&b);
    }
    printf("\n  %s\n", h);
    if (!e || strcmp(e->hash, h))
        printf("\nTake your time and read it first. If you then want exactly this code:\n  lily trust %s %s%s\n", name,
               h, flag.data);
    buf_free(&wants);
    buf_free(&flag);
    return 0;
}
int pack_trust(Ly *ly, const char *name, const char *hash, const char *allow,
               const char *version) { /* allow: words with spaces */
    P p = {.ly = ly, .folder = "."};
    ly->file = "lily trust";
    ly->src = "";
    const char *path, *why;
    size_t len;
    if (!good_name(name)) ly_fail(ly, 0, 0, "'%s' is not a package name", name);
    if (!*version || strlen(version) > 64 ||
        strspn(version, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._+-") != strlen(version))
        ly_fail(ly, 0, 0, "a version has letters, digits and . _ + - in it, and at most 64 of them");
    char *s = package_source(&p, name, &path, &len, &why);
    if (!s)
        ly_fail(ly, 0, 0, "packages/%s/%s.lil %s%s", name, name, *why ? "cannot be used: " : "does not exist here",
                why);
    char h[72];
    sha256_text(s, len, h);
    if (strcmp(h, hash))
        ly_fail(ly, 0, 0, "I approved nothing: the code there has the hash %s, not the one you gave", h);
    Where w = stand(ly, path, s, len);
    ly_parse(ly, s, len);
    back(ly, w);
    Entry *old = locked(&p, name), *e = old;
    if (!e) {
        e = arena_get(ly->arena, sizeof *e);
        e->name = name;
        e->next = p.lock;
        p.lock = e;
    }
    bool changed = old && strcmp(old->hash, h);
    e->hash = h;
    for (int q = 0; q < 4; q++) e->allow[q] = strstr(allow, powers[q]) != NULL;
    e->version = version;
    Buf b = {0};
    buf_fmt(
        &b,
        "# Code from others that this project approved. Written by lily trust; the hash is what counts.\nlocked = [\n");
    for (Entry *x = p.lock; x; x = x->next) {
        buf_fmt(&b, "    Exact(\"%s\", \"%s\", source: \"%s\", allow: [", x->name, x->version, x->hash);
        bool any = false;
        for (int q = 0; q < 4; q++)
            if (x->allow[q]) {
                buf_fmt(&b, "%s%s", any ? ", " : "", powers[q]);
                any = true;
            }
        buf_fmt(&b, "])%s\n", x->next ? "," : "");
    }
    buf_fmt(&b, "]\n");
    char tmp[4096];
    FILE *f = sys_temp(tmp, sizeof tmp, ".");
    bool ok = f && fwrite(b.data, 1, b.len, f) == b.len;
    if (f) ok &= sys_finish(f);
    buf_free(&b);
    if (!ok || !sys_replace(tmp, "lily.lock")) {
        if (f) sys_remove(tmp);
        ly_fail(ly, 0, 0, "I can't write lily.lock: %s", strerror(errno));
    }
    printf("%s %s: this exact code may now compute", changed ? "replaced" : "approved", name);
    bool more = false;
    for (int q = 0; q < 4; q++)
        if (e->allow[q]) {
            printf(", and %s", meaning[q]);
            more = true;
        }
    printf(more ? "\n" : ", and nothing else\n");
    return 0;
}
