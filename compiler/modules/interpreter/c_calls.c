/* Calling a C function that was found while the program runs.

   A C function expects its values in fixed places. The first few are in registers, the fastest memory there is, and the rest lie in
   a row on the stack. Which value goes where is the rule of each machine, not of C. So a call has three steps:

       1. lay out     put every value where this machine's rule says            lay_out()
       2. call        one plain C call that fills all registers and as much     call_it()
                      of the stack as is needed. The function looks only at
                      the places of its own values, so filling more is harmless
       3. pick up     take the result from where the rule puts it               pick_up()

   The C compiler that builds Lily writes the machine code for step 2, so there is no assembly here.

   The rules, for numbers:

                          whole numbers, addresses     real numbers       after the ... of a C function
       Intel/AMD          6 registers                  8 registers        the same
       Windows Intel/AMD  4 registers, shared: the third value is in the  real numbers go where
                          third one, whole or real                        whole ones go
       ARM 64             8 registers                  8 registers        the same
         on a Mac           and on the stack, small values lie close      always on the stack
         on Windows                                                       real ones where whole ones go
       RISC-V 64          8 registers                  8, and then those  real ones where whole ones go
                                                       for whole numbers

   and for structs that are handed over as a whole:

       Intel/AMD          up to 16 bytes: each half in a register, whole or real by what is in it. Larger: a copy on the stack
       Windows Intel/AMD  1, 2, 4 or 8 bytes: as a whole number. Otherwise the address of a copy
       ARM 64             up to four reals of one kind: a register for each. Up to 16 bytes: as whole numbers. Larger: the address
       RISC-V 64          one or two numbers with a real among them: a register for each. Up to 16 bytes: as whole numbers.
                          Larger: the address

   tests/ffi.py tries all of this against real C compilers. Machines that are not here use bridges, see c_libraries.c. */
#include "inside.h"
#include <string.h>

#if !defined(LILY_BRIDGES_ONLY) && (defined(__x86_64__) || defined(__aarch64__) ||                                     \
                                    (defined(__riscv) && __riscv_xlen == 64 && defined(__riscv_float_abi_double)))

typedef uint64_t Whole;
typedef double Real; /* only ever its 64 bits: a small real number is in the lower half */

enum { STACK_PLACES = 32, LARGEST_RESULT = 4096 };
typedef struct Places {
    Whole whole[8];
    Real real[8];
    Whole stack[STACK_PLACES];
    int wholes, reals; /* how many registers are taken */
    size_t stacked;    /* how many bytes of the stack are */
    unsigned shape;    /* Windows on Intel/AMD: bit i says that value i is a real number */
    bool full;         /* there was no room for everything */
} Places;
static Real as_real(Whole bits) {
    Real r;
    memcpy(&r, &bits, 8);
    return r;
}

/* ---- the stack: a row of places with 8 bytes each. On a Mac with ARM, small values share one */
static void onto_stack(Places *p, const void *from, int size, int align, int takes) {
    size_t at = (p->stacked + (size_t)align - 1) / (size_t)align * (size_t)align;
    if (at + (size_t)takes > sizeof p->stack) {
        p->full = true;
        return;
    }
    for (size_t i = (p->stacked + 7) / 8; i < (at + (size_t)takes + 7) / 8; i++) p->stack[i] = 0;
    memcpy((char *)p->stack + at, from, (size_t)size);
    p->stacked = at + (size_t)takes;
}
static inline int up_to_8(int size) { return (size + 7) / 8 * 8; }

/* ---- what differs between machines. Each says: how many registers, where a number goes, where a struct goes, how a result comes.

   How a result comes back: in one register or two, each whole or real, in up to four real ones, or in memory that the caller provides. */
typedef enum {
    ONE_WHOLE,
    ONE_REAL,
    TWO_WHOLE,
    TWO_REAL,
    WHOLE_REAL,
    REAL_WHOLE,
    FOUR_REAL,
    MEMORY_FIRST,
    MEMORY_ASIDE
} Comes;
typedef struct Back {
    Comes comes;
    bool by_part; /* each register holds one number of the struct. Otherwise each holds 8 bytes of it */
} Back;

#if defined(__x86_64__) && defined(_WIN32)
/* ======== Windows, Intel/AMD. Values 0 to 3 have a register each, by their position */
static void put(Places *p, Whole bits, bool real) {
    if (p->wholes < 4) {
        if (real) p->shape |= 1u << p->wholes;
        p->whole[p->wholes++] = bits;
    } else onto_stack(p, &bits, 8, 8, 8);
}
static void put_number(Places *p, const Handed *h, bool after_dots) {
    put(p, h->bits, h->kind == HANDED_REAL && !after_dots);
}
static bool in_a_register(int size) { return size == 1 || size == 2 || size == 4 || size == 8; }
static void put_struct(Places *p, const Handed *h, bool after_dots) {
    (void)after_dots;
    Whole bits = 0;
    if (in_a_register(h->size)) memcpy(&bits, h->at, (size_t)h->size);
    else bits = (Whole)(uintptr_t)h->at;
    put(p, bits, false);
}
static Back struct_back(const Handed *h) { return (Back){in_a_register(h->size) ? ONE_WHOLE : MEMORY_FIRST, false}; }

#elif defined(__x86_64__)
/* ======== Intel/AMD everywhere else */
static void put_number(Places *p, const Handed *h, bool after_dots) {
    (void)after_dots;
    if (h->kind == HANDED_REAL && p->reals < 8) p->real[p->reals++] = as_real(h->bits);
    else if (h->kind == HANDED_WHOLE && p->wholes < 6) p->whole[p->wholes++] = h->bits;
    else onto_stack(p, &h->bits, 8, 8, 8);
}
/* each half of 8 bytes: 'r' if only real numbers are in it, 'w' if not, 0 if nothing is. false: this struct goes through memory */
static bool halves(const Handed *h, char half[2]) {
    half[0] = half[1] = 0;
    if (h->size > 16) return false;
    for (int i = 0; i < h->nparts; i++) {
        const CPart *k = &h->part[i];
        if (k->at % k->size) return false; /* in a packed struct, a number that is not where it would be by itself */
        char *at = &half[k->at / 8];
        *at = k->real && *at != 'w' ? 'r' : 'w';
    }
    return true;
}
static void put_struct(Places *p, const Handed *h, bool after_dots) {
    (void)after_dots;
    char half[2];
    bool small = halves(h, half);
    int wholes = (half[0] == 'w') + (half[1] == 'w'), reals = (half[0] == 'r') + (half[1] == 'r');
    if (!small || p->wholes + wholes > 6 || p->reals + reals > 8) { /* all of it, or nothing */
        onto_stack(p, h->at, h->size, 8, up_to_8(h->size));
        return;
    }
    Whole bits[2] = {0};
    memcpy(bits, h->at, (size_t)h->size);
    for (int i = 0; i < 2; i++) {
        if (half[i] == 'w') p->whole[p->wholes++] = bits[i];
        if (half[i] == 'r') p->real[p->reals++] = as_real(bits[i]);
    }
}
static Back struct_back(const Handed *h) {
    char half[2];
    if (!halves(h, half)) return (Back){MEMORY_FIRST, false};
    bool r = half[0] == 'r';
    if (!half[1]) return (Back){r ? ONE_REAL : ONE_WHOLE, false};
    return (Back){half[1] == 'r' ? (r ? TWO_REAL : WHOLE_REAL) : r ? REAL_WHOLE : TWO_WHOLE, false};
}

#elif defined(__aarch64__)
/* ======== ARM 64 */
#if defined(__APPLE__) || defined(LILY_TEST_AS_MAC)
enum { MAC = 1, WINDOWS = 0 };
#elif defined(_WIN32) || defined(LILY_TEST_AS_WINDOWS)
enum { MAC = 0, WINDOWS = 1 };
#else
enum { MAC = 0, WINDOWS = 0 };
#endif
static void put_number(Places *p, const Handed *h, bool after_dots) {
    bool real = h->kind == HANDED_REAL && !(WINDOWS && p->shape); /* shape: this function has a ... */
    bool registers = !(MAC && after_dots);
    if (registers && real && p->reals < 8) p->real[p->reals++] = as_real(h->bits);
    else if (registers && !real && p->wholes < 8) p->whole[p->wholes++] = h->bits;
    else if (MAC && !after_dots) onto_stack(p, &h->bits, h->size, h->size, h->size);
    else onto_stack(p, &h->bits, 8, 8, 8);
}
static bool same_reals(const Handed *h) { /* one to four reals of one kind, and nothing else */
    if (h->nparts < 1 || h->nparts > 4 || h->size != h->nparts * h->part[0].size) return false;
    for (int i = 0; i < h->nparts; i++)
        if (!h->part[i].real || h->part[i].size != h->part[0].size) return false;
    return true;
}
static void put_struct(Places *p, const Handed *h, bool after_dots) {
    bool reals = same_reals(h) && !(WINDOWS && p->shape), registers = !(MAC && after_dots);
    if (reals) {
        if (registers && p->reals + h->nparts <= 8) {
            for (int i = 0; i < h->nparts; i++) {
                Whole bits = 0;
                memcpy(&bits, h->at + h->part[i].at, (size_t)h->part[i].size);
                p->real[p->reals++] = as_real(bits);
            }
            return;
        }
        if (registers) p->reals = 8; /* what comes later does not go back to a register that is still free */
        if (MAC && !after_dots) onto_stack(p, h->at, h->size, h->part[0].size, h->size);
        else onto_stack(p, h->at, h->size, 8, up_to_8(h->size));
        return;
    }
    if (h->size > 16) {
        Handed address = {.kind = HANDED_WHOLE, .size = 8, .bits = (Whole)(uintptr_t)h->at};
        put_number(p, &address, after_dots);
        return;
    }
    int n = up_to_8(h->size) / 8;
    Whole bits[2] = {0};
    memcpy(bits, h->at, (size_t)h->size);
    if (registers && p->wholes + n <= 8) {
        for (int i = 0; i < n; i++) p->whole[p->wholes++] = bits[i];
        return;
    }
    if (WINDOWS && p->shape) { /* here a struct may be half in a register and half on the stack */
        for (int i = 0; i < n; i++)
            if (p->wholes < 8) p->whole[p->wholes++] = bits[i];
            else onto_stack(p, &bits[i], 8, 8, 8);
        return;
    }
    if (registers) p->wholes = 8;
    onto_stack(p, bits, 8 * n, 8, 8 * n);
}
static Back struct_back(const Handed *h) {
    if (same_reals(h)) return (Back){FOUR_REAL, true};
    return (Back){h->size > 16 ? MEMORY_ASIDE : h->size > 8 ? TWO_WHOLE : ONE_WHOLE, false};
}

#else
/* ======== RISC-V 64 */
static Whole in_real_register(Whole bits, int size) { return size == 4 ? bits | 0xFFFFFFFF00000000u : bits; }
static Whole in_whole_register(Whole bits, int size) {
    return size == 4 ? c_widen(bits, 32) : bits;
} /* unsigned ones too */
static void put_whole(Places *p, Whole bits) {
    if (p->wholes < 8) p->whole[p->wholes++] = bits;
    else onto_stack(p, &bits, 8, 8, 8);
}
static void put_number(Places *p, const Handed *h, bool after_dots) {
    if (h->kind == HANDED_REAL && !after_dots && p->reals < 8)
        p->real[p->reals++] = as_real(in_real_register(h->bits, h->size));
    else put_whole(p, h->kind == HANDED_REAL ? h->bits : in_whole_register(h->bits, h->size));
}
static bool each_its_own(const Handed *h) { /* one or two numbers, and a real one among them */
    return h->size <= 16 &&
           ((h->nparts == 1 && h->part[0].real) || (h->nparts == 2 && (h->part[0].real || h->part[1].real)));
}
static void put_struct(Places *p, const Handed *h, bool after_dots) {
    int reals = 0;
    for (int i = 0; i < h->nparts && i < 2; i++) reals += h->part[i].real;
    if (each_its_own(h) && !after_dots && p->reals + reals <= 8 && p->wholes + h->nparts - reals <= 8) {
        for (int i = 0; i < h->nparts; i++) {
            const CPart *k = &h->part[i];
            Whole bits = 0;
            memcpy(&bits, h->at + k->at, (size_t)k->size);
            if (k->real) p->real[p->reals++] = as_real(in_real_register(bits, k->size));
            else p->whole[p->wholes++] = in_whole_register(bits, k->size);
        }
        return;
    }
    if (h->size > 16) {
        put_whole(p, (Whole)(uintptr_t)h->at);
        return;
    }
    Whole bits[2] = {0};
    memcpy(bits, h->at, (size_t)h->size);
    for (int i = 0; i < up_to_8(h->size) / 8; i++)
        put_whole(p, bits[i]); /* it may be half in a register, half on the stack */
}
static Back struct_back(const Handed *h) {
    if (!each_its_own(h)) return (Back){h->size > 16 ? MEMORY_FIRST : h->size > 8 ? TWO_WHOLE : ONE_WHOLE, false};
    bool first = h->part[0].real;
    if (h->nparts == 1) return (Back){ONE_REAL, true};
    return (Back){h->part[1].real ? (first ? TWO_REAL : WHOLE_REAL) : REAL_WHOLE, true};
}
#endif

/* ---- step 1 */
static void lay_out(Places *p, const Handed *v, int n, int before_dots, void *result) {
    p->wholes = p->reals = 0;
    p->stacked = 0;
    p->full = false;
    p->shape = 0;
    memset(p->whole, 0, sizeof p->whole);
    memset(p->real, 0, sizeof p->real);
#if defined(__aarch64__)
    p->shape = before_dots < n;
#endif
    if (result) p->whole[p->wholes++] = (Whole)(uintptr_t)result; /* where the function should leave a large result */
    for (int i = 0; i < n; i++) (v[i].kind == HANDED_STRUCT ? put_struct : put_number)(p, &v[i], i >= before_dots);
}

/* ---- step 2. The stack is filled with 0, 4, 12 or 32 places, the first of these that is enough: most calls need none.

   Every function is called as if it had a ... in C. That changes nothing about the places, and it is what makes functions that
   really have one, such as printf, work: on Intel/AMD they are told how many real numbers there are. */
#define S4 , p->stack[0], p->stack[1], p->stack[2], p->stack[3]
#define S12 S4, p->stack[4], p->stack[5], p->stack[6], p->stack[7], p->stack[8], p->stack[9], p->stack[10], p->stack[11]
#define S32                                                                                                            \
    S12, p->stack[12], p->stack[13], p->stack[14], p->stack[15], p->stack[16], p->stack[17], p->stack[18],             \
        p->stack[19], p->stack[20], p->stack[21], p->stack[22], p->stack[23], p->stack[24], p->stack[25],              \
        p->stack[26], p->stack[27], p->stack[28], p->stack[29], p->stack[30], p->stack[31]
#define WITH_ENOUGH_STACK(CALL)                                                                                        \
    if (p->stacked == 0)                                                                                               \
    CALL() else if (p->stacked <= 4 * 8) CALL(S4) else if (p->stacked <= 12 * 8) CALL(S12) else CALL(S32)

#if defined(__x86_64__) && defined(_WIN32)
/* Here the type of each of the first four values has to be right, so there is one call for each of the 16 ways */
#define W(i) p->whole[i]
#define R(i) as_real(p->whole[i])
#define ONE_WAY(n, T0, T1, T2, T3, A0, A1, A2, A3, ...)                                                                \
    case n: back = ((RESULT(*)(T0, T1, T2, T3, ...))f)(A0(0), A1(1), A2(2), A3(3) __VA_ARGS__); break;
#define ALL_WAYS(...)                                                                                                  \
    {                                                                                                                  \
        switch (p->shape) {                                                                                            \
            ONE_WAY(0, Whole, Whole, Whole, Whole, W, W, W, W, __VA_ARGS__)                                            \
            ONE_WAY(1, Real, Whole, Whole, Whole, R, W, W, W, __VA_ARGS__)                                             \
            ONE_WAY(2, Whole, Real, Whole, Whole, W, R, W, W, __VA_ARGS__)                                             \
            ONE_WAY(3, Real, Real, Whole, Whole, R, R, W, W, __VA_ARGS__)                                              \
            ONE_WAY(4, Whole, Whole, Real, Whole, W, W, R, W, __VA_ARGS__)                                             \
            ONE_WAY(5, Real, Whole, Real, Whole, R, W, R, W, __VA_ARGS__)                                              \
            ONE_WAY(6, Whole, Real, Real, Whole, W, R, R, W, __VA_ARGS__)                                              \
            ONE_WAY(7, Real, Real, Real, Whole, R, R, R, W, __VA_ARGS__)                                               \
            ONE_WAY(8, Whole, Whole, Whole, Real, W, W, W, R, __VA_ARGS__)                                             \
            ONE_WAY(9, Real, Whole, Whole, Real, R, W, W, R, __VA_ARGS__)                                              \
            ONE_WAY(10, Whole, Real, Whole, Real, W, R, W, R, __VA_ARGS__)                                             \
            ONE_WAY(11, Real, Real, Whole, Real, R, R, W, R, __VA_ARGS__)                                              \
            ONE_WAY(12, Whole, Whole, Real, Real, W, W, R, R, __VA_ARGS__)                                             \
            ONE_WAY(13, Real, Whole, Real, Real, R, W, R, R, __VA_ARGS__)                                              \
            ONE_WAY(14, Whole, Real, Real, Real, W, R, R, R, __VA_ARGS__)                                              \
            ONE_WAY(15, Real, Real, Real, Real, R, R, R, R, __VA_ARGS__)                                               \
        }                                                                                                              \
    }
#define CALL_FOR(T, name)                                                                                              \
    static void name(void *f, const Places *p, void *to, size_t size) {                                                \
        typedef T RESULT;                                                                                              \
        RESULT back = {0};                                                                                             \
        WITH_ENOUGH_STACK(ALL_WAYS)                                                                                    \
        memcpy(to, &back, size);                                                                                       \
    }
#else
#ifdef __x86_64__
#define WHOLE_TYPES Whole, Whole, Whole, Whole, Whole, Whole
#define WHOLE_REGISTERS p->whole[0], p->whole[1], p->whole[2], p->whole[3], p->whole[4], p->whole[5]
#else
#define WHOLE_TYPES Whole, Whole, Whole, Whole, Whole, Whole, Whole, Whole
#define WHOLE_REGISTERS                                                                                                \
    p->whole[0], p->whole[1], p->whole[2], p->whole[3], p->whole[4], p->whole[5], p->whole[6], p->whole[7]
#endif
#define REAL_TYPES Real, Real, Real, Real, Real, Real, Real, Real
#define REAL_REGISTERS p->real[0], p->real[1], p->real[2], p->real[3], p->real[4], p->real[5], p->real[6], p->real[7]
#define ONE_CALL(...)                                                                                                  \
    { back = ((RESULT(*)(WHOLE_TYPES, REAL_TYPES, ...))f)(WHOLE_REGISTERS, REAL_REGISTERS __VA_ARGS__); }
#define CALL_FOR(T, name)                                                                                              \
    static void name(void *f, const Places *p, void *to, size_t size) {                                                \
        typedef T RESULT;                                                                                              \
        RESULT back;                                                                                                   \
        WITH_ENOUGH_STACK(ONE_CALL)                                                                                    \
        memcpy(to, &back, size);                                                                                       \
    }
#endif
/* One function for each way a result comes back. C does the right thing if it is told the right type. */
CALL_FOR(Whole, call_for_whole)
CALL_FOR(Real, call_for_real)
#if !(defined(__x86_64__) && defined(_WIN32))
typedef struct {
    Whole a, b;
} TwoWhole;
typedef struct {
    Real a, b;
} TwoReal;
typedef struct {
    Whole a;
    Real b;
} WholeReal;
typedef struct {
    Real a;
    Whole b;
} RealWhole;
typedef struct {
    Real a[4];
} FourReal;
typedef struct {
    char a[LARGEST_RESULT];
} Memory;
CALL_FOR(TwoWhole, call_for_two_whole)
#ifndef __aarch64__
CALL_FOR(TwoReal, call_for_two_real)
CALL_FOR(WholeReal, call_for_whole_real)
CALL_FOR(RealWhole, call_for_real_whole)
#else
CALL_FOR(FourReal, call_for_four_real)
CALL_FOR(Memory, call_for_memory) /* ARM has a register of its own for the address of a large result */
#endif
#endif
static void call_it(void *f, const Places *p, Comes comes, void *to, size_t size) {
    switch (comes) {
    case ONE_REAL: call_for_real(f, p, to, 8); break;
#if !(defined(__x86_64__) && defined(_WIN32))
    case TWO_WHOLE: call_for_two_whole(f, p, to, 16); break;
#ifndef __aarch64__
    case TWO_REAL: call_for_two_real(f, p, to, 16); break;
    case WHOLE_REAL: call_for_whole_real(f, p, to, 16); break;
    case REAL_WHOLE: call_for_real_whole(f, p, to, 16); break;
#else
    case FOUR_REAL: call_for_four_real(f, p, to, 32); break;
    case MEMORY_ASIDE: call_for_memory(f, p, to, size); break;
#endif
#endif
    default: call_for_whole(f, p, to, 8); break;
    }
    (void)size;
}

/* ---- step 3 */
static void pick_up(const Handed *result, Back back, const Whole *got) {
    if (back.by_part)
        for (int i = 0; i < result->nparts; i++)
            memcpy(result->at + result->part[i].at, &got[i], (size_t)result->part[i].size);
    else memcpy(result->at, got, (size_t)result->size);
}
const bool c_direct = true;
const char *c_call(void *f, const Handed *v, int n, int before_dots, Handed *result) {
    Back back = {result->kind == HANDED_REAL ? ONE_REAL : ONE_WHOLE, false};
    if (result->kind == HANDED_STRUCT) back = struct_back(result);
    if (back.comes == MEMORY_ASIDE && result->size > LARGEST_RESULT)
        return "gives back a struct that is too large; 4096 bytes is the most";
    for (int i = -1; i < n; i++) {
        const Handed *h = i < 0 ? result : &v[i];
        if (h->kind == HANDED_STRUCT && h->align > 8)
            return "hands over a struct with aligned(16) or more, which needs a bridge; an address of it works";
    }
    Places places;
    lay_out(&places, v, n, before_dots, back.comes == MEMORY_FIRST ? result->at : NULL);
    if (places.full) return "needs more than 256 bytes of values on the stack; hand over an address instead";
    if (back.comes == MEMORY_ASIDE) {
        call_it(f, &places, back.comes, result->at, (size_t)result->size);
        return NULL;
    }
    Whole got[4] = {0};
    call_it(f, &places, back.comes, got, sizeof got);
    if (result->kind == HANDED_STRUCT) {
        if (back.comes != MEMORY_FIRST) pick_up(result, back, got);
    } else result->bits = got[0];
    return NULL;
}
#else
const bool c_direct = false;
const char *c_call(void *f, const Handed *v, int n, int before_dots, Handed *result) {
    (void)f;
    (void)v;
    (void)n;
    (void)before_dots;
    (void)result;
    return "needs a bridge on this machine";
}
#endif
