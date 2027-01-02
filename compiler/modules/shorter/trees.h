/* Looking at syntax trees and writing parts of them again, for `lily shorter` and `lily longer`. */
#ifndef LILY_TREES_H
#define LILY_TREES_H
#include "../../core/module.h"
#include <ctype.h>
#include <string.h>

typedef struct { Ly *ly; Buf *out; const Node *all; const char *within; } Tips; /* within: the statement, if other things stand before it in its line */

/* ---- looking at trees */
static inline bool is(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static inline bool name(const Node *n) { return n && n->kind == N_NAME; }
static inline bool named(const Node *n, const char *s) { return name(n) && is(n->kid[0]->text, s); }
static inline const char *word(const Node *n) { return n->kid[0]->text; }
static inline bool same(const Node *a, const Node *b) {
    if (a->kind != b->kind || a->n != b->n || (a->kind == N_STR && !is(a->text, b->text))) return false;
    for (int i = 0; i < a->n; i++)
        if (!same(a->kid[i], b->kid[i])) return false;
    return true;
}
enum { HIDDEN = 1000 };
static inline bool part_of_name(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c > 127; }
static inline bool mentions(const char *t, const char *s) { /* does this word stand in there, and not only its letters? */
    for (const char *at = t; *s && (at = strstr(at, s)); at++)
        if ((at == t || !part_of_name(at[-1])) && !part_of_name(at[strlen(s)])) return true;
    return false;
}
static inline int uses(const Node *n, const char *s) { /* how often a name stands in there. In "{s}" it is used too, but not as a node */
    if (!n) return 0;
    if (n->kind == N_NAME) return is(word(n), s);
    if (n->kind == N_TEXT) return strchr(word(n), '{') && mentions(word(n), s) ? HIDDEN : 0;
    int k = 0;
    for (int i = 0; i < n->n; i++) k += uses(n->kid[i], s);
    return k;
}
static inline bool holds(const Node *n, NodeKind k) {
    if (n->kind == k) return true;
    for (int i = 0; i < n->n; i++)
        if (holds(n->kid[i], k)) return true;
    return false;
}
static inline int last_line(const Node *n) {
    int k = n->line;
    for (int i = 0; i < n->n; i++) {
        int j = last_line(n->kid[i]);
        if (j > k) k = j;
    }
    return k;
}
static inline const Node *only(const Node *block) { return block && block->kind == N_BLOCK && block->kid[0]->n == 1 ? block->kid[0]->kid[0] : NULL; }
static inline const Node *given(const Node *s) { return s && s->kind == N_RETURN && s->n && s->kid[0]->kind != N_NONE ? s->kid[0] : NULL; }
static inline int yesno(const Node *s) { /* return true, or true as the last value: 1. The same with false: 0. Else -1 */
    const Node *v = s && s->kind == N_EXPR ? s->kid[0] : given(s);
    return named(v, "true") ? 1 : named(v, "false") ? 0 : -1;
}
/* for x in xs: one statement */
typedef struct { const Node *x, *xs, *what; } Loop;
static inline bool plain_loop(const Node *s, Loop *l) {
    if (s && s->kind == N_EXPR) s = s->kid[0];
    if (!s || s->kind != N_FOR || s->kid[0]->n != 1 || s->kid[2]->n) return false;
    const Node *g = s->kid[0]->kid[0];
    if (g->kid[0]->n != 1 || !name(g->kid[0]->kid[0]) || g->kid[1]->kind == N_NONE) return false;
    *l = (Loop){g->kid[0]->kid[0], g->kid[1], only(s->kid[1])};
    return l->what != NULL;
}
static inline const Node *one_if(const Node *s, const Node **then) { /* if c: one statement. Gives c */
    if (s && s->kind == N_EXPR) s = s->kid[0];
    if (!s || s->kind != N_IF || s->kid[0]->n != 1 || s->kid[1]->kind != N_NONE) return NULL;
    *then = only(s->kid[0]->kid[0]->kid[1]);
    return *then ? s->kid[0]->kid[0]->kid[0] : NULL;
}
static inline const Node *call_of(const Node *n, const char *f, int k) {
    if (n && n->kind == N_EXPR) n = n->kid[0];
    return n && n->kind == N_CALL && n->kid[1]->n == k && (!f || named(n->kid[0], f)) ? n->kid[1] : NULL;
}

/* ---- writing */
static inline const char *text(const Tips *t, const Node *n) {
    Buf b = {0};
    node_show(&b, n);
    const char *s = arena_text(t->ly->arena, b.data ? b.data : "", b.len);
    buf_free(&b);
    return strstr(s, " ...") || strstr(s, "several lines") || strstr(s, "; ") ? NULL : s; /* not in one line */
}
static inline const char *line_at(const Tips *t, int line, size_t *n) {
    const char *s = t->ly->src, *end = s + t->ly->len;
    for (; --line && (s = memchr(s, '\n', (size_t)(end - s))); s++) {}
    if (!s) return *n = 0, "";
    const char *e = memchr(s, '\n', (size_t)(end - s));
    *n = (size_t)((e ? e : end) - s);
    return s;
}
static inline Node *new(const Tips *t, NodeKind k, const Node *a, const Node *b) { return node_new(t->ly, k, a->line, a->col, b ? 2 : 1, (Node *)a, (Node *)b); }
#endif
