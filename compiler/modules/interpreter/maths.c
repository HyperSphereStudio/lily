/* The same functions for two sizes of numbers: maths.inc is read once for each. */
#include "maths.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* 64 bits, 53 of them for digits */
#define MATHS_BITS 53
#define F double
#define WORD uint64_t
#define N(name) real_##name
#define ROOT sqrt
#define DOWN floor
#define SPLITTER 0x1p27 + 1
#define BIAS 1023
#define TINY 0x1p-28             /* x * x no longer counts beside 1 */
#define SMALL 0x1p-80            /* nor does this, in a pair */
#define EXP_MOST 710
#define EXP_LEAST (-746)
#define GAMMA_MOST 172
#define GAMMA_LEAST (-190)
#define ERFC_MOST 28
#define POW_MOST 0x1p64
#include "maths.inc"
#undef MATHS_BITS
#undef F
#undef WORD
#undef N
#undef ROOT
#undef DOWN
#undef SPLITTER
#undef BIAS
#undef TINY
#undef SMALL
#undef EXP_MOST
#undef EXP_LEAST
#undef GAMMA_MOST
#undef GAMMA_LEAST
#undef ERFC_MOST
#undef POW_MOST

/* 32 bits, 24 of them for digits */
#define MATHS_BITS 24
#define F float
#define WORD uint32_t
#define N(name) single_##name
#define ROOT sqrtf
#define DOWN floorf
#define SPLITTER 0x1p12f + 1
#define BIAS 127
#define TINY 0x1p-13f
#define SMALL 0x1p-50f
#define EXP_MOST 89
#define EXP_LEAST (-105)
#define GAMMA_MOST 36
#define GAMMA_LEAST (-45)
#define ERFC_MOST 11
#define POW_MOST 0x1p32f
#include "maths.inc"
