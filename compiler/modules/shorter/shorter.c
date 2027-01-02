/* lily shorter FILE: the same program in the short form, which says the most in the least room: return becomes ret, a block goes in braces. lily longer is the way back.
   Both are the same words, one for one. core/spell.c does the work. */
#include "../../core/module.h"

static void work(Program *p, Buf *answer) { ly_respell(&p->ly, true, answer); }
const LilyModule lily_module_shorter = {.name = "shorter", .command = "shorter", .script = "shorter", .work = work, .about = "the same program in the short form: ret, { } and ;"};
