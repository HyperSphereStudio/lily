/* What the files of the interpreter share among themselves. Nobody outside needs it; they use interpreter.h.

   frames.c      where each value lives            operations.c  what each operation does
   lists.c       the memory of lists               output.c      printing
   elements.c    how one thing lies in a list
   values.c      reading values and places         run.c         instructions, calls, and starting a program
   
   Lily calls C:                                      C calls Lily:
   to_c.c        the whole trip, step by step         from_c.c      the values come in, the result goes out
   c_memory.c    how a value looks in C's memory
   c_libraries.c where a function is found
   c_calls.c     how this machine wants its values */
#ifndef LILY_INSIDE_H
#define LILY_INSIDE_H
#include "interpreter.h"
#include "../../core/system.h"
#include <string.h>

/* Every value is made of cells. A number is one, a list is two (where it is, how long), a type is its fields in a row, and a
   choice is which one it is and then room for the largest. What is in a list may lie closer together: see elements.c. */
typedef union Cell { int64_t i; uint64_t u; double d; float f; bool b; union Cell *p; } Cell;
enum { STACK_KEPT = 96 << 10 };                          /* what has to be free on the stack of the computer for one more step */
enum { DEEPEST_CALL = 4000, TRAIL_SHOWN = 32, DEEPEST_TEXT = 64 };

/* how the frame of a function is laid out; made once, and kept in Function.plan */
typedef struct Plan {
    int *at, size;                                        /* where each value is, by its id */
    const Value **owns; int nowns, cap;                   /* the vars that own their lists, to be let go at the end */
    bool lists;
    bool shared;                                          /* everything that it calls has a plan too, so several threads may use it */
} Plan;
/* one running program */
typedef struct Run {
    Core *m;
    Buf *into, *failure;                                  /* what it prints, or NULL for the screen; and why it stopped */
    long long steps;                                      /* how many are left, or 0 for no limit */
    jmp_buf stop;                                         /* run_stop jumps here */
    int depth; Arena *live[DEEPEST_CALL + 1]; Cell *cells[DEEPEST_CALL + 1]; Plan *plans[DEEPEST_CALL + 1]; Function *fn[DEEPEST_CALL + 1];      /* the calls that are open */
    const char *trail[TRAIL_SHOWN]; int trails, held;     /* the way a failure went */
    bool quiet;                                           /* the function that runs belongs to a package that may not write on the screen */
    bool divert;                                          /* printing goes into the failure */
    Buf words; size_t began[DEEPEST_TEXT]; int gathers;   /* texts being built, one inside the other */
    const Instr *to;                                      /* the block that an I_LEAVE goes to the end of */
    Cell *top, *end, *base, **used;                              /* the list stack */
    const char *floor;                                    /* the stack must not go below this address; NULL if nobody knows where it ends */
    const struct Run *before;                             /* the program that waits for this one */
    Context *context_before;                              /* types and machine are those of the program that runs */
    void (*asked_before)(void);                           /* who would have been told that there is no memory */
    const Instr *doing;                                   /* for a message from deep below */
    size_t most; long long own, spare; Cell *start;       /* the memory of the context, or 0 if nobody says: how many bytes its lists may take; how
                                                             many have memory of their own; what is there twice for a moment; where its list stack began */
    bool worker;                                          /* it does some passes of a parallel loop, so it starts no more threads */
    Arena *borrowed;                                      /* memory for one call to C. It is let go even if the program stops in the middle */
    const char *file; int line;                           /* the last line of the program's own file */
} Run;
/* one open call */
typedef struct Frame { Run *r; const Plan *p; Cell *c; Cell *result; const Function *f; Cell *mark; } Frame;

/* stopping */
_Noreturn void run_stop(Run *, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
_Noreturn void run_stop_in(Run *, const Function *, const char *fmt, ...) __attribute__((format(printf, 3, 4)));      /* and from where it was called */
_Noreturn void run_too_deep(Run *, const char *file, int line);
static inline bool run_low(const Run *r) { return r && r->floor && (const char *)__builtin_frame_address(0) < r->floor; }      /* hardly any stack left */
extern PER_THREAD Run *run_now;                                      /* the one that is running, for those who cannot be told */
_Noreturn void run_trap(Run *, const Function *, const Instr *, bool zero);      /* a check in this instruction does not hold */
void run_called(Run *, const Function *);
Arena *run_borrow(Run *);
void run_give_back(Run *);
/* frames.c */
int run_cells(const Type *);
void run_place(Plan *, const Value *);
Plan *run_plan(Run *, Function *);
/* elements.c */
enum { MOST_TIGHT = 64 };                                 /* something with more cells than this stays in cells in a list too */
int run_measure(const Type *);
static inline int run_each(const Type *t) { return t->each ? t->each : run_measure(t); }      /* how many bytes one takes in a list */
static inline bool run_tight(const Type *t) { return run_each(t) && t->tight; }
int run_size(const Type *);                               /* the same inside of something else, where nothing takes no room */
int run_field_at(const Type *, int field);
void run_put_parts(const Type *, const Cell *, unsigned char *at);
void run_get_parts(const Type *, const unsigned char *at, Cell *);
/* into a list, and out of it. What has lists inside keeps them: only where they are is copied */
static inline void run_put(const Type *t, const Cell *c, void *at) {
    switch (t->kind) {
    case T_I64: case T_U64: case T_F64: memcpy(at, c, 8); break;
    case T_I32: case T_U32: { uint32_t v = (uint32_t)c->u; memcpy(at, &v, 4); break; }
    case T_I16: case T_U16: { uint16_t v = (uint16_t)c->u; memcpy(at, &v, 2); break; }
    case T_I2: case T_I4: case T_I8: case T_U2: case T_U4: case T_U8: *(uint8_t *)at = (uint8_t)c->u; break;
    case T_F32: memcpy(at, &c->f, 4); break;
    case T_BOOL: *(uint8_t *)at = c->b; break;
    default: run_put_parts(t, c, at);
    }
}
static inline void run_get(const Type *t, const void *at, Cell *c) {
    switch (t->kind) {
    case T_I64: case T_U64: case T_F64: memcpy(c, at, 8); break;
    case T_I32: { int32_t v; memcpy(&v, at, 4); c->i = v; break; }
    case T_U32: { uint32_t v; memcpy(&v, at, 4); c->u = v; break; }
    case T_I16: { int16_t v; memcpy(&v, at, 2); c->i = v; break; }
    case T_U16: { uint16_t v; memcpy(&v, at, 2); c->u = v; break; }
    case T_I2: case T_I4: case T_I8: c->i = *(const int8_t *)at; break;
    case T_U2: case T_U4: case T_U8: c->u = *(const uint8_t *)at; break;
    case T_F32: c->u = 0; memcpy(&c->f, at, 4); break;
    case T_BOOL: c->b = *(const uint8_t *)at; break;
    default: run_get_parts(t, at, c);
    }
}
static inline char *run_nth(const Type *elem, const Cell *list, long long i) { return (char *)list[0].p + i * run_each(elem); }
static inline Cell *run_look(const Type *elem, const Cell *list, long long i, Cell room[MOST_TIGHT]) {      /* one of a list, as cells: in room, or where it is */
    char *at = run_nth(elem, list, i);
    if (!run_tight(elem)) return (Cell *)(void *)at;
    run_get(elem, at, room);
    return room;
}
static inline long long run_filled(const Type *elem, long long n) { return (n * run_each(elem) + 7) / 8; }      /* how many cells n of them fill */
typedef struct Spot { void *at; bool tight; } Spot;      /* somewhere in a var */
/* lists.c */
extern PER_THREAD long long *run_meter;                              /* while compiling: the steps that are left, which lists cost too */
long long run_lists_size(const Type *, const Cell *);     /* how many cells all the lists in a value take */
Cell *run_memory(Cell *had, long long n);                 /* a list with memory of its own: cell 0 says how much fits, then n cells */
void run_memory_free(Cell *);
extern size_t run_most;                                   /* the most bytes that all lists together may take */
Cell *run_aside(Run *, long long n);                      /* for a moment: give r->top back what it was */
Cell *run_take(Run *, long long n);                       /* so many cells from the list stack; NULL if there is no room */
Cell *run_take_list(Run *, const Type *elem, long long n);      /* and for so many of these */
void run_lists_move(const Type *, Cell *, Cell **to);
void run_own(const Type *, Cell *);                       /* gives every list in it memory of its own */
void run_drop(const Type *, Cell *);
void run_replace(const Type *, const Cell *v, Cell *at);
void run_change(const Type *, const Cell *v, Spot);
/* values.c */
const Cell *run_value(Frame *, const Atom *, Cell *room);
Spot run_reach(Frame *, const Instr *, const Value *, const int *path, int n);      /* a place inside a var */
char *run_element(Frame *, const Instr *, const Type *, const Cell *list, const Atom *index);
const Type *run_type_at(const Type *, const int *path, int n);
void run_fixed(Arena *, const Data *, Cell *);            /* from a value of the compiler */
Data *run_kept(Arena *, Type *, const Cell *);            /* and back */
char *run_letters(Arena *, const Cell *);                 /* a Text as C has it */
long long run_as_text(const unsigned char *, long long n, unsigned char *to);      /* and from bytes that may not be UTF-8 */
/* operations.c, output.c, run.c, to_c.c, and those named */
void run_operation(Frame *, const Instr *, Cell *out);
void run_say(Run *, const char *, size_t n);
void run_elsewhere(Frame *, const Instr *, Cell *out);     /* elsewhere.c */
void run_together(Frame *, const Instr *, Cell *out);      /* parallel.c */
void run_data(Run *, Data *);                              /* a value of the compiler as cells, made once */
void run_thread_over(void);                                /* a thread ends: its list stack goes too */
size_t run_left(const Run *);                              /* how many bytes its lists may still take, or 0 if nobody says */
void run_write(Frame *, const Instr *);
void run_names(Frame *, const Instr *);
void run_invoke(Run *, Function *, const Instr *, Frame *from, Cell *result);
void run_foreign(Run *, Function *, const Instr *, Frame *from, Cell *result);
extern PER_THREAD int64_t run_last_error;                            /* what the system said after the last call of another library */
Run *run_begin(Core *, Buf *into, Buf *failure, long long steps);      /* NULL, and why, if there is no memory */
void run_end(Run *);
void run_let_go(Run *);                                   /* after a stop: what every open call still has */

/* ---- calling C. to_c.c uses the other three files */
enum { MOST_HANDED = 32 };                                /* how many values one call can have */
typedef struct Trip { Run *r; const Function *f; int line; } Trip;      /* who is calling, for messages */
/* c_memory.c */
void c_store(const Trip *, const Type *, const Cell *, unsigned char *to, int order);
void c_load(const Trip *, const Type *, const unsigned char *from, Cell *, int order, bool fresh);
void c_load_nth(const Trip *, const Type *elem, const unsigned char *from, const Cell *list, long long i, int order, bool fresh);
void c_store_number(const Type *, const Cell *, void *to);
void c_load_number(const Type *, const void *from, Cell *);
uint64_t c_widen(uint64_t, int bits);
int c_size(Arena *, const Type *);
void c_to_bytes(Frame *, const Instr *, const Cell *, Cell *out);
void c_from_bytes(Frame *, const Instr *, const Cell *, Cell *out);
typedef struct CPart { int at, size; bool real; } CPart;  /* one number inside a struct */
int c_parts(Arena *, const Type *, int at, CPart *, int n, int most);      /* how many there are; more than most if they do not fit */
/* c_libraries.c */
LilyBridge c_bridge(const char *name);                    /* a call that a C compiler has prepared, or NULL */
void *c_find(const char *libraries, const char *name, bool *library);      /* library: at least that was there */
/* c_calls.c */
typedef struct Handed {                                   /* one value on its way to C, or the result on its way back */
    enum { HANDED_WHOLE, HANDED_REAL, HANDED_STRUCT } kind;      /* an address counts as a whole number */
    int size, align;
    uint64_t bits;                                        /* a number, in the low bytes */
    char *at;                                             /* a struct, as it is in C's memory */
    const CPart *part; int nparts;                        /* and the numbers in it, if it is at most 32 bytes */
} Handed;
extern const bool c_direct;                               /* does c_calls.c know this machine? */
const char *c_call(void *f, const Handed *, int n, int before_dots, Handed *result);      /* NULL, or why it cannot be done */
#endif
