/* A context: the place where a program is compiled and run, which need not be the computer that Lily runs on.

   context gpu on chip: and its lines are those of a module. They say what Int is there, how wide an address is, and so on; what there is
   to say is listed in contexts/interface.lil. Each fills in more of the one it stands on, and changes what is open there, with `extend`.
   What nobody has said yet matters only when something needs it. Anybody can write one for a device of their own, in a file mychip.lil
   or in the program itself. Nothing in the compiler lists the contexts.

   It also says which libraries there are. `public use base` gives the names of one to every file, and `use linear` has it ready for
   whoever asks. A library that no line of a context loads does not exist there: the compiler brings none along by itself.

   What was read of a program knows none of this. Int stays a word, and context.system stays a question, until something is to be done
   in a context. Then the names and the facts of that context go in. So very different contexts can work from the same source. */
#ifndef LILY_TARGET_H
#define LILY_TARGET_H
#include <stdbool.h>
#include "packages.h"

typedef struct Fact {
    const char *name;
    enum { FACT_NUMBER, FACT_TEXT, FACT_YESNO, FACT_TYPE } kind;
    long long number;                                     /* also 0 or 1 for false and true, and the kind of a type */
    const char *text;
} Fact;
typedef struct Target {
    const char *name, *about;
    const char *system;                                   /* windows, macos, linux, or bare where there is none */
    int whole, real;                                      /* what Int and Real are there: T_I64 and T_F64, or T_I32 and T_F32 */
    int pointer, longs;                                   /* the bytes of an address, and of a long in C */
    int align;                                            /* no number has to lie at a multiple of more than this */
    bool high_first;                                      /* the order of the bytes of a number in memory */
    long long memory, constants;                          /* how many bytes there are, for what changes and for what does not; 0: nobody says */
    bool promotion;                                       /* may a number become one of a wider kind by itself? */
    bool growing;                                         /* can a list get longer? */
    Fact *fact; int nfact, capfact;                       /* all of them, those above too */
    Unit **layer; int nlayer, caplayer;                   /* the contexts it is made of, the lowest first and itself last, as files of a program */
    struct Loaded { const char *name; bool everyone; } *loaded; int nloaded, caploaded;      /* its libraries. Without `public use`, a file has to ask for one */
    const char *text, *file; const struct Target *next;          /* where it was read from; and the one that was read before */
} Target;                                                 /* never changes and never goes away, so compilers can share it */
const Target *target_here(void);                          /* this computer */
/* A name such as gpu, a file such as mychip.lil, or the text of one that somebody has just made: context board on chip: ... NULL if there is none, or if it leaves something open, and why */
const Target *target_named(const char *, size_t n, Buf *why);
const Target *target_read(const char *name, const char *file, const char *text, Buf *why);      /* the same from a text, which stands in this file */
/* Is it something that every context can be asked, but this one leaves it open? Then "type " or "", and else NULL */
const char *target_lacks(const Target *, const char *name);
const Fact *target_fact(const Target *, const char *name);      /* NULL if the machine says nothing about it */
const Unit *target_layer(const Target *, const char *name);      /* one of the contexts it is made of, or NULL */
/* The library that a program cannot have there, if it wants this one: itself, or one that it is made with. NULL if all are loaded */
const char *target_without(const Target *, const Unit *);
bool target_everyone(const Target *, const char *library);      /* does every file there see its names without asking? */
void target_having(Buf *, const char *library);            /* the contexts that load it: gpu, linux and windows */
bool target_is_name(const char *);                        /* is there a context of this name? */
void target_names(Buf *);                                 /* one line for each: its name and what it is */
#endif
