/* Running Lily from C, and from everything that can call C.

       Lily *l = lily_open("public twice(x: Int) -> Int = 2 * x", "twice.lil");
       LilyValue a[1] = {{.i = 21}}, r;
       if (lily_error(l) || lily_call(l, "twice", a, 1, &r)) puts(lily_error(l)); else printf("%lld\n", (long long)r.i);
       lily_close(l);

   The module export-c writes all of this for you: a header and a C file with one ordinary C function for every public function.
   Link with liblily (-llily -lm, and -lpthread on older systems). Use one thread at a time. */
#ifndef LILY_API
#define LILY_API
#include <stddef.h>
#include <stdint.h>
#if !defined(__cplusplus) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(double) == 8, "Lily's Real has 64 bits, and this compiler makes double smaller; avr-gcc, for one, has -mdouble=64");
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Lily Lily;
/* i: i8 to i64, and Bool as 0 or 1. u: u8 to u64. d: f32 and f64.
   list: a Text or an Array of numbers, as its address and how many; the numbers are as C has them. For a Text, n = -1 means up to the zero byte.
   A type made of numbers is a list of LilyValue, one for each number, in order. */
typedef union LilyValue { int64_t i; uint64_t u; double d; struct { void *at; int64_t n; } list; } LilyValue;
Lily *lily_open(const char *source, const char *name);     /* reads a program. name is what messages call it, and its folder is where it looks for other files */
/* The same in a context: everything that the program can know, its numbers, its libraries and its names, comes from there. NULL or "here"
   is this computer, as Lily finds it when it starts. "gpu" came with Lily, and "mychip.lil" is a file. Or you make one and hand over its text:
       lily_open_in("context board on chip:\n    open memory = 4096\n", source, name)
   All of them are run here. Any number can be open at once */
Lily *lily_open_in(const char *context, const char *source, const char *name);
const char *lily_error(const Lily *);                      /* what went wrong last, or NULL */
int lily_usable(const Lily *);                             /* 0 if the program could not be read, so that nothing can be called */
int lily_run(Lily *);                                      /* runs the program from top to bottom. 0, or 1 if it stopped itself */
/* Calls a public function. 0, or 1 if it stopped itself or failed. A `var` is written back to where it came from.
   Everything is checked first: a number that does not fit its type, a length below 0 or a NULL gives 1 and a message.
   Lists in the result belong to Lily, and stay until the next call. */
int lily_call(Lily *, const char *function, LilyValue *args, int count, LilyValue *result);
void lily_close(Lily *);
/* The most memory that the lists of a program may take, in bytes. Without this it is three quarters of what the computer has. */
void lily_memory(size_t most);
/* A bridge calls one function of another library for Lily: a small function that your C compiler made, with the true types. The
   module export-c writes these too. On a laptop they are not needed. Where nothing can be loaded while a program runs, as on a microchip, they are the way. */
typedef void (*LilyBridge)(LilyValue *values, LilyValue *result);
/* name: "memcpy(Address, Array[u8], u64) -> nothing", or only "memcpy" for every use of it */
void lily_bridge(const char *name, LilyBridge);
void lily_carry(const char *path, const char *text);       /* a file that a program may `use`, from inside your program instead of from the disk */
#ifdef __cplusplus
}
#endif
#endif
