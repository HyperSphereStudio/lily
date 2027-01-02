/* Syntax tree -> Core. Works out types, chooses definitions, and makes one copy of a function per set of
   argument types. Everything it produces is read again by check.c, which does not rely on this file.

   It is one unit in several parts. Each part uses only the ones above it, and the few functions that shared.h announces. */
#include "compile.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "lower/shared.h"
/* clang-format off */
#include "lower/helpers.c"        /* Names, guesses for "did you mean ...?", and making instructions. */
#include "lower/types.c"          /* What a type in the source means, and choices as types: T or E, T?, and named ones. */
#include "lower/tuples.c"         /* (1, "a") and NTuple[Int, 3], and numbers as a part of a type. */
#include "lower/values.c"         /* What a number, a name or a choice stands for. */
#include "lower/failing.c"        /* A failure is an ordinary value on its way out. */
#include "lower/names.c"          /* Which functions a name means, before any value is looked at. */
#include "lower/loops.c"          /* Every loop becomes one kind: count from a to b. */
#include "lower/machine.c"        /* What depends on the machine, and is put in now that it is known. */
#include "lower/choices.c"        /* if and match. */
#include "lower/catching.c"       /* try, catch and finally. */
#include "lower/text.c"           /* Building text, and printing. */
#include "lower/layouts.c"        /* Where C keeps the fields of a struct: saying it with where, and asking. */
#include "lower/operators.c"      /* + and its friends, comparing, and the conditions a type puts on its fields. */
#include "lower/making.c"         /* Making a value from its parts, and getting at them. */
#include "lower/builtins.c"       /* What becomes of the functions that the compiler itself knows. */
#include "lower/calls.c"          /* What a call in the source means: a function, a type, a value that can be called. */
#include "lower/choosing.c"       /* Which of many definitions a call means. */
#include "lower/early.c"          /* Functions as values, and running things while compiling. */
#include "lower/ranges.c"         /* a..b by c: what stays of it in a loop, and as a value. */
#include "lower/quotes.c"         /* Code as a value: quote(a + 1). */
#include "lower/broadcast.c"      /* a .+ b and f.(xs): one loop for everything that has a dot. */
#include "lower/arrays.c"         /* [1, 2] and [1 2; 3 4], a[0, ..] and a[0, ..] = xs. */
#include "lower/places.c"         /* t[i], t[1..] and ntuple(f, 3): the parts of a tuple. */
#include "lower/expressions.c"    /* One case for each kind of expression. */
#include "lower/statements.c"     /* One case for each kind of statement. */
#include "lower/functions.c"      /* One copy of a function for each set of types, and what it gives back. */
#include "lower/recursion.c"      /* What a function gives that calls itself, if it does not say so. */
#include "lower/elsewhere.c"      /* in context gpu: ... becomes a function of another context. */
#include "lower/parallel.c"       /* parallel for: every pass becomes a function that only computes. */
#include "lower/room.c"           /* Does it fit into the memory of the context? */
#include "lower/outside.c"        /* Functions of other libraries: m.cos(x), where m = library("m"). */
#include "lower/concepts.c"       /* What a type can do and the laws it keeps. */
#include "lower/interfaces.c"     /* A concept as an interface: f(s: Shape), Array[Shape], and calls that go to the definition for what is really there. */
#include "lower/laws.c"           /* A program that tries every law of every claim on made-up values. */
#include "lower/unused.c"         /* Functions that nobody calls, for lily check: does every name in them mean something? */
#include "lower/program.c"        /* The files of a program, from top to bottom. */
