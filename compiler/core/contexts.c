/* Contexts that a program in Lily opens itself: what library/contexts.lil is made of.

   Each is a Program: a source, a machine, and its own types, names and table of functions. They stay until they are closed, or until the
   program that started them ends. What was read belongs to the Source, and there is one of it for all of them.

   A compiler that is asked something makes only what it has not made before. Two things start it afresh, from the source that is still
   there: a definition that is added, because it may change what older calls mean; and a mistake, because what was being made then is
   only half there. That is done when it is next needed, and nobody notices but for a few milliseconds. */
#include "compile.h"
#include "system.h"
#include <stdlib.h>
#include <string.h>

typedef struct Started {
    Program w;
    Source *source;
    const Target *machine;
    char **extra;
    int nextra, cextra;
    bool built;
    size_t size; /* of everything it had made when it was built */
} Started;
struct Contexts {
    Source **source;
    Started **at;
    int nsource, csource, n, cap;
};
enum { DEEPEST = 4, MOST = 10000, GROWN = 64 << 20, LEAST_STACK = 512 << 10 };
static PER_THREAD int deep; /* a compiler runs a program that starts a compiler that runs ... */

static void *more_room(void *old, size_t size) {
    void *p = realloc(old, size);
    if (!p) {
        if (ly_no_memory) ly_no_memory();
        fputs("lily: the computer has run out of memory, so I have to stop here\n", stderr);
        exit(2);
    }
    return p;
}
#define KEEP(items, count, cap, value)                                                                                 \
    do {                                                                                                               \
        if ((count) == (cap)) {                                                                                        \
            const int room_ = (cap) ? 2 * (cap) : 4;                                                                   \
            (items) = more_room((items), (size_t)room_ * sizeof *(items));                                             \
            (cap) = room_;                                                                                             \
        }                                                                                                              \
        (items)[(count)++] = (value);                                                                                  \
    } while (0)

static void tear_down(Started *c) {
    if (c->built) program_end(&c->w);
    c->built = false;
}
static void stop(Started *c) {
    if (!c) return;
    tear_down(c);
    source_leave(c->source);
    for (int i = 0; i < c->nextra; i++) free(c->extra[i]);
    free(c->extra);
    free(c);
}
void contexts_end(Core *m) {
    struct Contexts *all = m->contexts;
    if (!all) return;
    for (int i = 0; i < all->n; i++) stop(all->at[i]);
    for (int i = 0; i < all->nsource; i++) source_leave(all->source[i]);
    free(all->at);
    free(all->source);
    free(all);
    m->contexts = NULL;
}
static bool build(const Core *by, Started *c, Buf *why) {
    if (c->built && arena_size(c->w.root) > c->size + GROWN) tear_down(c); /* years of questions leave something behind */
    if (c->built) return true;
    Program *const w = &c->w;
    program_share(w, c->source, c->machine, by->runner);
    w->extra = (const char *const *)c->extra;
    w->nextra = c->nextra;
    w->core.host = by->host;
    w->ly.will_run = w->is_context = true;
    w->core.whole = c->nextra > 0; /* add(c, lines) says whether the lines are right, so they are looked at now */
    c->built = true;
    if (setjmp(w->ly.escape)) {
        ly_tell(&w->ly, why);
        tear_down(c);
        return false;
    }
    program_compile(w);
    if (!program_laws_hold(w, why, false)) {
        tear_down(c);
        return false;
    }
    c->size = arena_size(w->root);
    return true;
}
/* F: and what it printed. S: it stopped, and why */
static char run(Started *c, Buf *out, Buf *why) {
    Buf said = {0};
    const int failed = c->w.core.runner->run(&c->w.core, &said, why, 0);
    if (!failed) buf_add(out, said.data ? said.data : "", said.len);
    buf_free(&said);
    return failed ? 'S' : 'F';
}
static char ask(Started *c, const char *lines, bool show, Buf *out, Buf *why) {
    Program *const w = &c->w;
    if (setjmp(w->ly.escape)) {
        ly_tell(&w->ly, why);
        tear_down(c);
        return 'R';
    }
    Function *const f = program_more(w, lines, show), *const was = w->core.entry;
    w->core.entry = f;
    const char how = run(c, out, why);
    w->core.entry = was;
    int k = 0;
    for (int i = 0; i < w->core.nfn; i++) /* what it needed stays, and the lines themselves go */
        if (w->core.fn[i] != f) w->core.fn[k++] = w->core.fn[i];
    w->core.nfn = k;
    core_forget(f);
    if (how == 'F' && show && out->len && out->data[out->len - 1] == '\n') out->data[--out->len] = 0;
    return how;
}
static char add(const Core *by, Started *c, const char *lines, Buf *why) {
    char *mine = more_room(NULL, strlen(lines) + 1);
    strcpy(mine, lines);
    KEEP(c->extra, c->nextra, c->cextra, mine);
    tear_down(c);
    if (build(by, c, why)) return 'F';
    free(c->extra[--c->nextra]); /* and it is what it was before */
    return 'R';
}
static char answer(Core *by, const char *verb, const char *rest, const char *text, Buf *out, Buf *why) {
#define IS(k) !strcmp(verb, k)
    if (!by->contexts) {
        by->contexts = more_room(NULL, sizeof *by->contexts);
        *by->contexts = (struct Contexts){0};
    }
    struct Contexts *const all = by->contexts;
    if (IS("tree") || IS("words") || IS("parts")) return mirror_ask(by, IS("parts") ? "core" : verb, rest, text, out, why);
    if (IS("names")) {
        target_names(out);
        return 'F';
    }
    if (IS("read")) {
        if (all->nsource == MOST) {
            buf_fmt(why, "a program can read %d sources, and not more", MOST);
            return 'R';
        }
        Source *s = source_read(rest, text, strlen(text), why);
        if (!s) return 'R';
        KEEP(all->source, all->nsource, all->csource, s);
        buf_fmt(out, "%d", all->nsource - 1);
        return 'F';
    }
    char *after;
    const long id = strtol(rest, &after, 10);
    if (IS("start") || IS("leave")) {
        Source *s = after > rest && id >= 0 && id < all->nsource ? all->source[id] : NULL;
        if (IS("leave")) {
            if (s) source_leave(s);
            if (s) all->source[id] = NULL;
            return 'F';
        }
        if (!s) buf_fmt(why, "this source is closed");
        else if (all->n == MOST) buf_fmt(why, "a program can open %d contexts, and not more", MOST);
        if (why->len) return 'R';
        const Target *t = target_named(text, strlen(text), why);
        if (!t) return 'R';
        Started *c = more_room(NULL, sizeof *c);
        *c = (Started){.source = s, .machine = t};
        __atomic_fetch_add(&s->users, 1, __ATOMIC_RELAXED);
        if (!build(by, c, why)) {
            stop(c);
            return 'R';
        }
        KEEP(all->at, all->n, all->cap, c);
        buf_fmt(out, "%d", all->n - 1);
        return 'F';
    }
    Started *const c = after > rest && id >= 0 && id < all->n ? all->at[id] : NULL;
    if (IS("close")) {
        stop(c);
        if (c) all->at[id] = NULL;
        return 'F';
    }
    if (!c) {
        buf_fmt(why, "this context is closed");
        return 'R';
    }
    if (IS("add")) return add(by, c, text, why);
    if (!build(by, c, why)) return 'R';
    if (IS("run")) return run(c, out, why);
    if (IS("lines") || IS("value")) return ask(c, text, IS("value"), out, why);
    if (IS("core")) {
        core_show(&c->w.core, out);
        return 'F';
    }
    buf_fmt(why, "I don't know how to '%s'", verb);
    return 'R';
#undef IS
}
void contexts_ask(Core *by, const char *s, size_t n, Buf *to) { /* "ask 3", and the text from the next line on */
    Buf out = {0}, why = {0};
    const char *const line = memchr(s, '\n', n), *const gap = memchr(s, ' ', line ? (size_t)(line - s) : n);
    char how = 'R';
    const char *const end = sys_stack_end();
    Arena *const room = arena_new();
    if (!line || !gap) buf_fmt(&why, "nothing was asked");
    else if (memchr(s, 0, n)) buf_fmt(&why, "there is a zero byte in this text, so it is no program");
    else if (deep == DEEPEST || (end && (const char *)__builtin_frame_address(0) < end + LEAST_STACK))
        buf_fmt(&why, "contexts run programs that open contexts deeper than I can follow");
    else {
        deep++;
        how = answer(by, arena_text(room, s, (size_t)(gap - s)), arena_text(room, gap + 1, (size_t)(line - gap) - 1),
                     arena_text(room, line + 1, n - (size_t)(line + 1 - s)), &out, &why);
        deep--;
    }
    arena_free(room);
    to->len = 0; /* a program that ran just now may have asked something too, and its answer went here */
    buf_add(to, &how, 1);
    const Buf *is = how == 'F' ? &out : &why;
    buf_add(to, is->data ? is->data : "", is->len);
    buf_free(&out);
    buf_free(&why);
}
