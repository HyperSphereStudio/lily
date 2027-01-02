/* Source text -> tokens. Inside ( ) and [ ] line ends mean nothing. Inside { } they only separate
   statements. Everywhere else, indentation becomes INDENT and DEDENT. */
#include "syntax.h"
#include <string.h>

static const char *const words[] = {"type",    "concept", "claim",  "use",    "where",  "if",    "else",
                                    "match",   "for",     "in",     "while",  "return", "break", "continue",
                                    "public",  "open",    "extend", "proven", "var",    "try",   "catch",
                                    "finally", "and",     "or",     "not",    "quote",  "context"};
/* and how the short form writes them. What is missing here is short enough already */
static const char *const brief_words[][2] = {
    {"return", "ret"}, {"public", "pub"}, {"extend", "ext"},  {"type", "typ"},  {"match", "mat"},   {"while", "whl"},   {"where", "whr"},
    {"catch", "cch"},  {"open", "opn"},   {"proven", "prv"},  {"concept", "cpt"}, {"claim", "clm"}, {"context", "ctx"}, {"break", "brk"},
    {"continue", "cnt"}, {"finally", "fin"}, {"quote", "quo"}, {"else", "el"},  {"and", "&"},       {"or", "|"},        {"not", "!"}};
static const char *const ops[] = {
    ".+=", ".-=", ".*=", "./=", "...", "..<", "..", ".==", ".=", ".!=", ".<=", ".>=", ".<", ".>", ".%", "|>", "=>", "->", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", ".*", "./", ".+", ".-", ".^"};

typedef struct {
    Ly *ly;
    const char *s;
    size_t len, at, line_start;
    int line;
    Tok *out;
    int n, cap;
} Lexer;

bool ly_is_word(const char *s) {
    for (size_t i = 0; i < sizeof words / sizeof *words; i++)
        if (!strcmp(words[i], s)) return true;
    return false;
}
bool ly_is_brief(const char *file) {
    const size_t n = file ? strlen(file) : 0;
    return n > 5 && !strcmp(file + n - 5, ".lils");
}
const char *ly_brief_word(const char *word) {
    for (size_t i = 0; i < sizeof brief_words / sizeof *brief_words; i++)
        if (!strcmp(brief_words[i][0], word)) return brief_words[i][1];
    return NULL;
}
const char *ly_full_word(const char *brief, size_t n) {
    for (size_t i = 0; i < sizeof brief_words / sizeof *brief_words; i++)
        if (strlen(brief_words[i][1]) == n && !memcmp(brief_words[i][1], brief, n)) return brief_words[i][0];
    return NULL;
}
static bool digit(int c) { return c >= '0' && c <= '9'; }
static bool letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
static int peek(const Lexer *x, size_t k) { return x->at + k < x->len ? (unsigned char)x->s[x->at + k] : -1; }

/* Text must be valid UTF-8 without characters that make code look different from what it is. */
static void check_text(Ly *ly, const char *s, size_t len, int line) {
    const unsigned char *p = (const unsigned char *)s, *end = p + len, *start = p;
    uint32_t before = 0;
    ly->unsafe_text = true;
    while (p < end) {
        int col = (int)(p - start) + 1;
        if (*p == '\n') {
            line++;
            start = ++p;
            continue;
        }
        if (*p < 0x80) {
            if (*p == 0)
                ly_fail(ly, line, col, "there is a zero byte in this file, so it may not be text; was it saved whole?");
            if ((*p < 32 && *p != '\t' && !(*p == '\r' && p[1] == '\n')) || *p == 127)
                ly_fail(ly, line, col,
                        "there is a hidden control character here (%d), which can make text look different on a "
                        "screen; please delete it",
                        *p);
            before = *p++;
            continue;
        }
        uint32_t c;
        int length = utf8_letter(p, (size_t)(end - p), &c);
        if (!length) ly_fail(ly, line, col, "I can't read this as UTF-8 text; saving the file as UTF-8 should fix it");
        const bool joins = (c == 0x200C || c == 0x200D) && before >= 0x590; /* Persian, Hindi and emoji are written with these. In a name they are refused below */
        if ((utf8_hidden(c) && !joins) || (c >= 0x80 && c < 0xA0))
            ly_fail(ly, line, col,
                    "there is a hidden character here, U+%04X, which can make code look different from what it does; "
                    "please delete it",
                    (unsigned)c);
        before = c;
        p += length;
    }
    ly->unsafe_text = false;
}
/* A name has letters of any language, and the signs of mathematics that stand for something, such as a small number below */
static bool name_letter(uint32_t c) {
    if (c < 0x80) return true;
    if (c < 0xC0)
        return c == 0xAA || c == 0xBA || c == 0xB2 || c == 0xB3 ||
               c == 0xB9; /* the last three are the small 2, 3 and 1 above the line */
    if (c == 0xD7 || c == 0xF7 || (c >= 0x2B0 && c < 0x370))
        return false; /* signs, and marks that join the letter before */
    if (c >= 0x2000 && c < 0x2C00)
        return (c >= 0x2080 && c <= 0x209C) || (c >= 0x2070 && c <= 0x207F) || c == 0x2202 || c == 0x2207 ||
               c == 0x2113 || c == 0x210F;
    if (c == 0x1680 || (c >= 0x2E00 && c < 0x3005) || (c >= 0xE000 && c < 0xF900) || (c >= 0xFE00 && c < 0xFE70) ||
        (c >= 0xFF00 && c < 0xFF66))
        return false;
    return !(c >= 0x1F000 && c < 0x20000);
}
/* A letter that looks like a Latin one and is none. Beside Latin letters it could only deceive */
static bool looks_latin(uint32_t c) {
    static const uint16_t greek[] = {0x391, 0x392, 0x395, 0x396, 0x397, 0x399, 0x39A, 0x39C, 0x39D,
                                     0x39F, 0x3A1, 0x3A4, 0x3A5, 0x3A7, 0x3BF, 0x3BD, 0x3F2, 0x3F3};
    for (size_t i = 0; i < sizeof greek / sizeof *greek; i++)
        if (c == greek[i]) return true;
    static const uint32_t others[][2] = {{0x250, 0x2B0},   {0x400, 0x590},     {0x13A0, 0x1400},  {0xA640, 0xA6A0},
                                         {0xA720, 0xABC0}, {0x10400, 0x10800}, {0x1D400, 0x1D800}};
    for (size_t i = 0; i < sizeof others / sizeof *others;
         i++) /* phonetic signs, Cyrillic, Armenian, Cherokee, old letters, and letters as signs of mathematics */
        if (c >= others[i][0] && c < others[i][1]) return true;
    return false;
}
static void check_name(const Lexer *x, const char *s, size_t n, int col) {
    bool latin = false;
    uint32_t other = 0;
    for (size_t i = 0; i < n;) {
        uint32_t c;
        int k = utf8_letter((const unsigned char *)s + i, n - i, &c);
        if (!k) return;
        if (!name_letter(c))
            ly_fail(x->ly, x->line, col, "U+%04X cannot be in a name; letters of every language can", (unsigned)c);
        latin |= (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c < 0x250);
        if (looks_latin(c)) other = c;
        i += (size_t)k;
    }
    if (latin && other)
        ly_fail(x->ly, x->line, col,
                "this name mixes Latin letters with U+%04X, which looks like one and is none; please use one alphabet "
                "in a name",
                (unsigned)other);
}
static void push(Lexer *x, TokKind k, const char *text, int col, int n, char level) {
    Tok t = {k, text, x->line, col, n, level, n};
    PUSH(x->ly->scratch, x->out, x->n, x->cap, t);
}
static size_t number(const Lexer *x) {
    size_t i = 0;
    if (peek(x, 0) == '0' && (peek(x, 1) == 'x' || peek(x, 1) == 'b')) {
        bool hex = peek(x, 1) == 'x';
        size_t j = 2;
        for (int c; (c = peek(x, j)) == '_' || c == '0' || c == '1' ||
                    (hex && (digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
             j++) {}
        if (j > 2) return j;
    }
    while (digit(peek(x, i)) || peek(x, i) == '_') i++;
    if (peek(x, i) == '.' && digit(peek(x, i + 1)))
        for (i++; digit(peek(x, i)); i++) {}
    if (peek(x, i) == 'e' || peek(x, i) == 'E') {
        size_t j = i + 1;
        if (peek(x, j) == '+' || peek(x, j) == '-') j++;
        if (digit(peek(x, j))) {
            while (digit(peek(x, j))) j++;
            i = j;
        }
    }
    return i;
}
/* Where the text that opens at s ends, or NULL. Between { and } it may hold more text, as in "{join(xs, ", ")}". */
static const char *text_end(const char *s, const char *end, int deep) {
    for (s++; s < end && *s != '\n';) {
        if (*s == '\\') {
            if (s + 1 >= end || s[1] == '\n') return NULL;
            s += 2;
        } else if (*s == '"') return s + 1;
        else if (*s == '{') {
            if (!(s = ly_value_end(s, end, deep + 1))) return NULL;
        } else s++;
    }
    return NULL;
}
const char *ly_value_end(const char *s, const char *end, int deep) { /* the same for a value in braces */
    if (deep > 20) return NULL;
    for (s++; s < end && *s != '\n';) {
        if (*s == '}') return s + 1;
        if (*s == '"' || *s == '{') {
            if (!(s = *s == '"' ? text_end(s, end, deep + 1) : ly_value_end(s, end, deep + 1))) return NULL;
        } else s++;
    }
    return NULL;
}
/* Lily's own words come first, so that finding a name also says whether it is one of them, and how tightly an operator binds */
void ly_know_words(Ly *ly) {
    static const char *const levels[][16] = {{"|>"},
                                            {"or"},
                                            {"and"},
                                            {"==", "!=", "<", "<=", ">", ">=", "in", ".==", ".!=", ".<", ".<=", ".>", ".>="},
                                            {"..", "..<"},
                                            {"+", "-", ".+", ".-"},
                                            {"*", "/", "%", ".*", "./", ".%", "\\"}};
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) symbol_entry(ly, words[i], strlen(words[i]))->word = true;
    for (size_t i = 0; i < sizeof levels / sizeof *levels; i++)
        for (int k = 0; k < 16 && levels[i][k]; k++)
            symbol_entry(ly, levels[i][k], strlen(levels[i][k]))->level = (char)(i + 1);
}
/* Can a value end with this word, and can one begin with it? That decides what a space means inside of [1 -2]: these are two values,
   while [1 - 2] and [1-2] are one. */
static bool ends_value(const Lexer *x) {
    if (!x->n) return false;
    const Tok *t = &x->out[x->n - 1];
    if (t->kind == K_WORD) return x->n > 1 && x->out[x->n - 2].kind == K_OP && is_same(x->out[x->n - 2].text, symbol(x->ly, "."));
    if (t->kind == K_NAME) return strcmp(t->text, "by") != 0;
    return t->kind == K_NUM || t->kind == K_STR || (t->kind == K_OP && t->n == 1 && strchr(")]?'", *t->text));
}
static bool starts_value(const Lexer *x, TokKind kind, const char *text, size_t n) {
    static const char *const first[] = {"not", "try", "if", "for", "match"};
    if (kind == K_WORD)
        for (int i = 0; i < 5; i++)
            if (!strcmp(first[i], text)) return true;
    if (kind == K_NAME) return strcmp(text, "by") != 0;
    if (kind != K_OP) return kind == K_NUM || kind == K_STR;
    return n == 1 && (strchr("([$@", *text) || (*text == '-' && peek(x, 1) > ' '));
}
/* The short form has braces where the usual one has lines that are indented. For the parser they are the same: both become
   ':' NL INDENT ... NL DEDENT, and a ';' or a new line is NL. */
static void ends_step(Lexer *x, int col) {
    const TokKind last = x->n ? x->out[x->n - 1].kind : K_NL;
    if (last != K_NL && last != K_INDENT && last != K_DEDENT) push(x, K_NL, "end of line", col, 0, 0);
}
static bool brace(Lexer *x, int c, int col, int *const braces, int *opened) {
    if (c == '{') {
        const Tok *t = x->n ? &x->out[x->n - 1] : NULL;
        if (!t || t->kind != K_OP || t->text[t->n - 1] != '=') push(x, K_OP, symbol(x->ly, ":"), col, 1, 0); /* f(x) ={ ... } is a value on lines of its own */
        push(x, K_NL, "end of line", col, 0, 0);
        push(x, K_INDENT, "{", col, 0, 0);
        if (!(*braces)++) *opened = x->line;
    } else if (c == '}') {
        if (!*braces) ly_fail(x->ly, x->line, col, "this '}' has nothing to close; is there one too many?");
        if (x->out[x->n - 1].kind == K_INDENT) ly_fail(x->ly, x->line, col, "this block is empty; a block that does nothing is { pass() }");
        ends_step(x, col);
        push(x, K_DEDENT, "}", col, 0, 0);
        --*braces;
    } else if (c == ';') ends_step(x, col);
    else return false;
    return true;
}
Tok *ly_lex(Ly *ly, const char *src, size_t len, int first_line, bool brief, int *count) {
    Lexer L = {.ly = ly, .s = src, .len = len, .line = first_line}, *x = &L;
    int *level = NULL, nl = 0, cl = 0, indent = 0;
    struct Open {
        char c;
        int line, col, first;       /* first: the first token inside */
        bool values, commas, gaps;  /* values: this is [1, 2] or [1 2; 3 4] and no index */
    } *open = NULL;
    int no = 0, co = 0, braces = 0, opened = 0;
    bool fresh = true, spaced = false;
    if (len > INT32_MAX / 2) ly_fail(ly, 1, 0, "this file is larger than I can take in; splitting it will help");
    check_text(ly, src, len, first_line);
    if (!ly->symbols) ly_know_words(ly);
    PUSH(ly->arena, level, nl, cl, 0);
    while (x->at < len) {
        int c = peek(x, 0), col = (int)(x->at - x->line_start) + 1;
        size_t n = 0;
        TokKind kind = K_OP;
        if (c == ' ' || c == '\t') {
            bool tab = false;
            while (peek(x, n) == ' ' || peek(x, n) == '\t') tab |= peek(x, n++) == '\t';
            if (fresh) {
                if (tab && !no && !brief)
                    ly_fail(ly, x->line, col, "please indent with spaces; a tab looks different in every editor");
                indent = (int)n;
            }
            x->at += n;
            spaced = true;
            continue;
        }
        if (c == '#') {
            const char *stop = memchr(src + x->at, '\n', len - x->at);
            x->at = stop ? (size_t)(stop - src) : len;
            continue;
        }
        if (c == '\n' || (c == '\r' && peek(x, 1) == '\n')) {
            x->at += c == '\n' ? 1 : 2;
            x->line++;
            x->line_start = x->at;
            fresh = true;
            indent = 0;
            continue;
        }
        if (brief && !no && brace(x, c, col, &braces, &opened)) {
            x->at++;
            fresh = spaced = false;
            continue;
        }
        const char *full = NULL;
        const bool plain = brief && c == '`'; /* `ret is a name and not the word */
        if (plain) {
            x->at++;
            if (!letter(c = peek(x, 0))) ly_fail(ly, x->line, col, "a name goes after this '`'");
        }
        if (digit(c)) {
            kind = K_NUM;
            n = number(x);
        } else if (letter(c)) {
            kind = K_NAME;
            while (letter(peek(x, n)) || digit(peek(x, n))) n++;
            check_name(x, x->s + x->at, n, col);
            if (brief && !plain) full = ly_full_word(src + x->at, n);
        } else if (c == '"') {
            kind = K_STR;
            n = 1;
            const char *stop = text_end(src + x->at, src + len, 0);
            if (stop) n = (size_t)(stop - src) - x->at;
            else {
                while (peek(x, n) != '"') {
                    if (peek(x, n) == -1 || peek(x, n) == '\n')
                        ly_fail(ly, x->line, col, "this text needs a closing \"");
                    if (peek(x, n) == '\\') {
                        n++;
                        if (peek(x, n) == -1 || peek(x, n) == '\n')
                            ly_fail(ly, x->line, col, "this text needs a closing \"");
                    }
                    n++;
                }
                n++;
            }
        } else {
            int next = peek(x, 1);
            for (size_t i = 0; i < sizeof ops / sizeof *ops && !n && next > 32 && strchr(".<>=-*/+^!%", next); i++) {
                size_t k = strlen(ops[i]);
                if (x->at + k <= len && !memcmp(src + x->at, ops[i], k)) n = k;
            }
            if (c == ';' && no && open[no - 1].values) /* [1 2; 3 4;;; 5 6; 7 8] */
                for (n = 1; peek(x, n) == ';'; n++) {}
            if (c == '\'' && !spaced && !fresh && ends_value(x)) n = 1; /* a' */
            if (!n && brief && (full = ly_full_word(src + x->at, 1))) n = 1;
            if (!n) {
                if (!strchr("-+*/%^<>=.,:()[]@$?\\", c))
                    ly_fail(ly, x->line, col,
                            c == '&'    ? "here it's written 'and', not '&&'"
                            : c == '|'  ? "here it's written 'or', not '||'"
                            : c == '!'  ? "here it's written 'not', not '!'"
                            : c == '\'' ? "text goes between double quotes, \"like this\""
                            : c == ';'  ? "one step per line: what follows the ';' goes on a line of its own"
                            : c == '{' || c == '}'
                                ? "a block has no braces here: write ':' and indent the lines that belong to it. A list is [1, 2], and a value with fields is Name(...)"
                                        : "I don't know what to do with '%c' here",
                            c < 32 ? '?' : c);
                n = 1;
            }
        }
        const Symbol *known = full ? symbol_entry(ly, full, strlen(full)) : kind == K_NAME || kind == K_OP ? symbol_entry(ly, src + x->at, n) : NULL;
        const char *text = known ? known->text : arena_text(ly->arena, src + x->at, n);
        if (known && known->word) kind = K_WORD;
        if (brief && kind == K_WORD && !full && (full = ly_brief_word(text)))
            ly_fail(ly, x->line, col, plain ? "'%s' is a word of Lily and cannot be a name" : "the short form writes '%s' as '%s'", text, full);
        if (brief && fresh && x->n && !no) {
            if (x->out[x->n - 1].kind == K_OP && !strcmp(x->out[x->n - 1].text, ":"))
                ly_fail(ly, x->line, col, "in the short form, a block of several lines is in braces: { ... }");
            if (strcmp(text, ".") && strcmp(text, "|>") && strcmp(text, "where") && strcmp(text, "or") && strcmp(text, "and")) ends_step(x, col);
        } else if (fresh && x->n && !no) {
            static const char *const joining[] = {".", "|>", "where", "or", "and"};
            bool joins = false;
            for (int i = 0; i < 5; i++) joins |= is_same(joining[i], text);
            joins = joins && indent > level[nl - 1];
            if (!joins) {
                if (x->out[x->n - 1].kind != K_NL) push(x, K_NL, "end of line", col, 0, 0);
                if (indent > level[nl - 1]) {
                    PUSH(ly->arena, level, nl, cl, indent);
                    push(x, K_INDENT, "indentation", col, 0, 0);
                }
                while (indent < level[nl - 1]) {
                    nl--;
                    push(x, K_DEDENT, "end of block", col, 0, 0);
                }
                if (indent != level[nl - 1])
                    ly_fail(ly, x->line, col,
                            "this line sits between two blocks; line it up with one of the lines above");
            }
        } else if (fresh && !x->n && indent && !brief)
            ly_fail(ly, x->line, col, "the first line starts at the left edge, without spaces");
        struct Open *in = no ? &open[no - 1] : NULL;
        const bool value_before = ends_value(x);
        bool gap = in && in->values && (spaced || fresh) && value_before && starts_value(x, kind, text, n);
        if (gap) {
            push(x, fresh ? K_ROW : K_GAP, fresh ? "the next row" : "a space", col, 0, 0);
            in->gaps = true;
        }
        if (in && in->values && c == ',') in->commas = true;
        if (in && in->values && in->commas && c == ';')
            ly_fail(ly, x->line, col, "a list has commas, as in [1, 2], and a matrix has spaces and ';', as in [1 2; 3 4]; here are both");
        fresh = spaced = false;
        if (kind == K_OP && n == 1 && strchr("([", c)) {
            struct Open o = {(char)c, x->line, col, x->n + 1, c == '[' && (gap || !value_before), false, false};
            PUSH(ly->arena, open, no, co, o);
        } else if (kind == K_OP && n == 1 && strchr(")]", c)) {
            if (!no) ly_fail(ly, x->line, col, "this '%c' has nothing to close; is there one too many?", c);
            struct Open o = open[--no];
            if (o.c != (c == ')' ? '(' : '['))
                ly_fail(ly, x->line, col, "this '%c' cannot close the '%c' opened on line %d", c, o.c, o.line);
            if (o.commas && o.gaps) { /* a list after all, where a space says nothing. What is in brackets of its own stays as it is */
                int to = o.first, deep = 0;
                for (int i = o.first; i < x->n; i++) {
                    const Tok *t = &x->out[i];
                    if (t->kind == K_OP && t->n == 1) deep += strchr("([", *t->text) ? 1 : strchr(")]", *t->text) ? -1 : 0;
                    if (deep || (t->kind != K_GAP && t->kind != K_ROW)) x->out[to++] = *t;
                }
                x->n = to;
            }
        }
        push(x, kind, text, col, full ? (int)strlen(full) : (int)n, known ? known->level : 0);
        x->out[x->n - 1].wide = (int)n;
        x->at += n;
    }
    if (no)
        ly_fail(ly, open[no - 1].line, open[no - 1].col, "this '%c' is still open at the end; it needs its partner",
                open[no - 1].c);
    if (braces) ly_fail(ly, opened, 0, "a '{' on this line is still open at the end; it needs its partner");
    int col = (int)(x->at - x->line_start) + 1;
    if (brief && x->n) ends_step(x, col);
    else push(x, K_NL, "end of line", col, 0, 0);
    while (nl-- > 1) push(x, K_DEDENT, "end of block", col, 0, 0);
    push(x, K_EOF, "end of file", col, 0, 0);
    *count = x->n;
    return x->out;
}
