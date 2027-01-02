/* lily longer FILE: a program in the short form, written in the usual one: ret becomes return, and braces become lines that are indented. lily shorter is the way back.
   Both are the same words, one for one. core/spell.c does the work. */
#include "../../core/module.h"

static void work(Program *p, Buf *answer) { ly_respell(&p->ly, false, answer); }
const LilyModule lily_module_longer = {.name = "longer", .command = "longer", .script = "longer", .work = work, .about = "a program in the short form, in the usual one"};
