/* How a module joins the command `lily`. A module lies in modules/NAME and is added when Lily is built: make MODULES="interpreter NAME".
   It gets a program as Core and does what it likes with it. Nothing in core/ knows any module. */
#ifndef LILY_MODULE_H
#define LILY_MODULE_H
#include "compile.h"

typedef struct LilyModule {
    const char *name;                                     /* as its folder */
    const Runner *runner;                                 /* if it can run Core. The command uses the first one that can */
    const char *command, *about;                          /* lily COMMAND FILE, and a line for lily help; or NULL */
    const char *script;                                   /* the Lily program that does the command: a .lil file of the module */
    void (*work)(Program *, Buf *answer);                 /* what that script gets when it asks host(WORK, "NAME\\nFILE\\nsource") */
} LilyModule;
extern const LilyModule *const lily_modules[];            /* ends with NULL; the Makefile writes it */
#endif
