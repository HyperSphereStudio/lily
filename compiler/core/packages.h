/* The files of a program, the library that travels inside Lily, and packages from others, each approved by its hash. */
#ifndef LILY_PACKAGES_H
#define LILY_PACKAGES_H
#include "syntax.h"

typedef struct Script { const char *name, *file, *text; } Script;      /* a program in Lily that travels inside the command */
typedef struct Unit Unit;
struct Unit { const char *name, *file, *src; size_t len; Node *tree; Unit **use; int nuse, capuse; bool root, package, print, terminal, files, foreign, busy, base, std, own, stranger, context; int level; }; /* package: code from others. print: it may print */
/* level: how many contexts lie below this one, if it is the first file of a context; the library's base has none below it and counts as 0 */
const Unit *library_unit(const char *name);              /* a module of the library, read once for all programs; NULL if there is none */
const char *library_offering(const char *function);          /* the module that offers a function of this name to everyone, or NULL */
const Script *library_part(const char *name, size_t i);    /* the module of this name; or, for NULL, number i. NULL if there is none */
void mirror_types(Buf *);                                /* mirror.c: the types of the module `compiler`, written from the structs in C */
bool library_has(const char *name);                       /* is there one? Nothing is read */
Unit **units_load(Ly *, Node *program, int *count);       /* the program first, then everything it uses */
void pack_scripts(const Script *, size_t n);              /* Lily's own, which only Lily may use */
int pack_look(Ly *, const char *name);
void pack_carry(const char *path, const char *text);      /* a file that comes from memory instead of from the disk */
int pack_trust(Ly *, const char *name, const char *hash, const char *allow, const char *version);
void sha256_text(const char *data, size_t n, char out[72]);
#endif
