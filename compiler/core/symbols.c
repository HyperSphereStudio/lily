/* Symbols. A name is kept once, however often a program uses it, and everybody who means that name has the same address. So two names
   are equal exactly if their addresses are, and nobody has to go through the letters. A file with a thousand uses of `size` holds one.

   Each symbol also has a number, counted from 0, so that a table about names is a plain list: what `area` means is at place number(area). */
#include "syntax.h"
#include <string.h>

struct Symbols {
    Arena *keep; /* where the first one went, which lasts as long as the program */
    Symbol *at;
    unsigned cap, n;
};
static unsigned mixed(const char *s, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h ^ h >> 15;
}
Symbol *symbol_entry(Ly *ly, const char *s, size_t n) {
    Symbols *t = ly->symbols;
    if (!t) {
        t = ly->symbols = arena_get(ly->arena, sizeof *t);
        t->keep = ly->arena;
    }
    if (2 * t->n >= t->cap) { /* never more than half full */
        Symbol *was = t->at;
        unsigned cap = t->cap;
        t->cap = cap ? 2 * cap : 1024;
        t->at = arena_get(t->keep, t->cap * sizeof *t->at);
        for (unsigned i = 0; i < cap; i++)
            if (was[i].text) {
                unsigned k = was[i].hash & (t->cap - 1);
                while (t->at[k].text) k = (k + 1) & (t->cap - 1);
                t->at[k] = was[i];
            }
    }
    unsigned h = mixed(s, n), k = h & (t->cap - 1);
    for (Symbol *e; (e = &t->at[k])->text; k = (k + 1) & (t->cap - 1))
        if (e->hash == h && (e->text == s || (!strncmp(e->text, s, n) && !e->text[n]))) return e;
    t->at[k] = (Symbol){arena_text(t->keep, s, n), h, (int)t->n++, 0, 0};
    return &t->at[k];
}
const char *symbol(Ly *ly, const char *s) { return symbol_entry(ly, s, strlen(s))->text; }
int symbol_number(Ly *ly, const char *s) { return symbol_entry(ly, s, strlen(s))->number; }
