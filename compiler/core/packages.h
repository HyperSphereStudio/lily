/* The files of a program, the library that travels inside Lily, and packages from others, each approved by its hash. */
#ifndef LILY_PACKAGES_H
#define LILY_PACKAGES_H
#include "syntax.h"

typedef struct Unit Unit;
struct Unit { const char *name, *file, *src; size_t len; Node *tree; Unit **use; int nuse, capuse; bool root, package, print, terminal, files, foreign, busy, base, std, own, stranger, context; int level; const char *needs; }; /* package: code from others. print: it may print */
/* needs: the context without which a module of the library cannot be, because it says `use system` */
/* level: how many contexts lie below this one, if it is the first file of a context; the library's base has none below it and counts as 0 */
const Unit *library_unit(const char *name);              /* a module of the library, read once for all programs; NULL if there is none */
Unit **units_load(Ly *, Node *program, int *count);       /* the program first, then everything it uses */
typedef struct Script { const char *name, *file, *text; } Script;      /* a program in Lily that travels inside the command */
void pack_scripts(const Script *, size_t n);              /* Lily's own, which only Lily may use */
int pack_look(Ly *, const char *name);
void pack_carry(const char *path, const char *text);      /* a file that comes from memory instead of from the disk */
int pack_trust(Ly *, const char *name, const char *hash, const char *allow, const char *version);
void sha256_text(const char *data, size_t n, char out[72]);
#endif
