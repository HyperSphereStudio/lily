/* From text to the syntax tree: lex.c makes tokens, parse.c makes the tree, tree.c prints it. */
#ifndef LILY_SYNTAX_H
#define LILY_SYNTAX_H
#include "base.h"

/* ---- tokens */
typedef enum { K_NAME, K_WORD, K_NUM, K_STR, K_OP, K_NL, K_INDENT, K_DEDENT, K_GAP, K_ROW, K_EOF } TokKind;
typedef struct { TokKind kind; const char *text; int line, col; int n; char level; int wide; } Tok;      /* n: how long the text is, and wide: how long in the source, which is less in the short form */
/* K_GAP and K_ROW: in [1 2; 3 4] a space or a new line between two values says where the next one goes */
const char *ly_value_end(const char *s, const char *end, int deep);       /* s is at a { in a text: just after its }, or NULL */
void ly_know_words(Ly *);                                /* before anything else, while ly->arena is the one that lasts longest */
Tok *ly_lex(Ly *, const char *src, size_t len, int first_line, bool brief, int *count);
/* The short form of Lily: the same words, one for one, written as briefly as they can still be read. A file whose name ends in .lils has it */
bool ly_is_brief(const char *file);
bool ly_is_word(const char *);                           /* one of Lily's own, which cannot be a name? */
const char *ly_brief_word(const char *word);              /* ret for return, or NULL if it has no other form there */
const char *ly_full_word(const char *brief, size_t n);    /* the way back */
void ly_respell(Ly *, bool brief, Buf *out);              /* the source of ly in the short form, or in the usual one; see spell.c */

/* ---- syntax tree: every node has a kind and children in a fixed order */
#define NODE_KINDS(X) \
    X(STR, "str*") X(LIST, "list*") X(PAIR, "pair*") X(NONE, "none*") \
    X(PROGRAM, "program") X(BLOCK, "block") X(USE, "use") X(TYPE, "type") X(CONCEPT, "concept") X(CLAIM, "claim") X(LIBRARY, "library") X(CONTEXT, "context") \
    X(DEFINE, "define") X(DECLARE, "declare") X(ASSIGN, "assign") X(EXPR, "expr") X(RETURN, "return") \
    X(BREAK, "break") X(CONTINUE, "continue") X(WHILE, "while") X(NAMED, "named") X(ARROW, "arrow") \
    X(LAMBDA, "lambda") X(BINARY, "binary") X(COMPARE, "compare") X(NOT, "not") X(UNARY, "unary") \
    X(CALL, "call") X(EACH, "each") X(INDEX, "index") X(FIELD, "field") X(SPLICE_FIELD, "splice_field") X(MAYBE, "maybe") \
    X(OPERATOR, "operator") X(FOR, "for") X(FOR_ALL, "for all") X(QUANTITY, "quantity") \
    X(NUM, "num") X(TEXT, "str") X(NAME, "name") X(CONST, "const") X(ROW_FIELD, "row_field") \
    X(COMPILE_TIME, "compile_time") X(SPLICE, "splice") X(TUPLE, "tuple") X(ARRAY, "list") X(GRID, "grid") X(IF, "if") \
    X(MATCH, "match") X(WITH, "with") X(TRUSTED, "trusted") X(QUOTE, "quote") X(TRY, "try") X(ON, "in_context") \
    X(PARALLEL, "parallel")
#define X(a, b) N_##a,
typedef enum { NODE_KINDS(X) N_COUNT } NodeKind;
#undef X
extern const char *const node_name[N_COUNT];
typedef struct Node Node;
struct Node { NodeKind kind; int line, col, depth, n, cap; const char *text; Node **kid; };
Node *node_new(Ly *, NodeKind, int line, int col, int n, ...);   /* n children follow */
Node *node_str(Ly *, const char *text, int line, int col);
void node_add(Ly *, Node *list, Node *kid);
void node_dump(Buf *, const Node *);                      /* exact form, for comparing parsers */
void node_show(Buf *, const Node *);                      /* readable Lily, for expressions */
Node *ly_parse(Ly *, const char *src, size_t len);
Node *ly_parse_expr(Ly *, const char *src, size_t len, int line, int col);
#endif
