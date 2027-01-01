/* The command `lily`: everything that is decided or said there is main.lil and repl.lil. This does the work they ask for. */
#include "../core/module.h"
#include "../core/system.h"
#include <stdlib.h>
#include <string.h>

/* Lily's own programs travel inside as text, and so do those of the modules. The Makefile writes both lists. */
static const Script scripts[] = {
#include "scripts.inc"
};
#include "modules.inc"
static const Script *script(const char *name) {
    for (size_t i = 0; i < sizeof scripts / sizeof *scripts; i++)
        if (!strcmp(scripts[i].name, name)) return &scripts[i];
    return NULL;
}
static const LilyModule *module_for(const char *work) {
    for (const LilyModule *const *m = lily_modules; *m; m++)
        if ((*m)->work && !strcmp((*m)->name, work)) return *m;
    return NULL;
}
static const Runner *runner;
static Buf *host(Core *m, int which, const char *s, size_t n);
static void finished(Core *m, Function *f) {
    Buf *b = m->user;
    buf_fmt(b, "\n");
    core_print(b, f);
}

/* ---- work for Lily itself. What is asked for has the kind of work in its first line, then a name, and then the program.
   The answer starts with a letter. F: fine, and then whatever was asked for. R: refused, and why. S: it stopped while running,
   and why. Long values stay here, and the answer has a ticket for them, @long(3). */
static struct {
    char *text;
    size_t n;
    int id, age;
} *longs;
static int nlong;
static void give_tickets(Buf *to, const char *s, size_t n) {
    static int last;
    for (const char *e = s + n; s < e;) {
        const char *end = memchr(s, '\n', (size_t)(e - s)), *v = strstr(s, " = ");
        if (!end) end = e;
        if (!v || v > end || end - v < 4000) {
            buf_add(to, s, (size_t)(end - s));
            buf_add(to, "\n", 1);
            s = end + 1;
            continue;
        }
        v += 3;
        size_t k = (size_t)(end - v);
        int i = 0;
        while (i < nlong && (longs[i].n != k || memcmp(longs[i].text, v, k))) i++;
        if (i == nlong) {
            void *p = realloc(longs, (size_t)(nlong + 1) * sizeof *longs);
            char *t = malloc(k);
            if (!p || !t) {
                fputs("lily: the computer has run out of memory, so I have to stop here\n", stderr);
                exit(1);
            }
            longs = p;
            memcpy(t, v, k);
            longs[nlong].text = t;
            longs[nlong].n = k;
            longs[nlong].id = ++last;
            nlong++;
        }
        longs[i].age = 0;
        buf_add(to, s, (size_t)(v - s));
        buf_fmt(to, "@long(%d)\n", longs[i].id);
        s = end + 1;
    }
}
static void take_tickets(Buf *to, const char *s, size_t n) {
    for (int i = 0; i < nlong; i++) longs[i].age++;
    for (const char *e = s + n, *p; s < e; s = p) {
        p = strstr(s, "@long(");
        if (!p || p > e) p = e;
        buf_add(to, s, (size_t)(p - s));
        if (p == e) break;
        char *after;
        long id = strtol(p + 6, &after, 10);
        int i = 0;
        while (i < nlong && longs[i].id != id) i++;
        if (i == nlong || *after != ')') {
            buf_add(to, p, 1);
            p++;
            continue;
        }
        longs[i].age = 0;
        buf_add(to, longs[i].text, longs[i].n);
        p = after + 1;
    }
    for (int i = 0; i < nlong; i++)
        if (longs[i].age > 8) {
            free(longs[i].text);
            longs[i--] = longs[--nlong];
        } /* nobody asked for it in a while */
}
static void show_types(Core *m, Buf *t) {
    for (int i = 0; i < m->nstruct; i++) {
        const Type *k = m->structs[i];
        if (can_fail(k)) continue;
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
/* then every function whose name starts with test, each on its own */
static int run_tests(Program *w, Buf *b) {
    int n = 0, bad = 0;
    for (int i = 0; i < w->core.nfn; i++) {
        Function *f = w->core.fn[i];
        if (f->away || f->nparam || strncmp(f->name, "test", 4) || !f->body) continue;
        Buf why = {0};
        w->core.entry = f;
        n++;
        for (int k = 0; can_fail(f->ret) && k < w->core.nfn; k++)
            if (!strncmp(w->core.fn[k]->name, "try_", 4) && !strcmp(w->core.fn[k]->name + 4, f->name))
                w->core.entry = w->core.fn[k];
        int failed = w->core.entry == f && f->ret->kind != T_NOTHING
                         ? (buf_fmt(&why, "a test gives nothing back; it simply stops at the first check that is not "
                                          "true. A function that is no test needs another name"),
                            1)
                         : runner->run(&w->core, NULL, &why, 0);
        fflush(stdout);
        bad += failed;
        printf(failed ? "FAILED %s\n       %s\n" : "ok     %s\n", f->name + 4, why.data ? why.data : "");
        buf_free(&why);
    }
    buf_fmt(b, "%d %d %d", n, bad, w->core.laws);
    return bad;
}
/* check, for the other machines: what does not fit one of them is said with its name */
enum { MOST_MACHINES = 16 };
static bool others(const Program *w, const Target *const *machine, int n, Buf *why) {
    bool good = true;
    for (int i = 1; i < n; i++) {
        Buf said = {0};
        if (!program_also(w, machine[i], &said)) {
            good = false;
            buf_fmt(why, "for %s:\n%s", machine[i]->name, said.data ? said.data : "");
        }
        buf_free(&said);
    }
    return good;
}
enum { DEEPEST = 4 }; /* main.lil runs repl.lil, and that runs what you type */
typedef struct {
    Buf answer, program, file, kind, names, why;
    Program w;
    int kept;
} Job;
static Buf *work(const char *s, size_t n) {
    static Job jobs[DEEPEST];
    static int depth;
    if (depth == DEEPEST) {
        fputs("lily: programs run programs deeper than I can follow\n", stderr);
        exit(1);
    }
    Job *const j = &jobs[depth];
    Buf *const b = &j->answer, *const names = &j->names, *const why = &j->why;
    Program *const w = &j->w;
    const int level = depth;
    const char *one = memchr(s, '\n', n), *two = one ? memchr(one + 1, '\n', n - (size_t)(one + 1 - s)) : NULL;
    b->len = j->program.len = j->file.len = j->kind.len = names->len = why->len = 0;
    if (!two) {
        buf_fmt(b, "R");
        return b;
    }
    buf_add(&j->kind, s, (size_t)(one - s));
    buf_add(&j->kind, "", 1);
    buf_add(&j->file, one + 1, (size_t)(two - one - 1));
    buf_add(&j->file, "", 1);
    take_tickets(&j->program, two + 1, n - (size_t)(two + 1 - s));
    buf_add(&j->program, "", 1);
#define IS(k) !strcmp(j->kind.data, k)
    volatile char how = 'F';
    depth++;
    /* "check gpu,avr": the work, and the machines it is for */
    const Target *machine[MOST_MACHINES] = {NULL};
    int machines = 0;
    char *names_of = strchr(j->kind.data, ' ');
    if (names_of) {
        *names_of++ = 0;
        for (char *s2 = names_of, *e; s2; s2 = *e ? e + 1 : NULL) {
            e = s2 + strcspn(s2, ",");
            const Target *t = target_named(s2, (size_t)(e - s2));
            if (!t || machines == MOST_MACHINES) {
                if (t) buf_fmt(b, "R%d machines at a time are the most I can do\n", MOST_MACHINES);
                else buf_fmt(b, "RI don't know a machine named '%.*s'. These are the ones I know:\n", (int)(e - s2), s2), target_names(b);
                depth = level;
                return b;
            }
            machine[machines++] = t;
        }
    }
    bool packing = IS("look") || IS("trust");
    program_begin(w, packing ? NULL : j->file.data, packing ? NULL : j->program.data, packing ? 0 : j->program.len - 1,
                  runner);
    w->core.host = host;
    w->ly.will_run = IS("run") || IS("test") || IS("talk");
    sys_stopped = 0;
    j->kept = core_types_aside();
    if (machines) ly_target = machine[0];
    if (setjmp(w->ly.escape)) {
        how = 'R';
        if (IS("tree")) buf_fmt(why, "%d\n", w->ly.line);
        if (machines > 1) buf_fmt(why, "for %s:\n", machine[0]->name);
        ly_tell(&w->ly, why);
    } else if (IS("tree")) node_dump(names, ly_parse(&w->ly, w->ly.src, w->ly.len));
    else if (IS("look")) pack_look(&w->ly, j->file.data);
    else if (IS("trust")) {
        char *hash = j->program.data, *allow = strchr(hash, '\n'), *version = allow ? strchr(allow + 1, '\n') : NULL;
        if (version) {
            *allow = *version = 0;
            pack_trust(&w->ly, j->file.data, hash, allow + 1, version + 1);
        }
    } else if (module_for(j->kind.data)) module_for(j->kind.data)->work(w, names);
    else {
        bool own = IS("own"), run = IS("run") || own, talk = IS("talk"), test = IS("test"), check = IS("check"),
             core = IS("core");
        if (talk) w->core.names = names;
        w->core.testing = test;
        w->core.user = &w->shown;
        w->core.forget = check || core;
        if (core) w->core.finished = finished;
        if (check) w->core.advice = names;
        if (own) {
            const Script *mine = script(j->file.data);
            w->ly.src = mine->text;
            w->ly.len = strlen(mine->text);
            w->ly.file = mine->file;
            w->ly.own = true;
        }
        program_compile(w);
        if (core) {
            show_types(&w->core, names);
            buf_add(names, w->shown.data ? w->shown.data : "", w->shown.len);
        }
        if ((run || talk || check) && !program_laws_hold(w, check ? names : why, check)) {
            how = 'R';
            if (check) {
                buf_add(why, names->data, names->len);
                names->len = 0;
            }
        } else if (check && !others(w, machine, machines, why)) how = 'R';
        else if ((run || test || (talk && w->core.entry)) && runner->run(&w->core, NULL, why, 0)) how = 'S';
        else if (test) run_tests(w, names);
    }
    depth = level;
    core_types_back(j->kept);
    fflush(stdout);
    char c = how;
    buf_add(b, &c, 1);
    if (c != 'F') buf_add(b, why->data ? why->data : "", why->len);
    else {
        buf_fmt(b, "\n");
        if (names->len && IS("talk")) {
            buf_add(names, "", 1);
            give_tickets(b, names->data, names->len - 1);
        } else if (names->len) buf_add(b, names->data, names->len);
    }
    program_end(w);
    sys_stopped = 0;
    return b;
#undef IS
}
static int leaving, nargument;
static char **argument;
static Buf *host(Core *m, int which, const char *s, size_t n) {
    static Buf b;
    b.len = 0;
    buf_add(&b, "", 0);
    (void)m;
    switch (which) {
    case WORK: return work(s, n);
    case ARGUMENTS:
        for (int i = 0; i < nargument; i++) buf_fmt(&b, "%s%s", i ? "\n" : "", argument[i]);
        break;
    case LEAVE_WITH:
        if (atoi(s) > leaving) leaving = atoi(s);
        break; /* the worst thing that happened counts */
    case MODULES:
        for (const LilyModule *const *each = lily_modules; *each; each++)
            if ((*each)->command) buf_fmt(&b, "%s\t%s\t%s\n", (*each)->command, (*each)->script, (*each)->about);
        break;
    }
    return &b;
}
/* The command `lily`. The whole of it is main.lil. */
int main(int argc, char **argv) {
    core_types_back(core_types_aside());
    sys_begin();
    argument = argv + 1;
    nargument = argc - 1;
    pack_scripts(scripts, sizeof scripts / sizeof *scripts);
    for (const LilyModule *const *m = lily_modules; *m && !runner; m++) runner = (*m)->runner;
    if (!runner) {
        fputs("lily: I was built without a module that can run programs, and my own command is one; add interpreter to "
              "MODULES\n",
              stderr);
        return 1;
    }
    static Program p;
    const Script *s = script("main");
    program_begin(&p, s->file, s->text, strlen(s->text), runner);
    p.core.host = host;
    p.ly.own = true;
    Buf why = {0};
    if (setjmp(p.ly.escape)) {
        ly_report(&p.ly, stderr);
        program_end(&p);
        return 1;
    }
    program_compile(&p);
    if (runner->run(&p.core, NULL, &why, 0)) {
        fflush(stdout);
        fprintf(stderr, "%s\n", why.data);
        leaving = 1;
    }
    fflush(stdout);
    buf_free(&why);
    program_end(&p);
    return leaving;
}
