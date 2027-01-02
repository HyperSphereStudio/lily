/* lily.h: a program in C that runs programs in Lily. */
#include "inside.h"
#include <stdlib.h>
#include <string.h>

struct Lily {
    Program w;
    Buf source, file, why;
    Arena *last;
    int calls; /* open ones: a bridge may call again */
    bool bad;
};
static PER_THREAD Ly *opening;
static void no_memory_to_open(void) { ly_fail(opening, 0, 0, "the computer has run out of memory"); }
Lily *lily_open(const char *source, const char *name) { return lily_open_in(NULL, source, name); }
Lily *lily_open_in(const char *context, const char *source, const char *name) {
    Lily *l = source ? calloc(1, sizeof *l) : NULL;
    if (!l) return NULL;
    buf_add(&l->source, source, strlen(source) + 1);
    buf_add(&l->file, name ? name : "a program", strlen(name ? name : "a program") + 1);
    program_begin(&l->w, l->file.data, l->source.data, l->source.len - 1, &interpreter);
    l->w.ly.will_run = true;
    if (context) {
        const Target *t = target_named(context, strlen(context), &l->why);
        if (!t) {
            l->bad = true;
            return l;
        }
        l->w.context.target = t;
    }
    void (*asked_before)(void) = ly_no_memory;
    Ly *opening_before = opening;
    opening = &l->w.ly;
    ly_no_memory = no_memory_to_open;
    if (setjmp(l->w.ly.escape)) {
        ly_tell(&l->w.ly, &l->why);
        l->bad = true;
    } else {
        l->w.core.whole = true; /* C can call any of it */
        program_compile(&l->w);
        l->bad = !program_laws_hold(&l->w, &l->why, false);
    }
    ly_no_memory = asked_before;
    opening = opening_before;
    return l;
}
const char *lily_error(const Lily *l) {
    if (!l) return "the computer has run out of memory";
    return l->why.len ? l->why.data : NULL;
}
int lily_usable(const Lily *l) { return l && !l->bad; }
static int over(Lily *l, int code) {
    if (code) buf_add(&l->why, "", 1);
    else l->why.len = 0;
    return code;
}
int lily_run(Lily *l) {
    if (!l || l->bad) return 1;
    l->why.len = 0;
    if (!l->w.core.entry) return 0;
    int code = interpreter.run(&l->w.core, NULL, &l->why, 0);
    fflush(stdout);
    return over(l, code);
}
int lily_call(Lily *l, const char *name, LilyValue *args, int count, LilyValue *result) {
    if (!l || l->bad) return 1;
    l->why.len = 0;
    if (!name || count < 0 || (count && !args)) {
        buf_fmt(&l->why, "lily_call needs the name of a function, and its values");
        return over(l, 1);
    }
    Function *f = NULL;
    for (int i = 0; i < l->w.core.nfn && !f; i++) {
        Function *g = l->w.core.fn[i];
        if (g->shared && (g->body || g->library) && (!strcmp(g->name, name) || !strcmp(g->called, name)) &&
            g->nparam == count)
            f = g;
    }
    if (!f) {
        buf_fmt(&l->why, "%s has no public function '%s' that takes %d values, each with its type written out",
                l->file.data, name, count);
        return over(l, 1);
    }
    if (!l->calls) { /* what the last call gave back. A call inside of another one leaves it alone */
        arena_free(l->last);
        l->last = NULL;
        l->last = arena_new();
    }
    l->calls++;
    int code = interpreter_call(&l->w.core, f, args, result, l->last, &l->why);
    l->calls--;
    fflush(stdout);
    return over(l, code);
}
void lily_memory(size_t most) { run_most = most; }
void lily_carry(const char *path, const char *text) { pack_carry(path, text); }
void lily_close(Lily *l) {
    if (!l) return;
    program_end(&l->w);
    arena_free(l->last);
    buf_free(&l->source);
    buf_free(&l->file);
    buf_free(&l->why);
    free(l);
}
