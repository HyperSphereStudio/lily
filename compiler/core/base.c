#include "ir.h" /* only to name types in messages */
#include <stdlib.h>
#include <string.h>

typedef struct Chunk {
    struct Chunk *next;
    size_t used, size;
    max_align_t data[];
} Chunk;
struct Arena {
    Chunk *first;
};
size_t arena_live, arena_peak;
PER_THREAD size_t arena_most;
static size_t live(void) { return __atomic_load_n(&arena_live, __ATOMIC_RELAXED); }

/* Who is asked when there is no memory left: whoever runs a program, so that only that program stops. It must not come back. */
PER_THREAD void (*ly_no_memory)(void);
static void *must(void *p) {
    if (!p) {
        void (*ask)(void) = ly_no_memory;
        arena_most = 0;
        ly_no_memory = NULL; /* once; if even the message finds no room, there is nothing left to try */
        if (ask) ask();
        fputs("lily: the computer has run out of memory, so I have to stop here\n", stderr);
        exit(2);
    }
    return p;
}
Arena *arena_new(void) { return must(calloc(1, sizeof(Arena))); }
void arena_free(Arena *a) {
    if (!a) return;
    for (Chunk *c = a->first, *n; c; c = n) {
        n = c->next;
        __atomic_fetch_sub(&arena_live, c->size, __ATOMIC_RELAXED);
        free(c);
    }
    free(a);
}
void *arena_get(Arena *a, size_t size) {
    size_t unit = sizeof(max_align_t);
    if (size > SIZE_MAX / 2) must(NULL);
    size = (size + unit - 1) / unit * unit;
    Chunk *c = a->first;
    if (!c || c->size - c->used < size) {
        size_t room = c ? c->size * 2 : 1024; /* small functions stay small */
        if (room > 65536) room = 65536;
        if (room < size) room = size;
        if (arena_most && live() + room > arena_most) must(NULL);
        c = must(calloc(1, sizeof(Chunk) + room));
        c->size = room;
        c->next = a->first;
        a->first = c;
        size_t now = __atomic_add_fetch(&arena_live, room, __ATOMIC_RELAXED);
        if (now > __atomic_load_n(&arena_peak, __ATOMIC_RELAXED)) __atomic_store_n(&arena_peak, now, __ATOMIC_RELAXED);
    }
    void *p = (char *)c->data + c->used;
    c->used += size;
    return p;
}
size_t arena_size(const Arena *a) {
    size_t n = 0;
    for (const Chunk *c = a->first; c; c = c->next) n += c->size;
    return n;
}
char *arena_text(Arena *a, const char *s, size_t n) {
    char *p = arena_get(a, n + 1);
    memcpy(p, s, n);
    return p;
}
char *arena_fmt(Arena *a, const char *fmt, ...) {
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(NULL, 0, fmt, v);
    va_end(v);
    char *p = arena_get(a, (size_t)n + 1);
    va_start(v, fmt);
    vsnprintf(p, (size_t)n + 1, fmt, v);
    va_end(v);
    return p;
}
void *arena_grow(Arena *a, void *old, int count, int *cap, size_t item) {
    if (*cap > INT32_MAX / 4) must(NULL);
    *cap = *cap ? *cap * 2 : 4;
    void *p = arena_get(a, (size_t)*cap * item);
    if (count) memcpy(p, old, (size_t)count * item);
    return p;
}
void buf_add(Buf *b, const char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        b->cap = (b->len + n + 1) * 2;
        b->data = must(realloc(b->data, b->cap));
    }
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
}
void buf_fmt(Buf *b, const char *fmt, ...) {
    va_list v;
    va_start(v, fmt);
    int n = vsnprintf(NULL, 0, fmt, v);
    va_end(v);
    if (b->len + (size_t)n + 1 > b->cap) {
        b->cap = (b->len + (size_t)n + 1) * 2;
        b->data = must(realloc(b->data, b->cap));
    }
    va_start(v, fmt);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, v);
    va_end(v);
    b->len += (size_t)n;
}
void buf_free(Buf *b) {
    free(b->data);
    *b = (Buf){0};
}

void ly_fail(Ly *ly, int line, int col, const char *fmt, ...) {
    va_list v;
    va_start(v, fmt);
    vsnprintf(ly->error, sizeof ly->error, fmt, v);
    va_end(v);
    ly->line = line;
    ly->col = col;
    longjmp(ly->escape, 1);
}
static void making(const Ly *ly, Buf *out) { /* a mistake inside a general function shows who asked for that copy */
    int k = 0;
    for (const Making *m = ly->making; m; m = m->up, k++) {
        if (k == 4) {
            buf_fmt(out, "  and so on\n");
            return;
        }
        buf_fmt(out, "  in %s(", m->name);
        for (int i = 0; i < m->narg; i++) {
            if (i) buf_fmt(out, ", ");
            core_print_type(out, m->arg[i]);
        }
        buf_fmt(out, "), as called at %s:%d\n", m->file, m->line);
    }
}
/* Messages repeat what somebody else wrote: names, paths, lines of a program. A terminal obeys some characters that nobody can see, so
   those show as ? instead. */
void ly_harmless(char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        uint32_t c;
        int k = utf8_letter((const unsigned char *)s + i, n - i, &c);
        bool bad = !k || (c < 32 && c != '\n' && c != '\t') || c == 127 || (c >= 0x80 && c < 0xA0) || utf8_hidden(c);
        for (int j = 0; bad && j < (k ? k : 1); j++) s[i + (size_t)j] = '?';
        i += (size_t)(k ? k : 1);
    }
}
static void where_it_is(const Ly *ly, Buf *out) {
    if (ly->line) buf_fmt(out, "%s:%d: %s\n", ly->file, ly->line, ly->error);
    else buf_fmt(out, "%s: %s\n", ly->file, ly->error);
    const char *s = ly->src, *end = ly->src + ly->len;
    for (int l = 1; l < ly->line && s < end; s++)
        if (*s == '\n') l++;
    const char *e = s;
    while (e < end && *e != '\n' && *e != '\r') e++;
    if (e == s) return;
    buf_fmt(out, "    ");
    for (const char *p = s; p < e; p++) {
        char c = (unsigned char)*p < 32 ? *p == '\t' ? '\t' : '?' : ly->unsafe_text && (*p & 0x80) ? '?' : *p;
        buf_add(out, &c, 1);
    }
    buf_fmt(out, "\n");
    if (ly->col < 1) {
        making(ly, out);
        return;
    }
    buf_fmt(out, "    ");
    for (const char *p = s; p < s + ly->col - 1 && p < e; p++)
        if ((*p & 0xC0) != 0x80) buf_add(out, *p == '\t' ? "\t" : " ", 1);
    buf_fmt(out, "^\n");
    making(ly, out);
}
void ly_tell(const Ly *ly, Buf *out) {
    size_t before = out->len;
    where_it_is(ly, out); /* a Core error means that lower.c got something wrong, whatever the program says */
    if (!strncmp(ly->error, "Core error", 10))
        buf_fmt(out, "  This one is my mistake, not yours: I got lost while compiling. Please report it, with the "
                     "program if you can share it.\n");
    if (out->data) ly_harmless(out->data + before, out->len - before);
}
void ly_report(const Ly *ly, FILE *out) {
    Buf b = {0};
    ly_tell(ly, &b);
    if (b.len) fwrite(b.data, 1, b.len, out);
    buf_free(&b);
}

int utf8_letter(const unsigned char *s, size_t left, uint32_t *letter) {
    if (!left) return 0;
    *letter = *s;
    if (*s < 0x80) return 1;
    int more = *s >= 0xF0 && *s < 0xF5 ? 3 : *s >= 0xE0 && *s < 0xF0 ? 2 : *s >= 0xC2 && *s < 0xE0 ? 1 : 0;
    if (!more || left <= (size_t)more) return 0;
    uint32_t c = *s & (0x3Fu >> more);
    for (int i = 1; i <= more; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
        c = c << 6 | (s[i] & 0x3F);
    }
    /* written longer than needed, half of a pair, or beyond the last letter there is */
    if ((more == 2 && c < 0x800) || (more == 3 && (c < 0x10000 || c > 0x10FFFF)) || (c >= 0xD800 && c < 0xE000))
        return 0;
    *letter = c;
    return more + 1;
}
/* Characters that nobody can see, or that turn the direction of what follows. They could make code look different from what it is. */
bool utf8_hidden(uint32_t c) {
    static const uint32_t range[][2] = {{0xAD, 0xAD},     {0x34F, 0x34F},     {0x61C, 0x61C},     {0x115F, 0x1160},
                                        {0x17B4, 0x17B5}, {0x180B, 0x180F},   {0x200B, 0x200F},   {0x2028, 0x202E},
                                        {0x2060, 0x206F}, {0x3164, 0x3164},   {0xFEFF, 0xFEFF},   {0xFFA0, 0xFFA0},
                                        {0xFFF0, 0xFFFB}, {0x1BCA0, 0x1BCA3}, {0x1D173, 0x1D17A}, {0xE0000, 0xE0FFF}};
    for (size_t i = 0; i < sizeof range / sizeof *range; i++)
        if (c >= range[i][0] && c <= range[i][1]) return true;
    return false;
}
