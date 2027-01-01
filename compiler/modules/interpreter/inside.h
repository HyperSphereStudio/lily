/* What the files of the interpreter share among themselves. Nobody outside needs it; they use interpreter.h.

   frames.c      where each value lives            operations.c  what each operation does
   lists.c       the memory of lists               output.c      printing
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

/* Every value is made of cells. A number is one, a list is two (where it is, how long), a type is its fields in a row, and a
   choice is which one it is and then room for the largest. */
typedef union Cell { int64_t i; uint64_t u; double d; float f; bool b; union Cell *p; } Cell;
enum { STACK_KEPT = 96 << 10 };                          /* what has to be free on the stack of the computer for one more step */
enum { DEEPEST_CALL = 4000, TRAIL_SHOWN = 32, DEEPEST_TEXT = 64 };

/* how the frame of a function is laid out; made once, and kept in Function.plan */
typedef struct Plan {
    int *at, size;                                        /* where each value is, by its id */
    const Value **owns; int nowns, cap;                   /* the vars that own their lists, to be let go at the end */
    bool lists;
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
/* lists.c */
extern PER_THREAD long long *run_meter;                              /* while compiling: the steps that are left, which lists cost too */
long long run_lists_size(const Type *, const Cell *);     /* how many cells all the lists in a value take */
Cell *run_memory(Cell *had, long long n);                 /* a list with memory of its own: cell 0 says how much fits, then n cells */
void run_memory_free(Cell *);
extern size_t run_most;                                   /* the most bytes that all lists together may take */
Cell *run_aside(Run *, long long n);                      /* for a moment: give r->top back what it was */
Cell *run_take(Run *, long long n, int each);             /* from the list stack; NULL if there is no room */
void run_lists_move(const Type *, Cell *, Cell **to);
void run_own(const Type *, Cell *);                       /* gives every list in it memory of its own */
void run_drop(const Type *, Cell *);
void run_replace(const Type *, const Cell *v, Cell *at);
/* values.c */
const Cell *run_value(Frame *, const Atom *, Cell *room);
Cell *run_reach(Frame *, const Instr *, const Value *, const int *path, int n);      /* a place inside a var */
Cell *run_element(Frame *, const Instr *, const Type *, const Cell *list, const Atom *index);
const Type *run_type_at(const Type *, const int *path, int n);
void run_fixed(Arena *, const Data *, Cell *);            /* from a value of the compiler */
Data *run_kept(Arena *, Type *, const Cell *);            /* and back */
char *run_letters(Arena *, const Cell *);                 /* a Text as C has it */
long long run_as_text(const unsigned char *, long long n, Cell *to);      /* and from bytes that may not be UTF-8 */
/* operations.c, output.c, run.c, to_c.c */
void run_operation(Frame *, const Instr *, Cell *out);
void run_say(Run *, const char *, size_t n);
void run_elsewhere(Frame *, const Instr *, Cell *out);     /* elsewhere.c */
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
