/* From source to checked Core, and the plug for whatever runs it.

       Program p; program_begin(&p, "hello.lil", text, length, &interpreter);
       if (setjmp(p.ly.escape)) ly_report(&p.ly, stderr);          a mistake in the program jumps here
       else program_compile(&p);                                   now p.core.fn holds every function, in Core (ir.h)
       program_end(&p);                                                                                                        */
#ifndef LILY_COMPILE_H
#define LILY_COMPILE_H
#include "ir.h"
#include "packages.h"

typedef struct Core Core;
/* Someone who can run Core. The compiler needs one to work out values while compiling and to try the laws of claims, but it does
   not care who it is: modules/interpreter is one. */
typedef struct Runner {
    int (*run)(Core *, Buf *into, Buf *failure, long long max_steps);              /* the whole program. 0, or 1 if it stopped itself */
    Data *(*value)(Core *, Function *, Buf *failure, long long *steps_left);       /* what a function gives, or NULL and why not */
} Runner;
/* what library and command code may ask with host(n, text). The runner answers SYSTEM, LAST_ERROR and CONTEXTS, and Core.host the others */
enum { WORK, SYSTEM, ARGUMENTS, LEAVE_WITH, LAST_ERROR, MODULES, CONTEXTS, LIBRARY, GIVEN };

struct Contexts;
/* a program as Core: every function that is needed, one copy for each set of types */
struct Core {
    Ly *ly;
    Context *context;                                     /* what its types belong to. Whoever runs it enters this first */
    Function **fn; int nfn, capfn;
    Type **structs; int nstruct, capstruct;
    Function *entry;                                      /* where a program starts, or NULL for a library */
    void (*finished)(Core *, Function *);               /* called once per function, when its body is complete */
    void *user;
    Buf *advice;                                          /* good practice for library writers, or NULL if nobody asked */
    bool laws;                                            /* some claim has laws */
    bool whole;                                           /* asked for everything that is written. Otherwise only what the program can get to becomes Core */
    bool lazily;                                          /* and that only when it gets there: whoever runs it asks core_need for each function that is not done */
    bool testing;                                         /* make a program that tries the laws of claims */
    Buf *names;                                           /* what the program's own names hold at the end, as source, or NULL if nobody asked */
    struct Named { const char *name; Atom at; bool var; } *named; int nnamed, capnamed;
    Buf *(*host)(Core *, int which, const char *s, size_t n);   /* answers what Lily's own parts ask of the C around them, or NULL */
    bool only_computes;                                   /* as while compiling: it can reach nothing outside of itself */
    const Runner *runner;                                 /* who works out values while compiling; NULL if nobody can */
    bool forget;                                          /* drop each body after `finished` */
    bool waits;                                           /* make nothing of the program by itself, only what other contexts ask for with `in context` */
    bool partly;                                          /* a module that the program uses does not exist here, so a name may be unknown for that */
    void *lowering;                                       /* what each name means and which functions there are, so that more can be made later; or NULL */
    struct Contexts *contexts;                            /* those that the program has opened itself (contexts.c) */
};
void core_lower(Core *, Unit **, int count);            /* lower.c */
Function *core_more(Core *, const Node *lines);         /* a few more lines for the same program, as a function that runs them */
bool core_catch_up(Core *);
void core_need(Core *, Function *);                     /* makes the body of this one now. A mistake in it jumps to ly->escape */
/* The context that a program means by this name, opened when it is first needed. The one the program runs in, if it is that */
Core *core_place(Core *from, const char *name, const struct Target *);
_Noreturn void core_mistake(Ly *to, const Ly *from);    /* what went wrong there stops the one here */
void core_show(Core *, Buf *);                          /* all of it, as text */
void core_show_types(Core *, Buf *);
void core_show_places(Core *, Buf *);                   /* what it does in other contexts, as comments: each has types and functions of its own */

/* ---- one program from text to Core (program.c) */
/* What was read: the syntax trees of a program and of everything it uses, and their names. Nothing in it depends on a machine: an Int is
   still the word Int. Once read it never changes, so any number of compilers can work from one, at the same time if they like. */
typedef struct Source { Arena *keep; const Symbols *symbols; const char *file, *src; size_t len; Unit **unit; int units, users; } Source;
/* One compiler: a source, a machine, and all that was made from the one for the other */
typedef struct Program Program;
struct Program {
    Ly ly; Core core; Context context; Source *source; Arena *root; Buf shown;
    const char *const *extra; int nextra;                 /* definitions that only this compiler has. They go after the program's own lines */
    bool is_context;                                      /* its first file is the top of a context, and no module that came into one */
    bool caught_up;
    Function *needs;                                     /* see program_need */
    const char *missing;                                  /* a module that the source uses and that does not exist here */
    struct Program *outer;                                /* the one that said `in context` first, or NULL: this is it */
    struct Place { struct Place *next; const char *name; const Target *target; struct Program *p; } *places;      /* the contexts it opened */
    Unit **unit; int units;                               /* the files of the source, but the first one is its own copy, with these in it */
    struct { const char *lines; bool show; Function *made; } more;      /* what program_more was asked for */
    Buf text;                                             /* the first file with the lines of program_more after it, for messages */
};
Source *source_read(const char *file, const char *text, size_t length, Buf *why);      /* only reads; NULL, and why, if that is not possible */
void source_leave(Source *);                              /* whoever read or uses a source says so when it is done */
void program_begin(Program *, const char *file, const char *source, size_t length, const Runner *);
void program_share(Program *, Source *, const Target *, const Runner *);      /* instead of program_begin: another compiler for a source that is there */
void program_need(Core *, Function *);                  /* the same, for whoever runs a program */
void program_compile(Program *);                          /* a mistake jumps to ly.escape */
/* After that: a few more lines, as a function to run. show: print what the last line gives. Here too a mistake jumps to ly.escape, and
   then the program is half changed, so all that is left to do with it is program_end */
Function *program_more(Program *, const char *lines, bool show);
bool program_laws_hold(const Program *, Buf *tell, bool tips);      /* tries the laws of its claims; false, and why, if one has an exception */
bool program_also(const Program *, const Target *, Buf *why);      /* would it compile for this machine too? Nothing is kept */
void program_end(Program *);
/* contexts.c: what library/contexts.lil asks for. The answer starts with F, R or S, as everywhere */
char mirror_ask(Core *by, const char *what, const char *file, const char *text, Buf *out, Buf *why);      /* the compiler's own structs, for a program in Lily; see mirror.c */
void contexts_ask(Core *by, const char *s, size_t n, Buf *answer);
void contexts_end(Core *);
#endif
