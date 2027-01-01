/* Where C keeps each part of a struct: on this machine, and with what the program asks for.

       type Header where packed:                 no gaps between the fields. packed(2): none wider than 2 bytes
           kind: u8
           length: u32 where bigendian          the high byte first, on every machine; littleendian is the other way.
                                                 On the type, it holds for every number in it
           crc: u32 where at(8)                  8 bytes from the start
           name: Array[u8, 16]                   16 letters inside the struct
       type Block where bytes(64), aligned(16)   the size of the whole, and what its address is a multiple of

   Without any of this, the layout is what the C compiler for this machine would choose. */
#include "ir.h"
#include <stddef.h>
#include <string.h>

#define ALIGNED(t)                                                                                                     \
    (int)offsetof(                                                                                                     \
        struct {                                                                                                       \
            char c;                                                                                                    \
            t x;                                                                                                       \
        },                                                                                                             \
        x)
int core_word_size(int word) {
    return word == BYTES_POINTER ? (int)sizeof(void *) : word == BYTES_LONG ? (int)sizeof(long) : word;
}
static int whole_align(int size) {
    return size == 1 ? 1 : size == 2 ? ALIGNED(int16_t) : size == 4 ? ALIGNED(int32_t) : ALIGNED(int64_t);
}
Layout *core_asked(Arena *a, Type *t) {
    if (t->layout) return t->layout;
    size_t n = (size_t)(t->nfield > 0 ? t->nfield : 0) + 1;
    Layout *k = t->layout = arena_get(a, sizeof *k);
    k->want = arena_get(a, n * sizeof(int));
    k->count = arena_get(a, n * sizeof(int));
    k->order = arena_get(a, n);
    k->at = arena_get(a, n * sizeof(int));
    for (size_t i = 0; i < n; i++) k->want[i] = k->count[i] = -1;
    return k;
}
/* type Long where bytes(long): value: i64. The number is as wide as C has it there */
bool core_narrow(const Type *t) {
    return t->kind == T_STRUCT && t->nfield == 1 && is_int(t->ftype[0]) && t->layout &&
           (t->layout->bytes < 0 || (t->layout->bytes && t->layout->bytes < type_bits(t->ftype[0]) / 8));
}
static bool fits_in(Arena *a, const Type *t, int *size, int *align, const char **wrong) {
    if (t->kind == T_BOOL) *size = *align = 1;
    else if (t->kind == T_F32) *size = 4, *align = ALIGNED(float);
    else if (t->kind == T_F64) *size = 8, *align = ALIGNED(double);
    else if (is_int(t)) *size = type_bits(t) / 8, *align = whole_align(*size);
    else if (t->kind == T_STRUCT && t->nfield > 0 && !t->calls && !t->arrow && !t->loops && !t->stands) {
        const Layout *k = core_layout(a, (Type *)t);
        if (k->wrong) {
            *wrong = k->wrong;
            return false;
        }
        *size = k->size;
        *align = k->align;
    } else {
        *wrong = t == ly_text ? "is Text, which has no fixed size; use Array[u8, 16] for letters inside the struct, or "
                                "Address for a pointer to them"
                 : t->kind == T_ARRAY
                     ? "is a list, so say how many go inside, as in Array[i32, 4], or use Address for a pointer to them"
                     : "is nothing that C could have in a struct";
        return false;
    }
    return true;
}
const Layout *core_layout(Arena *a, Type *t) {
    Layout *k = core_asked(a, t);
    if (k->size || k->wrong) return k;
    int end = 0, most = 1;
    if (core_narrow(t)) {
        k->size = core_word_size(k->bytes);
        if (k->size != 1 && k->size != 2 && k->size != 4 && k->size != 8) {
            k->wrong =
                arena_fmt(a, "%s holds one number, and a number in C has 1, 2, 4 or 8 bytes, not %d", t->name, k->size);
            return k;
        }
        k->align = whole_align(k->size);
        return k;
    }
    for (int i = 0; i < t->nfield; i++) {
        const Type *w = t->ftype[i];
        int size = 0, align = 1;
        const char *wrong = NULL;
        bool list = is_list(w) && k->count[i] >= 0;
        if (!fits_in(a, list ? w->elem : w, &size, &align, &wrong)) {
            k->wrong = strstr(wrong, "the field") == wrong
                           ? wrong
                           : arena_fmt(a, "the field '%s' of %s %s", t->field[i], t->name, wrong);
            return k;
        }
        if (list) {
            if (size && k->count[i] > MOST_BYTES_IN_C / size) {
                k->wrong = arena_fmt(a, "the field '%s' of %s is too large", t->field[i], t->name);
                return k;
            }
            size *= k->count[i];
        }
        if (k->pack && align > k->pack) align = k->pack;
        int at = (end + align - 1) / align * align;
        if (k->want[i] >= 0) {
            if (k->want[i] < end) {
                k->wrong = arena_fmt(a, "the field '%s' of %s cannot be at %d, because what is before it ends at %d",
                                     t->field[i], t->name, k->want[i], end);
                return k;
            }
            at = k->want[i];
            if (at % align) align = 1;
        }
        k->at[i] = at;
        end = at + size;
        if (end > MOST_BYTES_IN_C) {
            k->wrong = arena_fmt(a, "%s is too large", t->name);
            return k;
        }
        if (align > most) most = align;
    }
    if (k->asked_align > most) most = k->asked_align;
    k->align = most;
    int size = (end + most - 1) / most * most, asked = core_word_size(k->bytes);
    if (asked) {
        if (asked < end || asked % most) {
            k->wrong = asked < end
                           ? arena_fmt(a, "%s takes %d bytes, so it does not fit into %d%s", t->name, size, asked,
                                       k->pack == 1 ? "" : "; packed would leave out the gaps")
                           : arena_fmt(a, "%s lies at multiples of %d, so its size has to be one too, and %d is not",
                                       t->name, most, asked);
            return k;
        }
        size = asked;
    }
    k->size = size ? size : 1;
    return k;
}
bool core_in_c(Arena *a, const Type *t, int *size, int *align, const char **wrong) {
    return fits_in(a, t, size, align, wrong);
}
/* the words, as the program would write them */
static void word(Buf *b, int *n, const char *s, int v) {
    buf_fmt(b, *n ? ", " : " where ");
    ++*n;
    buf_fmt(b, v == BYTES_POINTER ? "%s(pointer)" : v == BYTES_LONG ? "%s(long)" : v >= 0 ? "%s(%d)" : "%s", s, v);
}
void core_layout_words(Buf *b, const Type *t, int field) { /* field: -1 for the type itself */
    const Layout *k = t->layout;
    int n = 0;
    if (!k) return;
    if (field < 0) {
        if (k->pack) word(b, &n, "packed", k->pack);
        if (k->bytes) word(b, &n, "bytes", k->bytes);
        if (k->asked_align) word(b, &n, "aligned", k->asked_align);
        return;
    }
    if (k->want[field] >= 0) word(b, &n, "at", k->want[field]);
    if (k->order[field]) word(b, &n, k->order[field] == HIGH_FIRST ? "bigendian" : "littleendian", NO_NUMBER);
}
