/* Memory, growing text, and how a compilation stops with a message. Everything else stands on this. */
#ifndef LILY_BASE_H
#define LILY_BASE_H
#include <string.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Several compilers can be at work in one process, each in a thread of its own if you like. What belongs to the one that is at work here
   is kept once for each thread. A bare chip has no threads. */
#ifdef LILY_BARE
#define PER_THREAD
#else
#define PER_THREAD _Thread_local
#endif

/* ---- memory: everything lives in an arena and is freed in one go */
typedef struct Arena Arena;
Arena *arena_new(void);
void arena_free(Arena *);
void *arena_get(Arena *, size_t size);                    /* zeroed, never NULL */
size_t arena_size(const Arena *);                         /* the bytes it has taken */
char *arena_text(Arena *, const char *s, size_t n);
char *arena_fmt(Arena *, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
extern PER_THREAD void (*ly_no_memory)(void);
extern PER_THREAD size_t arena_most;                      /* the most they may be while compiling, or 0 for no limit */
extern size_t arena_live, arena_peak;                     /* bytes in use now, and the most ever, in all threads together */

/* a growing list inside an arena: PUSH(arena, items, count, capacity, value) */
void *arena_grow(Arena *, void *old, int count, int *cap, size_t item);
#define PUSH(a, items, count, cap, value) do { \
    if ((count) == (cap)) (items) = arena_grow((a), (items), (count), &(cap), sizeof *(items)); \
    (items)[(count)++] = (value); } while (0)

/* growing text */
typedef struct { char *data; size_t len, cap; } Buf;
int utf8_letter(const unsigned char *s, size_t left, uint32_t *letter);      /* how many bytes the letter here has, or 0 if this is not UTF-8 */
bool utf8_hidden(uint32_t letter);                        /* nobody can see it, or it changes the direction of the text */
void ly_harmless(char *s, size_t n);                      /* what a terminal would obey becomes ? */
void buf_add(Buf *, const char *s, size_t n);
void buf_fmt(Buf *, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void buf_free(Buf *);

/* ---- one compilation, and how it fails */
struct Type; struct Core;
typedef struct Making { struct Making *up; const char *name, *file; struct Type **arg; int narg, line; } Making; /* the copy of a function being made, and the line that asked for it */
/* A symbol is the one copy of a name: see symbols.c */
typedef struct { const char *text; unsigned hash; int number; bool word; char level; } Symbol;      /* word: one of Lily's own. level: how tightly an operator binds, from 1 */
typedef struct Symbols Symbols;
struct Ly;
Symbol *symbol_entry(struct Ly *, const char *s, size_t n);
const char *symbol(struct Ly *, const char *s);
int symbol_number(struct Ly *, const char *s);
Symbols *symbols_over(Arena *, const Symbols *);         /* an empty table on top of one that nobody changes any more */
static inline bool is_same(const char *a, const char *b) { return a == b || (*a == *b && !strcmp(a, b)); }      /* two symbols are done after the first step, and almost all others after the second */

typedef struct Ly {
    Symbols *symbols;
    struct Core *tried;                                 /* the functions of a pass of which nothing is kept, until it is over */
    Arena *arena, *scratch, *trial;                               /* scratch holds tokens, only while parsing */
    const char *file, *src;
    size_t len;
    Buf *files;                                           /* where to note every file that was read, or NULL if nobody asked */
    struct Noted { struct Noted *next; const char *path; } *noted;      /* the ones that are in there */
    jmp_buf escape;                                       /* ly_fail jumps here */
    char error[600];
    int line, col, depth;
    const Making *making;
    bool own;                                             /* the program is a part of Lily itself, such as repl.lil */
    bool will_run;                                        /* it will run after this, so a package needs its approval first */
    bool unsafe_text;                                     /* the source cannot be shown as it is */
} Ly;
_Noreturn void ly_fail(Ly *, int line, int col, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
void ly_tell(const Ly *, Buf *);
void ly_report(const Ly *, FILE *);                       /* the message, the line, and a mark under the place */
#define LILY_DEEPEST 800                                    /* nesting limit, so no input can overflow the stack */
#endif
