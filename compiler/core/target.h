/* The machine that a program is made for, which need not be the one that Lily runs on.

   Everything that differs from machine to machine and that a program can notice is one constant Target. Types, layouts, the values
   worked out while compiling, and the interpreter ask it instead of asking C, so Lily can act as if it were on a GPU or a small chip.

   One machine at a time: ly_target belongs to the types, and core_types_aside() and core_types_back() keep it with them. To make one
   program for several machines, it is read once and then lowered for each in turn, and only what a machine really uses is made. So
   the memory it takes is that of the largest, and not of all together; see program_also(). */
#ifndef LILY_TARGET_H
#define LILY_TARGET_H
#include <stdbool.h>
#include "base.h"

typedef struct Target {
    const char *name, *about;
    const char *system;                                   /* windows, macos, linux, or bare where there is none */
    int whole, real;                                      /* what Int and Real are there: T_I64 and T_F64, or T_I32 and T_F32 */
    int pointer, longs;                                   /* the bytes of an address, and of a long in C */
    int align;                                            /* no number has to lie at a multiple of more than this */
    bool high_first;                                      /* the order of the bytes of a number in memory */
} Target;
extern const Target *ly_target;                           /* the one that a program is being made for, or runs for */
const Target *target_here(void);                          /* this computer */
const Target *target_named(const char *, size_t n);       /* NULL if nobody knows it */
void target_names(Buf *);                                 /* one line for each: its name and what it is */
#endif
