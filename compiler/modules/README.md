# Modules

The core turns a program into checked Core and stops there. What happens next is the work of a module.

| Module | What it does | In Lily by default |
|---|---|---|
| `interpreter` | runs Core directly, calls other libraries, and lets programs in C run Lily (`lily.h`) | yes |
| `shorter` | `lily shorter FILE` shows what can be written shorter and means the same | yes |
| `longer` | `lily longer FILE` shows what its short forms stand for; `lily longer FILE:12` unfolds line 12 step by step | yes |
| `export-c` | `lily export FILE` writes a C header and a C file, so that C can call the public functions of a program | no |

Add one by naming it when you build:

    make MODULES="interpreter export-c"

## Writing one

Make a folder `modules/NAME` with a C file that says what it offers:

``` c
#include "../../core/module.h"

static void work(Program *p, Buf *answer) {
    program_compile(p);                         /* a mistake in the program leaves from here, with a message */
    for (int i = 0; i < p->core.nfn; i++) {
        /* p->core.fn[i] is a Function: see core/ir.h */
    }
}
const LilyModule lily_module_NAME = {.name = "NAME", .command = "shout", .script = "shout", .work = work, .about = "say it louder"};
```

`shout.lil` in the same folder is the command itself, in Lily. It gets what `work` answered with `host(0, "NAME\n{file}\n{source}")`. `export-c` is a whole example in 50 lines of C.

A module that can *run* programs fills in `.runner` instead: two functions, described in `core/compile.h`. The compiler uses it to work things out while compiling, and nothing else about it has to be known.
