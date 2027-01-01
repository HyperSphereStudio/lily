/* The machines Lily knows. To add one, add a line; tests/targets.py compares the sizes with those of a C compiler for it.

   Computers all have the same Int and Real, so that a program does the same on each of them. A GPU and a small chip are slow with
   numbers of 64 bits, or do not have them, so there Int and Real have 32. A program that needs 64 everywhere says i64 and f64. */
#include "target.h"
#include "ir.h"
#include "system.h"

static const Target known[] = {
    {"linux-x64", "Linux on Intel or AMD", "linux", T_I64, T_F64, 8, 8, 8, false},
    {"linux-x86", "Linux on Intel, 32 bits", "linux", T_I64, T_F64, 4, 4, 4, false},
    {"linux-arm64", "Linux on ARM", "linux", T_I64, T_F64, 8, 8, 8, false},
    {"linux-s390x", "Linux on IBM Z, high byte first", "linux", T_I64, T_F64, 8, 8, 8, true},
    {"macos-arm64", "a Mac", "macos", T_I64, T_F64, 8, 8, 8, false},
    {"windows-x64", "Windows on Intel or AMD", "windows", T_I64, T_F64, 8, 4, 8, false},
    {"gpu", "a graphics processor", "bare", T_I32, T_F32, 8, 8, 8, false},
    {"cortex-m", "a 32-bit ARM chip", "bare", T_I32, T_F32, 4, 4, 8, false},
    {"msp430", "a 16-bit chip", "bare", T_I32, T_F32, 2, 4, 2, false},
    {"avr", "an 8-bit chip", "bare", T_I32, T_F32, 2, 4, 1, false},
};
#define ALIGNED(t)                                                                                                     \
    (int)offsetof(                                                                                                     \
        struct {                                                                                                       \
            char c;                                                                                                    \
            t x;                                                                                                       \
        },                                                                                                             \
        x)
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define HIGH true
#else
#define HIGH false
#endif
static const Target here = {
    .name = "here",
    .about = "this computer",
    .whole = T_I64,
    .real = T_F64,
    .pointer = sizeof(void *),
    .longs = sizeof(long),
    .align = ALIGNED(int64_t),
    .high_first = HIGH,
};
const Target *ly_target = &here;
const Target *target_here(void) { return &here; }
const Target *target_named(const char *s, size_t n) {
    if (n == strlen(here.name) && !memcmp(here.name, s, n)) return &here;
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (strlen(known[i].name) == n && !memcmp(known[i].name, s, n)) return &known[i];
    return NULL;
}
void target_names(Buf *b) {
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) buf_fmt(b, "  %-12s %s\n", known[i].name, known[i].about);
}
