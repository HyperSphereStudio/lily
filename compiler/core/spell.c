/* The same program in the other form: the short one from the usual one, and back. Both are the same words in the same order, so nothing is
   understood here, only written: what ly_lex gives for one form goes out in the other, and is then read again to see that it is the same.

   The short form     if a {b; c} el {d}     puts a block in braces, its steps behind each other with ';', and leaves out every space that it
   can. Where that makes a line too long, each step has a line of its own. Remarks stay, and so do empty lines. */
#include "syntax.h"
#include <string.h>

enum { WIDE = 100 };
typedef struct {
    const Tok *t; /* or a remark: */
    const char *remark;
    int n;
    bool own, blank, broken; /* on a line of its own; after an empty line; after the end of a line, though the step goes on */
} Piece;
typedef struct {
    Ly *ly;
    bool brief;
    Piece *at;
    int n, cap;
    Buf *out;
} Speller;

/* ---- the words, and the remarks between them, where they belong */
static void piece(Speller *s, Piece p) { PUSH(s->ly->arena, s->at, s->n, s->cap, p); }
static void gather(Speller *s, const Tok *t, int count, bool from_brief) {
    const char *src = s->ly->src, *const end = src + s->ly->len;
    int *level = NULL, nl = 0, cl = 0;
    PUSH(s->ly->arena, level, nl, cl, 0);
    const char **line = NULL;
    int lines = 0, room = 0;
    PUSH(s->ly->arena, line, lines, room, src);
    for (const char *c = src; c < end; c++)
        if (*c == '\n') PUSH(s->ly->arena, line, lines, room, c + 1);
    const char *c = src;
    for (int i = 0; i < count;) {
        int next = i;
        while (next < count && !t[next].n) next++; /* those without a letter in the source come from how it is laid out */
        const char *const to = next < count ? line[t[next].line - 1] + t[next].col - 1 : end;
        int ends = 0;
        bool fresh = c == src, blank = false, broken = false;
        for (; c < to; c++) {
            if (*c == '\n') {
                blank |= fresh && ends > 0;
                ends++;
                fresh = broken = true;
            } else if (*c == '}') {
                while (i < next && t[i].kind != K_DEDENT) piece(s, (Piece){.t = &t[i++]});
                if (i < next) piece(s, (Piece){.t = &t[i++]});
                fresh = false;
            } else if (*c == '#') {
                const char *stop = memchr(c, '\n', (size_t)(to - c));
                if (!stop) stop = to;
                while (stop > c && (stop[-1] == '\r' || stop[-1] == ' ')) stop--;
                if (fresh) { /* it belongs to the block it stands in */
                    const char *begin = c;
                    while (begin > src && begin[-1] != '\n') begin--;
                    while (i < next && (t[i].kind == K_NL || t[i].kind == K_INDENT || (t[i].kind == K_DEDENT && !from_brief && level[nl - 1] > c - begin))) {
                        if (t[i].kind == K_INDENT) PUSH(s->ly->arena, level, nl, cl, t[i].col - 1);
                        if (t[i].kind == K_DEDENT) nl--;
                        piece(s, (Piece){.t = &t[i++]});
                    }
                }
                piece(s, (Piece){.remark = c, .n = (int)(stop - c), .own = fresh, .blank = blank});
                blank = false;
                c = stop - 1;
                fresh = false;
            } else if (*c != ' ' && *c != '\t' && *c != '\r') fresh = false;
        }
        for (; i < next; i++) {
            if (t[i].kind == K_INDENT) PUSH(s->ly->arena, level, nl, cl, t[i].col - 1);
            if (t[i].kind == K_DEDENT && !from_brief) nl--;
            broken &= t[i].kind == K_GAP;
            piece(s, (Piece){.t = &t[i]});
        }
        if (next < count) piece(s, (Piece){.t = &t[next], .blank = blank, .broken = broken});
        i = next + 1;
        if (next < count) c = to + t[next].wide;
    }
}

/* ---- what goes between two words */
static bool is(const Tok *t, const char *s) { return t && t->n && !strcmp(t->text, s); }
static bool one_of(const Tok *t, const char *signs) { return t && t->kind == K_OP && t->n == 1 && strchr(signs, *t->text); }
static const char *spelled(const Speller *s, const Tok *t) {
    const char *b = s->brief && t->kind == K_WORD ? ly_brief_word(t->text) : NULL;
    return b ? b : t->text;
}
static bool grows(const char *a, const char *b) { /* would these two signs be read as others? */
    static const char *const signs[] = {"...", "..<", "..", ".==", ".=", ".!=", ".<=", ".>=", ".<", ".>", ".%", "|>", "=>", "->", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", ".*", "./", ".+", ".-", ".^", ".+=", ".-=", ".*=", "./="};
    const size_t n = strlen(a), m = strlen(b);
    if (!strcmp(a, "-") && *b == '-') return true; /* x- -1 is easier to read than x--1 */
    for (size_t i = 0; i < sizeof signs / sizeof *signs; i++) {
        const size_t k = strlen(signs[i]);
        if (k > n && k <= n + m && !memcmp(signs[i], a, n) && !memcmp(signs[i] + n, b, k - n)) return true;
    }
    return false;
}
static bool value_ends(const Tok *t, const Tok *before) {
    if (!t) return false;
    if (t->kind == K_WORD) return is(before, ".");
    if (t->kind == K_NAME) return strcmp(t->text, "by") != 0;
    return t->kind == K_NUM || t->kind == K_STR || one_of(t, ")]?'");
}
static bool spaced(const Speller *s, const Tok *first, const Tok *a, const Tok *b, bool matrix) {
    if (!a) return false;
    const char *x = spelled(s, a), *y = spelled(s, b);
    if (s->brief) {
        const bool signs = (a->kind == K_WORD && strchr("&|!", *x)) || a->kind == K_OP, sign = b->kind == K_OP || strchr("&|!", *y);
        return signs || sign ? signs && sign && grows(x, y) : true;
    }
    const bool after = value_ends(a, first), unary = a->kind == K_OP && !value_ends(first, NULL);
    if (one_of(b, ")],?'") || (b->kind == K_OP && *b->text == ';')) return false;
    if (one_of(a, "([")) return false;
    if (one_of(a, ",") || (a->kind == K_OP && *a->text == ';')) return true;
    if (one_of(a, "@$.") || (one_of(a, "-") && unary && !(first && is(first, ".")))) return false;
    if (one_of(b, ":")) return false;
    if (one_of(a, ":")) return true;
    static const char *const tight[] = {"^", ".^", "..", "..<", "..."};
    for (int i = 0; i < 5; i++) {
        if (is(a, tight[i])) return false;
        if (is(b, tight[i])) return !after;
    }
    if (one_of(b, "(["))
        return !(after || is(a, "quote")) || (is(a, "all") && is(first, "for")) || (one_of(b, "[") && a->kind == K_NUM && !matrix);
    if (one_of(b, ".")) return !after;
    return true;
}

/* ---- writing */
static const char margin[] = "                                                                                                    ";
static void line_end(Speller *s, int depth) {
    depth *= s->brief ? 1 : 4;
    buf_fmt(s->out, "\n%.*s", depth < (int)sizeof margin ? depth : (int)sizeof margin - 1, margin);
}
static bool virtual(const Piece *p, TokKind k) { return p->t && !p->t->n && p->t->kind == k; }
/* The pieces from a to b in one line if they fit, without an end of line of their own. Answers whether the last thing was a remark. */
static int block_end(const Speller *s, int i) { /* i: INDENT. Where its DEDENT is */
    for (int deep = 0; i < s->n; i++) {
        deep += virtual(&s->at[i], K_INDENT) - virtual(&s->at[i], K_DEDENT);
        if (!deep) return i;
    }
    return s->n;
}
static bool goes_on(const Tok *t) { return is(t, "else") || is(t, "catch") || is(t, "finally"); }
static int step_end(const Speller *s, int i) { /* one step with the blocks that belong to it, up to the next that begins on its own */
    for (; i < s->n; i++) {
        if (virtual(&s->at[i], K_INDENT)) {
            i = block_end(s, i);
            if (i + 1 < s->n && goes_on(s->at[i + 1].t)) continue;
            return i + 1;
        }
        if (virtual(&s->at[i], K_DEDENT)) return i;
        if (virtual(&s->at[i], K_NL) && !(i + 1 < s->n && (virtual(&s->at[i + 1], K_INDENT) || (s->at[i + 1].remark && !s->at[i + 1].own)))) return i + 1;
    }
    return i;
}
static bool write_step(Speller *s, int i, int to, int depth, bool flat);
static bool write_steps(Speller *s, int i, int to, int depth, bool flat) {
    bool first = true, remark = false;
    while (i < to) {
        const Piece *p = &s->at[i];
        if (virtual(p, K_NL) || virtual(p, K_EOF)) {
            i++;
            continue;
        }
        if (flat) {
            if (!first) buf_add(s->out, ";", 1);
        } else if (!first || depth) {
            if (p->blank && !first) buf_add(s->out, "\n", 1);
            line_end(s, depth);
        }
        first = false;
        if (p->remark) {
            buf_add(s->out, p->remark, (size_t)p->n);
            remark = true;
            i++;
            continue;
        }
        const int end = step_end(s, i);
        remark = write_step(s, i, end < to ? end : to, depth, flat);
        i = end;
    }
    return remark;
}
static bool write_step(Speller *s, int i, int to, int depth, bool flat) {
    const size_t start = s->out->len;
    if (s->brief && !flat) { /* all of it in one line, if it fits and has no remark */
        bool plain = true;
        int rows = 0;
        for (int k = i; k < to; k++) {
            plain &= !s->at[k].remark;
            rows += virtual(&s->at[k], K_ROW);
        }
        if (plain && !rows) {
            write_step(s, i, to, depth, true);
            if (s->out->len - start + (size_t)depth <= WIDE) return false;
            s->out->len = start;
        }
    }
    const Tok *before = NULL, *last = NULL;
    bool remark = false;
    bool matrix[64] = {false};
    int deep = 0;
    for (; i < to; i++) {
        const Piece *p = &s->at[i];
        if (p->remark) {
            if (p->own) line_end(s, depth + 1);
            else buf_add(s->out, "  ", s->brief ? 1 : 2);
            buf_add(s->out, p->remark, (size_t)p->n);
            remark = true;
            continue;
        }
        const Tok *t = p->t;
        if (virtual(p, K_NL)) continue;
        if (virtual(p, K_INDENT)) {
            const int end = block_end(s, i);
            if (s->brief && last && !is(last, ":")) buf_add(s->out, "{", 1); /* a value on the next line: f(x) ={ ... } */
            remark = write_steps(s, i + 1, end, depth + 1, flat);
            i = end;
            if (s->brief) {
                if (remark) line_end(s, depth);
                buf_add(s->out, "}", 1);
                remark = false;
            }
            before = last = NULL;
            if (!s->brief && i + 1 < to) line_end(s, depth);
            continue;
        }
        if (t->kind == K_GAP || t->kind == K_ROW) {
            if (t->kind == K_ROW) line_end(s, depth + 1);
            else buf_add(s->out, " ", 1);
            before = NULL;
            last = NULL;
            remark = false;
            continue;
        }
        if (last && !flat && (p->broken || remark)) line_end(s, depth + !one_of(t, ")]"));
        else if (last && spaced(s, before, last, t, deep && deep < 64 && matrix[deep])) buf_add(s->out, " ", 1);
        remark = false;
        const bool opens = s->brief && is(t, ":") && i + 1 < to && (virtual(&s->at[i + 1], K_NL) || (s->at[i + 1].remark && i + 2 < to && virtual(&s->at[i + 2], K_NL)));
        if (t->kind == K_NAME && s->brief && ly_full_word(t->text, strlen(t->text))) buf_add(s->out, "`", 1);
        const char *w = opens ? "{" : spelled(s, t);
        buf_add(s->out, w, strlen(w));
        if (one_of(t, "([") && ++deep < 64) matrix[deep] = *t->text == '[' && !value_ends(last, before);
        if (one_of(t, ")]")) deep--;
        before = last;
        last = t;
    }
    return remark;
}
void ly_respell(Ly *ly, bool brief, Buf *out) {
    const bool is_brief = ly_is_brief(ly->file);
    if (brief == is_brief) {
        ly_parse(ly, ly->src, ly->len);
        buf_add(out, ly->src, ly->len);
        return;
    }
    ly_parse(ly, ly->src, ly->len); /* a mistake is shown as anywhere else */
    ly->scratch = arena_new();
    int count, again;
    const Tok *t = ly_lex(ly, ly->src, ly->len, 1, is_brief, &count);
    Speller s = {.ly = ly, .brief = brief, .out = out};
    gather(&s, t, count, is_brief);
    write_steps(&s, 0, s.n, 0, false);
    buf_add(out, "\n", 1);
    const char *text = arena_text(ly->arena, out->data, out->len);
    const Tok *u = ly_lex(ly, text, out->len, 1, brief, &again);
    for (int i = 0; i < count; i++)
        if (i >= again || t[i].kind != u[i].kind || (t[i].n && strcmp(t[i].text, u[i].text)))
            ly_fail(ly, t[i].line, t[i].col, "I can't write this in the other form without changing what it says; that is a mistake in Lily, please report it");
    arena_free(ly->scratch);
    ly->scratch = NULL;
}
