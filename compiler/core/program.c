/* One program, from its text to checked Core, with everything it uses. */
#include "compile.h"
#include "system.h"
#include <string.h>

void program_begin(Program *p, const char *file, const char *source, size_t length, const Runner *runner) {
    *p = (Program){0};
    p->root = arena_new();
    p->ly = (Ly){.arena = p->root, .file = file, .src = source, .len = length};
    ly_know_words(&p->ly);
    p->core.ly = &p->ly;
    p->core.runner = runner;
}
/* A few lines can ask for more than any computer has: types inside of types, or a huge list worked out beforehand. So reading a program
   may take half of the memory there is, and then stops with a message. */
static Ly *reading;
static void too_much(void) {
    ly_fail(reading, 0, 0,
            "reading this program would take more memory than I may use; is there a type or a list that grows without "
            "an end?");
}
static void compile(Program *p) {
    Node *tree = ly_parse(&p->ly, p->ly.src, p->ly.len);
    p->unit = units_load(&p->ly, tree, &p->units);
    core_lower(&p->core, p->unit, p->units);
}
void program_compile(Program *p) {
    void (*asked)(void) = ly_no_memory;
    Ly *before = reading;
    const size_t most = arena_most, half = sys_memory() / 2;
    jmp_buf outer;
    memcpy(&outer, &p->ly.escape, sizeof outer);
    const bool failed = setjmp(p->ly.escape);
    if (!failed) {
        reading = &p->ly;
        ly_no_memory = too_much;
        arena_most = half ? arena_live + half : 0;
        compile(p);
    }
    ly_no_memory = asked;
    reading = before;
    arena_most = most;
    memcpy(&p->ly.escape, &outer, sizeof outer);
    if (failed) longjmp(p->ly.escape, 1);
}
void program_end(Program *p) {
    if (p->ly.tried)
        for (int i = 0; i < p->ly.tried->nfn; i++) core_forget(p->ly.tried->fn[i]); /* a mistake came in the middle */
    for (int i = 0; i < p->core.nfn; i++) core_forget(p->core.fn[i]);
    arena_free(p->ly.scratch);
    arena_free(p->ly.trial);
    arena_free(p->root);
    buf_free(&p->shown);
    *p = (Program){0};
}

/* A program that claims something false does not run. After everything has compiled, each law is tried by the runner, where
   code can only compute; what it prints is thrown away. Only a counterexample refuses: not being able to try a law, or running
   out of time, proves nothing, and `check` says so. Uses its own arena and keeps nothing. */
enum { LAW_STEPS = 20000000 };
bool program_laws_hold(const Program *of, Buf *tell, bool tips) {
    const Ly *from = &of->ly;
    Unit **unit = of->unit;
    const int units = of->units;
    bool any = false;
    for (int u = 0; u < units; u++)
        for (int i = 0; i < unit[u]->tree->kid[0]->n; i++) any |= unit[u]->tree->kid[0]->kid[i]->kind == N_CLAIM;
    if (!any || !of->core.runner) return true;
    static Program w;
    static Buf said, why;
    static const char *doubt;
    static char text[sizeof w.ly.error];
    doubt = NULL;
    program_begin(&w, from->file, from->src, from->len, of->core.runner);
    w.core.testing = w.core.only_computes = true;
    static int kept;
    kept = core_types_aside();
    if (setjmp(w.ly.escape)) {
        memcpy(text, w.ly.error, sizeof text);
        doubt = text;
    } else {
        core_lower(&w.core, unit, units);
        if (w.core.runner->run(&w.core, &said, &why, LAW_STEPS)) doubt = why.data;
    }
    core_types_back(kept);
    bool good = true;
    buf_add(&said, "", 0);
    for (char *s = said.data, *e; s && *s; s = e) {
        e = strchr(s, '\n');
        e = e ? e + 1 : s + strlen(s);
        if (strncmp(s, "WRONG  ", 7)) continue;
        if (good)
            buf_fmt(tell, "%s makes a claim that has an exception, so I stopped here. This is what I found:\n",
                    from->file);
        good = false;
        buf_add(tell, s + 5, (size_t)(e - s) - 5);
        while (!strncmp(e, "       ", 7)) {
            s = e;
            e = strchr(s, '\n');
            e = e ? e + 1 : s + strlen(s);
            buf_add(tell, s, (size_t)(e - s));
        }
    }
    if (good && doubt && tips)
        buf_fmt(tell, "%s: a small tip: I could not try every law of its claims (%s)\n", from->file, doubt);
    program_end(&w);
    buf_free(&said);
    buf_free(&why);
    return good;
}

/* The same program for one more machine. What was read is used again; the functions made for this machine are in an arena of their
   own, which is gone at the end. So ten machines take no more memory than the largest of them, only more time. */
bool program_also(const Program *of, const Target *machine, Buf *why) {
    static Program w;
    static int kept;
    static bool good;
    program_begin(&w, of->ly.file, of->ly.src, of->ly.len, of->core.runner);
    w.core.host = of->core.host;
    w.core.forget = true;
    kept = core_types_aside();
    ly_target = machine;
    good = !setjmp(w.ly.escape);
    if (good) {
        core_lower(&w.core, of->unit, of->units);
        good = program_laws_hold(of, why, false);
    } else ly_tell(&w.ly, why);
    core_types_back(kept);
    program_end(&w);
    return good;
}
