/* The interpreter: runs Core (core/ir.h) directly, with nothing made in between. lily.h is the easier way in for a program in C. */
#ifndef LILY_INTERPRETER_H
#define LILY_INTERPRETER_H
#include "../../core/compile.h"
#include "lily.h"

extern const Runner interpreter;                          /* give it to program_begin, and use interpreter.run on the program */
/* calls one function with values from C. 0, or 1 and why */
int interpreter_call(Core *, Function *, LilyValue *args, LilyValue *result, Arena *keep, Buf *failure);
#endif
