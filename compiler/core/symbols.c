/* Symbols. A name is kept once, however often a program uses it, and everybody who means that name has the same address. So two names
   are equal exactly if their addresses are, and nobody has to go through the letters. A file with a thousand uses of `size` holds one.

   Each symbol also has a number, counted from 0, so that a table about names is a plain list: what `area` means is at place number(area).

   The names of the source are shared by every compiler that works on it, so nobody may add to them once it has been read. Each compiler
   has a table of its own on top, for the names that only it makes up. Its numbers go on where those of the source end. */
#include "syntax.h"
#include <string.h>

struct Symbols {
    Arena *keep; /* where the first one went, which lasts as long as the program */
    Symbol *at;
    unsigned cap, n, first;
    const Symbols *under; /* never changed from here */
};
static unsigned mixed(const char *s, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h ^ h >> 15;
}
static Symbol *look(const Symbols *t, const char *s, size_t n, unsigned h) { /* its place, or the free one where it would go */
    unsigned k = h & (t->cap - 1);
    for (Symbol *e; (e = &t->at[k])->text; k = (k + 1) & (t->cap - 1))
        if (e->hash == h && (e->text == s || (!strncmp(e->text, s, n) && !e->text[n]))) return e;
    return &t->at[k];
}
Symbols *symbols_over(Arena *keep, const Symbols *under) {
    Symbols *t = arena_get(keep, sizeof *t);
    t->keep = keep;
    t->under = under;
    t->first = under ? under->first + under->n : 0;
    return t;
}
Symbol *symbol_entry(Ly *ly, const char *s, size_t n) {
    if (!ly->symbols) ly->symbols = symbols_over(ly->arena, NULL);
    Symbols *t = ly->symbols;
    const unsigned h = mixed(s, n);
    for (const Symbols *u = t->under; u; u = u->under) {
        Symbol *e = look(u, s, n, h);
        if (e->text) return e;
    }
    if (2 * t->n >= t->cap) { /* never more than half full */
        Symbol *was = t->at;
        unsigned cap = t->cap;
        t->cap = cap ? 2 * cap : 256;
        t->at = arena_get(t->keep, t->cap * sizeof *t->at);
        for (unsigned i = 0; i < cap; i++)
            if (was[i].text) {
                unsigned k = was[i].hash & (t->cap - 1);
                while (t->at[k].text) k = (k + 1) & (t->cap - 1);
                t->at[k] = was[i];
            }
    }
    Symbol *e = look(t, s, n, h);
    if (!e->text) *e = (Symbol){arena_text(t->keep, s, n), h, (int)(t->first + t->n++), 0, 0};
    return e;
}
const char *symbol(Ly *ly, const char *s) { return symbol_entry(ly, s, strlen(s))->text; }
int symbol_number(Ly *ly, const char *s) { return symbol_entry(ly, s, strlen(s))->number; }
