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
/* what library and command code may ask with host(n, text). The runner answers SYSTEM and LAST_ERROR, and Core.host the others */
enum { WORK, SYSTEM, ARGUMENTS, LEAVE_WITH, LAST_ERROR, MODULES };

/* a program as Core: every function that is needed, one copy for each set of types */
struct Core {
    Ly *ly;
    Function **fn; int nfn, capfn;
    Type **structs; int nstruct, capstruct;
    Function *entry;                                      /* where a program starts, or NULL for a library */
    void (*finished)(Core *, Function *);               /* called once per function, when its body is complete */
    void *user;
    Buf *advice;                                          /* good practice for library writers, or NULL if nobody asked */
    bool laws;                                            /* some claim has laws */
    bool testing;                                         /* make a program that tries the laws of claims */
    Buf *names;                                           /* what the program's own names hold at the end, as source, or NULL if nobody asked */
    struct Named { const char *name; Atom at; bool var; } *named; int nnamed, capnamed;
    Buf *(*host)(Core *, int which, const char *s, size_t n);   /* answers what Lily's own parts ask of the C around them, or NULL */
    bool only_computes;                                   /* as while compiling: it can reach nothing outside of itself */
    const Runner *runner;                                 /* who works out values while compiling; NULL if nobody can */
    bool forget;                                          /* drop each body after `finished` */
};
void core_lower(Core *, Unit **, int count);            /* lower.c */

/* ---- one program from text to Core (program.c) */
typedef struct Program { Ly ly; Core core; Arena *root; Buf shown; Unit **unit; int units; } Program;
void program_begin(Program *, const char *file, const char *source, size_t length, const Runner *);
void program_compile(Program *);                          /* a mistake jumps to ly.escape */
bool program_laws_hold(const Program *, Buf *tell, bool tips);      /* tries the laws of its claims; false, and why, if one has an exception */
bool program_also(const Program *, const Target *, Buf *why);      /* would it compile for this machine too? It is not read again, and nothing is kept */
void program_end(Program *);
#endif
