#include "syntax.h"
#include <stdlib.h>
#include <string.h>
#define X(a, b) b,
const char *const node_name[N_COUNT] = {NODE_KINDS(X)};
#undef X

static void deepen(Ly *ly, Node *n, const Node *kid) {
    if (kid && kid->depth >= n->depth) n->depth = kid->depth + 1;
    if (n->depth > LILY_DEEPEST)
        ly_fail(ly, n->line, n->col,
                "this is nested deeper than I can follow; giving a part of it its own name will help");
}
Node *node_new(Ly *ly, NodeKind k, int line, int col, int n, ...) {
    Node *x = arena_get(ly->arena, sizeof *x);
    x->kind = k;
    x->line = line;
    x->col = col;
    if (n) {
        x->kid = arena_get(ly->arena, (size_t)n * sizeof(Node *));
        x->n = x->cap = n;
    }
    va_list v;
    va_start(v, n);
    for (int i = 0; i < n; i++) {
        x->kid[i] = va_arg(v, Node *);
        if (!x->kid[i]) x->kid[i] = node_new(ly, N_NONE, line, col, 0);
        deepen(ly, x, x->kid[i]);
    }
    va_end(v);
    return x;
}
Node *node_str(Ly *ly, const char *text, int line, int col) {
    Node *x = node_new(ly, N_STR, line, col, 0);
    x->text = symbol(ly, text);
    return x;
}
void node_add(Ly *ly, Node *list, Node *kid) {
    PUSH(ly->arena, list->kid, list->n, list->cap, kid);
    deepen(ly, list, kid);
}

void node_dump(Buf *b, const Node *n) {
    if (n->kind == N_NONE) {
        buf_add(b, "~", 1);
        return;
    }
    if (n->kind == N_STR) {
        buf_fmt(b, "'%s'", n->text);
        return;
    }
    buf_add(b, n->kind == N_LIST ? "[" : "(", 1);
    if (n->kind != N_LIST && n->kind != N_PAIR) buf_fmt(b, "%s", node_name[n->kind]);
    for (int i = 0; i < n->n; i++) {
        if (i || (n->kind != N_LIST && n->kind != N_PAIR)) buf_add(b, " ", 1);
        node_dump(b, n->kid[i]);
    }
    buf_add(b, n->kind == N_LIST ? "]" : ")", 1);
}
static void list(Buf *b, const Node *l) {
    for (int i = 0; i < l->n; i++) {
        if (i) buf_fmt(b, ", ");
        node_show(b, l->kid[i]);
    }
}
static int binds(const Node *n) { /* how strongly it holds together: a + b * c needs no parentheses. 0: always in parentheses */
    if (n->kind != N_BINARY) return 0;
    const char *o = n->kid[0]->text;
    if (*o == '.' && o[1] != '.') o++;
    return o[1] ? 0 : *o == '+' || *o == '-' ? 1 : *o == '*' || *o == '/' || *o == '%' ? 2 : *o == '^' ? 3 : 0;
}
static void wrap(Buf *b, const Node *n);
static void side(Buf *b, const Node *n, bool alone) { /* of a comparison, or of and */
    if (alone) node_show(b, n);
    else wrap(b, n);
}
static void wrap(Buf *b, const Node *n) {
    switch (n->kind) {
    case N_NAME:
    case N_NUM:
    case N_TEXT:
    case N_CONST:
    case N_CALL:
    case N_EACH:
    case N_INDEX:
    case N_FIELD:
    case N_ARRAY:
    case N_GRID:
    case N_TUPLE:
    case N_QUANTITY:
    case N_ROW_FIELD: node_show(b, n); return;
    default:
        buf_fmt(b, "(");
        node_show(b, n);
        buf_fmt(b, ")");
    }
}
static void rows(Buf *b, const Node *n, int inside) { /* [1 2; 3 4], without the brackets. inside: how many ';' join what this is a part of */
    const int d = atoi(n->kid[0]->text);
    const Node *xs = n->kid[1];
    bool deep = d != 1 || xs->n < 2 || inside == 2; /* side by side, where a part is made of rows: ';;' */
    for (int i = 0; i < xs->n && d == 1; i++) deep |= xs->kid[i]->kind == N_GRID && atoi(xs->kid[i]->kid[0]->text) == 0;
    const int many = deep ? d + 1 : 0;
    for (int i = 0; i < xs->n; i++) {
        const Node *k = xs->kid[i];
        if (k->kind == N_GRID && (d != 1 || deep) && atoi(k->kid[0]->text) < (d ? d + (d == 1) : 2) && !(d == 0 && k->kid[1]->n < 2)) rows(b, k, many);
        else wrap(b, k);
        if (!many && i + 1 < xs->n) buf_fmt(b, " ");
        for (int s = 0; s < many && (i + 1 < xs->n || xs->n == 1); s++) buf_fmt(b, ";");
        if (many && i + 1 < xs->n) buf_fmt(b, " ");
    }
}
void node_show(Buf *b, const Node *n) {
    switch (n->kind) {
    case N_STR: buf_fmt(b, "%s", n->text); break;
    case N_NAME:
    case N_NUM:
    case N_TEXT:
    case N_CONST:
    case N_OPERATOR: buf_fmt(b, "%s", n->kid[0]->text); break;
    case N_ROW_FIELD: buf_fmt(b, ".%s", n->kid[0]->text); break;
    case N_NAMED:
        buf_fmt(b, "%s: ", n->kid[0]->text);
        node_show(b, n->kid[1]);
        break;
    case N_QUANTITY:
        buf_fmt(b, "%s [", n->kid[0]->text);
        node_show(b, n->kid[1]);
        buf_fmt(b, "]");
        break;
    case N_TUPLE:
        buf_fmt(b, "(");
        list(b, n->kid[0]);
        buf_fmt(b, n->kid[0]->n == 1 ? ",)" : ")");
        break;
    case N_ARRAY:
        buf_fmt(b, "[");
        list(b, n->kid[0]);
        buf_fmt(b, "]");
        break;
    case N_GRID:
        buf_fmt(b, "[");
        rows(b, n, 0);
        buf_fmt(b, "]");
        break;
    case N_CALL:
    case N_EACH:
        wrap(b, n->kid[0]);
        buf_fmt(b, n->kind == N_EACH ? ".(" : "(");
        list(b, n->kid[1]);
        buf_fmt(b, ")");
        break;
    case N_INDEX:
        wrap(b, n->kid[0]);
        buf_fmt(b, "[");
        list(b, n->kid[1]);
        buf_fmt(b, "]");
        break;
    case N_FIELD:
        wrap(b, n->kid[0]);
        buf_fmt(b, ".%s", n->kid[1]->text);
        break;
    case N_MAYBE:
        wrap(b, n->kid[0]);
        buf_fmt(b, "?");
        break;
    case N_BINARY:
        if (!strcmp(n->kid[0]->text, "by") || !strncmp(n->kid[0]->text, "..", 2)) { /* 0..10 by 2 */
            const bool by = n->kid[0]->text[0] == 'b';
            for (int i = 1; i < 3; i++) {
                if (i == 2) buf_fmt(b, by ? " %s " : "%s", n->kid[0]->text);
                if (by || n->kid[i]->kind == N_UNARY) node_show(b, n->kid[i]);
                else wrap(b, n->kid[i]);
            }
            break;
        }
        if (n->kid[0]->text[0] == 'a' || n->kid[0]->text[0] == 'o') { /* and, or */
            side(b, n->kid[1], n->kid[1]->kind == N_COMPARE);
            buf_fmt(b, " %s ", n->kid[0]->text);
            side(b, n->kid[2], n->kid[2]->kind == N_COMPARE);
            break;
        }
        side(b, n->kid[1], binds(n) && binds(n) < 3 && binds(n->kid[1]) >= binds(n));
        buf_fmt(b, strchr(n->kid[0]->text, '^') ? "%s" : " %s ", n->kid[0]->text);
        side(b, n->kid[2], binds(n) && binds(n->kid[2]) > binds(n));
        break;
    case N_ARROW:
        wrap(b, n->kid[0]);
        buf_fmt(b, " -> ");
        wrap(b, n->kid[1]);
        break;
    case N_UNARY:
        buf_fmt(b, "%s%s", n->kid[0]->text, n->kid[0]->text[0] == '-' ? "" : " ");
        wrap(b, n->kid[1]);
        break;
    case N_NOT:
        buf_fmt(b, "not ");
        wrap(b, n->kid[0]);
        break;
    case N_COMPARE:
        side(b, n->kid[1]->kid[0], binds(n->kid[1]->kid[0]));
        for (int i = 0; i < n->kid[0]->n; i++) {
            buf_fmt(b, " %s ", n->kid[0]->kid[i]->text);
            side(b, n->kid[1]->kid[i + 1], binds(n->kid[1]->kid[i + 1]));
        }
        break;
    case N_LAMBDA:
        if (n->kid[0]->n == 1 && n->kid[0]->kid[0]->kind == N_NAME) node_show(b, n->kid[0]->kid[0]);
        else {
            buf_fmt(b, "(");
            list(b, n->kid[0]);
            buf_fmt(b, ")");
        }
        buf_fmt(b, " => ");
        node_show(b, n->kid[1]);
        break;
    case N_EXPR: node_show(b, n->kid[0]); break;
    case N_BLOCK: /* of one line, as in for x in xs: f(x) */
        if (n->kid[0]->n == 1) node_show(b, n->kid[0]->kid[0]);
        else buf_fmt(b, "several lines");
        break;
    case N_PARALLEL:
        buf_fmt(b, "parallel ");
        node_show(b, n->kid[0]);
        break;
    case N_FOR:
    case N_FOR_ALL: {
        const Node *g = n->kid[0], *body = n->kid[1]->kid[0];
        buf_fmt(b, "%s ", node_name[n->kind]);
        for (int i = 0; i < g->n; i++) {
            if (i) buf_fmt(b, ", ");
            list(b, g->kid[i]->kid[0]);
            if (g->kid[i]->kid[1]->kind != N_NONE) {
                buf_fmt(b, " in ");
                node_show(b, g->kid[i]->kid[1]);
            }
        }
        buf_fmt(b, ": ");
        for (int i = 0; i < body->n; i++) {
            if (i) buf_fmt(b, "; ");
            node_show(b, body->kid[i]);
        }
        break;
    }
    default: buf_fmt(b, "%s ...", node_name[n->kind]);
    }
}
