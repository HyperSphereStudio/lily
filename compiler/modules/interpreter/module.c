/* how the command gets to know this module */
#include "interpreter.h"
#include "../../core/module.h"
const LilyModule lily_module_interpreter = {.name = "interpreter", .runner = &interpreter};
