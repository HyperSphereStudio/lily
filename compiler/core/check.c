/* The checker for Core. It trusts nothing about how Core was made: it reads the finished body and refuses it
   if any rule is broken. Everything after this point may rely on these rules. */
#include "ir.h"
#include <string.h>

/* from: the var whose lists a value shares, or -1. first: the value that began to share them. stale: that var has changed since. */
typedef struct {
    Ly *ly;
    Function *f;
    const Value **known;
    unsigned char *ready;
    int loops;
    int gathers, outside; /* texts being built here, and how many there were around the loop */
    struct Open *open;
    int *from, *first;
    unsigned char *stale;
    jmp_buf *ask;
    int found;
} C; /* ready: surely has a value here */
typedef struct Open {
    struct Open *up;
    const Instr *block;
    unsigned char *ready;
    bool left;
    int gathers;
} Open; /* a block that can still be left */
#define BAD(c, x, ...) ly_fail((c)->ly, (x)->line, 0, __VA_ARGS__)

static void name(C *c, const Instr *x, const Value *v) {
    if (v->id < 0 || v->id >= c->f->nvalue || c->known[v->id] != v)
        BAD(c, x, "Core error in %s: '%s' is used but never made", c->f->name, v->name);
}
_Noreturn static void shares(C *c, const Instr *x,
                             int id) { /* asked by lower.c, this is a question; otherwise it is an error */
    if (c->ask) {
        c->found = id;
        longjmp(*c->ask, 1);
    }
    BAD(c, x, "Core error in %s: '%s' shares a list with something that changes", c->f->name, c->known[id]->name);
}
static int lender(C *c, const Atom *a) {
    return a->kind != A_VALUE || !core_holds(a->type) ? -1 : a->v->var ? a->v->id : c->from[a->v->id];
}
static void borrow(C *c, const Value *v, const Atom *a) {
    c->from[v->id] = lender(c, a);
    c->first[v->id] = a->kind == A_VALUE && !a->v->var ? c->first[a->v->id] : v->id;
}
static void changes(C *c, const Value *v) {
    if (core_holds(v->type))
        for (int i = 0; i < c->f->nvalue; i++)
            if (c->from[i] == v->id) c->stale[i] = 1;
}
static void changes_in(C *c, const Block *b) {
    for (int i = 0; b && i < b->n; i++) {
        const Instr *x = b->at[i];
        if (x->kind == I_SET) changes(c, x->out);
        if (core_in_place(x)) changes(c, core_root(x));
        if ((x->kind == I_LET || x->kind == I_CALL) && x->op == O_CALL)
            for (int k = 0; k < x->callee->nparam; k++)
                if (x->callee->param[k].v->var) changes(c, x->arg[k].v);
        changes_in(c, x->yes);
        changes_in(c, x->no);
        for (int k = 0; k < x->narm; k++) changes_in(c, x->arm[k]);
    }
}
/* A list put into something bigger must be nobody's to change. */
static void given_away(C *c, const Instr *x) {
    for (int i = 0; i < x->narg; i++)
        if (lender(c, &x->arg[i]) >= 0) shares(c, x, x->arg[i].v->var ? x->arg[i].v->id : c->first[x->arg[i].v->id]);
}
static const Type *use(C *c, const Instr *x, int i) {
    if (i >= x->narg) BAD(c, x, "Core error in %s: an operation is missing a value", c->f->name);
    const Atom *a = &x->arg[i];
    if (!a->type) BAD(c, x, "Core error in %s: the number '%s' has no type", c->f->name, a->text);
    if (a->kind == A_VALUE) {
        name(c, x, a->v);
        if (!c->ready[a->v->id]) BAD(c, x, "Core error in %s: '%s' may not have a value yet", c->f->name, a->v->name);
        if (c->stale[a->v->id]) shares(c, x, c->first[a->v->id]);
        if (a->type != a->v->type)
            BAD(c, x, "Core error in %s: '%s' is used with the wrong type", c->f->name, a->v->name);
    } else {
        const Type *t = a->type;
        bool ok = a->kind == A_INT     ? is_float(t) || (is_int(t) && int_fits(a->i, a->big, t))
                  : a->kind == A_FLOAT ? is_float(t)
                  : a->kind == A_BOOL  ? t->kind == T_BOOL
                                       : is_text(t);
        if (!ok) BAD(c, x, "Core error in %s: '%s' is not a %s", c->f->name, a->text, t->name);
    }
    return a->type;
}
static void expect(C *c, const Instr *x, int i, const Type *t) {
    const Type *g = use(c, x, i);
    if (g != t) BAD(c, x, "Core error in %s: expected %s, found %s", c->f->name, t->name, g->name);
}
static void count(C *c, const Instr *x, int n) {
    if (x->narg != n)
        BAD(c, x, "Core error in %s: '%s' takes %d values, not %d", c->f->name, op_name[x->op], n, x->narg);
}
static void index_of(C *c, const Instr *x, int i) {
    const Type *t = use(c, x, i);
    if (t->kind != T_I32 && t->kind != T_I64) BAD(c, x, "Core error in %s: an index must be i32 or i64", c->f->name);
}

/* The type of a place inside a var, such as w.bodies[i].at. Its steps must exist, and every index must be a usable one. */
static const Type *steps(C *c, const Instr *x, const Type *t, const int *path, int n, bool fields) {
    for (int i = 0; i < n; i++) {
        int k = path[i];
        if (k < 0) {
            if (fields || t->kind != T_ARRAY) BAD(c, x, "Core error in %s: %s has no elements", c->f->name, t->name);
            index_of(c, x, -k - 1);
            t = t->elem;
            continue;
        }
        if (t->kind != T_STRUCT || k >= t->nfield)
            BAD(c, x, "Core error in %s: %s has no such field", c->f->name, t->name);
        t = t->ftype[k];
    }
    return t;
}
static const Type *place(C *c, const Instr *x, const Value *v, const int *path, int n) {
    name(c, x, v);
    if (!v->var) BAD(c, x, "Core error in %s: '%s' cannot change", c->f->name, v->name);
    if (!c->ready[v->id]) BAD(c, x, "Core error in %s: '%s' may not have a value yet", c->f->name, v->name);
    return steps(c, x, v->type, path, n, false);
}

/* m.a and m.b are two places: the ways to them part at a field. Of xs[i] and xs[j] nobody can say so before the program runs */
static bool ways_part(const int *a, int na, const int *b, int nb) {
    for (int i = 0; i < na && i < nb; i++) {
        if (a[i] < 0 || b[i] < 0) return false;
        if (a[i] != b[i]) return true;
    }
    return false;
}

static const Type *operation(C *c, const Instr *x) {
    const Type *t = x->type;
    Type *flag = &ly_type[T_BOOL];
    switch (x->op) {
    case O_COPY:
        count(c, x, 1);
        t = use(c, x, 0);
        if (t->kind == T_ARRAY) BAD(c, x, "Core error in %s: an array cannot be shared", c->f->name);
        return t;
    case O_DATA:
        count(c, x, 0);
        if (t->kind != T_ARRAY || !x->data || x->data->type != t || c->f->proven || !x->out || x->out->var) break;
        return t;
    case O_MADE_UP:
        count(c, x, 0);
        return x->type; /* only in the pass that checks general functions, which makes nothing that runs */
    case O_LATER:
        count(c, x, 0);
        if (!x->out || !x->out->var) BAD(c, x, "Core error in %s: only a var can wait for its value", c->f->name);
        return x->out->type;
    case O_ADD:
    case O_SUB:
    case O_MUL:
    case O_DIV:
    case O_MOD:
    case O_MIN:
    case O_MAX:
    case O_POW:
        count(c, x, 2);
        if (!is_num(t) || (x->op == O_MOD && is_float(t)) || (x->op == O_POW && !is_float(t))) break;
        expect(c, x, 0, t);
        expect(c, x, 1, t);
        return t;
    case O_ATAN2:
    case O_HYPOT:
        count(c, x, 2);
        if (!is_float(t)) break;
        expect(c, x, 0, t);
        expect(c, x, 1, t);
        return t;
    case O_BAND:
    case O_BOR:
    case O_BXOR:
    case O_SHL:
    case O_SHR:
    case O_WADD:
    case O_WMUL:
        count(c, x, 2);
        if (!is_int(t)) break;
        expect(c, x, 0, t);
        expect(c, x, 1, t);
        return t;
    case O_CLONE:
        count(c, x, 1);
        t = use(c, x, 0);
        if (!core_holds(t) || c->f->proven) break;
        return t;
    case O_NEG:
    case O_ABS:
        count(c, x, 1);
        if (!is_num(t) || (is_int(t) && !is_signed(t))) break;
        expect(c, x, 0, t);
        return t;
    case O_SQRT:
    case O_SIN:
    case O_COS:
    case O_EXP:
    case O_LOG:
    case O_ROUND:
    case O_TAN:
    case O_ASIN:
    case O_ACOS:
    case O_ATAN:
    case O_SINH:
    case O_COSH:
    case O_TANH:
    case O_EXPM1:
    case O_LOG1P:
    case O_CBRT:
    case O_ERF:
    case O_ERFC:
    case O_GAMMA:
    case O_LGAMMA:
    case O_FLOOR:
        count(c, x, 1);
        if (!is_float(t)) break;
        expect(c, x, 0, t);
        return t;
    case O_EQ:
    case O_NE:
        count(c, x, 2);
        if (!is_num(t) && t != flag && !is_text(t)) break;
        expect(c, x, 0, t);
        expect(c, x, 1, t);
        return flag;
    case O_LT:
    case O_LE:
    case O_GT:
    case O_GE:
        count(c, x, 2);
        if (!is_num(t) && !is_text(t)) break;
        expect(c, x, 0, t);
        expect(c, x, 1, t);
        return flag;
    case O_HASH:
        count(c, x, 1);
        if (!is_num(t) && t != flag && !is_text(t)) break;
        expect(c, x, 0, t);
        return &ly_type[T_U64];
    case O_AND:
        count(c, x, 2);
        expect(c, x, 0, flag);
        expect(c, x, 1, flag);
        return flag;
    case O_NOT:
        count(c, x, 1);
        expect(c, x, 0, flag);
        return flag;
    case O_FROM: {
        count(c, x, 1);
        const Type *g = use(c, x, 0);
        if (!is_num(t) || !is_num(g) || (is_int(t) && is_float(g) && c->f->proven)) break;
        return t;
    }
    case O_LOAD: {
        count(c, x, 2);
        const Type *g = use(c, x, 0);
        if (g->kind != T_ARRAY) break;
        index_of(c, x, 1);
        return g->elem;
    }
    case O_SIZE:
        count(c, x, 1);
        if (use(c, x, 0)->kind != T_ARRAY || (t->kind != T_I32 && t->kind != T_I64)) break;
        return t;
    case O_GET:
        count(c, x, 1);
        if (x->npath < 1) break;
        return steps(c, x, use(c, x, 0), x->path, x->npath, true);
    case O_MAKE:
        if (t->kind != T_STRUCT) break;
        count(c, x, t->nfield);
        for (int i = 0; i < x->narg; i++) expect(c, x, i, t->ftype[i]);
        given_away(c, x);
        return t;
    case O_LIST:
        if (t->kind != T_ARRAY || !x->narg) break;
        for (int i = 0; i < x->narg; i++) expect(c, x, i, t->elem);
        given_away(c, x);
        return t;
    case O_FILL:
        count(c, x, 2);
        if (t->kind != T_ARRAY || (c->f->proven && !in_frame(x, c->f))) break;
        expect(c, x, 0, ly_int);
        expect(c, x, 1, t->elem);
        given_away(c, x);
        return t;
    case O_WRITTEN:
        count(c, x, 0);
        if (c->gathers-- < 1)
            BAD(c, x,
                "no text was begun here in %s; gather() does that, and both are words of Core. To put values into a "
                "text, write \"{x}\"",
                c->f->name);
        if (!is_text(t) || c->f->proven) break;
        return t;
    case O_BYTES:
        count(c, x, 1);
        if (!is_text(t) || c->f->proven) break;
        expect(c, x, 0, ly_text);
        return x->out->type->elem == &ly_type[T_U8] && is_list(x->out->type) ? x->out->type : flag;
    case O_WORDS: {
        count(c, x, 1);
        const Type *g = use(c, x, 0);
        if (!is_text(t) || c->f->proven || !is_list(g) || g->elem != &ly_type[T_U8]) break;
        return t;
    }
    case O_TO_BYTES: { /* only what has a place in C, and only as bytes */
        count(c, x, 1);
        int size, align;
        const char *wrong = NULL;
        const Type *g = use(c, x, 0), *out = x->out->type;
        if (c->f->proven || g != t || !is_list(out) || out->elem != &ly_type[T_U8] ||
            !core_in_c(c->ly->arena, is_list(t) ? t->elem : t, &size, &align, &wrong))
            break;
        return out;
    }
    case O_FROM_BYTES: {
        count(c, x, 1);
        int size, align;
        const char *wrong = NULL;
        const Type *g = use(c, x, 0);
        if (c->f->proven || !is_list(g) || g->elem != &ly_type[T_U8] ||
            !core_in_c(c->ly->arena, is_list(t) ? t->elem : t, &size, &align, &wrong))
            break;
        return t;
    }
    case O_EACH: {
        const Function *g = x->callee;
        if (c->f->proven || !g || t->kind != T_ARRAY || t->elem != g->ret || g->nparam < 1 || x->narg != g->nparam + 1) break;
        const Type *i = g->param[0].v->type;
        if (!is_int(i)) break;
        expect(c, x, 0, i);
        expect(c, x, 1, i);
        for (int k = 0; k < g->nparam; k++) {
            if (g->param[k].v->var) BAD(c, x, "Core error in %s: a parallel pass cannot change '%s'", c->f->name, g->param[k].v->name);
            if (k) expect(c, x, k + 1, g->param[k].v->type);
        }
        return t;
    }
    case O_ON: /* what goes over is checked by the other side, as the values of its function */
        if (c->f->proven || !x->callee || x->narg != x->callee->nparam) break;
        return t->kind == T_NOTHING ? &ly_type[T_BOOL] : t;
    case O_HOST:
        for (int i = 0; i < x->narg; i++) expect(c, x, i, ly_text);
        return x->out->type;
    case O_ROOM:
        count(c, x, 0);
        if (t->kind != T_ARRAY || c->f->proven || !x->out || !x->out->var || !x->out->grows) break;
        return t;
    case O_EITHER: {
        if (c->f->proven)
            BAD(c, x, "%s is proven; values that can be one thing or another are not supported there yet", c->f->name);
        if (t->kind != T_CHOICE || x->slot < 0 || x->slot >= t->nfield) break;
        const Type *w = t->ftype[x->slot];
        if (w->kind == T_NOTHING) count(c, x, 0);
        else {
            count(c, x, 1);
            expect(c, x, 0, w);
            given_away(c, x);
        }
        return t;
    }
    case O_CALL: {
        const Function *g = x->callee;
        if (x->narg < g->nparam || (!x->in && x->narg != g->nparam))
            BAD(c, x, "Core error in %s: %s takes %d values, not %d", c->f->name, g->name, g->nparam, x->narg);
        if (c->f->proven && !g->proven)
            BAD(c, x, "%s is proven, so it cannot call %s, which is not", c->f->name, g->name);
        for (int i = 0; i < g->nparam; i++) {
            const Value *p = g->param[i].v;
            if (!p->var) {
                expect(c, x, i, p->type);
                continue;
            }
            if (x->arg[i].kind != A_VALUE)
                BAD(c, x, "Core error in %s: %s changes '%s', which is not a var", c->f->name, g->name, p->name);
            const Value *v = x->arg[i].v;
            int n = x->in ? x->in[i].npath : 0;
            if (place(c, x, v, n ? x->in[i].path : NULL, n) != p->type || (!n && p->grows && !v->grows))
                BAD(c, x, "Core error in %s: '%s' does not fit '%s' of %s", c->f->name, v->name, p->name, g->name);
            for (int j = 0; j < g->nparam; j++)
                if (j != i && x->arg[j].kind == A_VALUE) {
                    if (x->arg[j].v == v && !(x->in && g->param[j].v->var &&
                                              ways_part(x->in[i].path, x->in[i].npath, x->in[j].path, x->in[j].npath)))
                        BAD(c, x, "'%s' is handed to %s twice while it can be changed", v->name, g->name);
                    if (!g->param[j].v->var && lender(c, &x->arg[j]) == v->id) shares(c, x, c->first[x->arg[j].v->id]);
                }
        }
        for (int i = 0; i < g->nparam; i++)
            if (g->param[i].v->var) changes(c, x->arg[i].v);
        return g->ret;
    }
    default: break;
    }
    BAD(c, x, "Core error in %s: '%s' does not work on %s", c->f->name, op_name[x->op], t ? t->name : "this type");
}
static void meet(unsigned char *a, const unsigned char *b, bool *any, size_t n) {
    if (*any)
        for (size_t j = 0; j < n; j++) a[j] &= b[j];
    else memcpy(a, b, n);
    *any = true;
}
/* Returns true if control can reach the end of the block. */
/* A text is begun and finished in the same block, and nobody leaves in between: otherwise what is printed later would vanish into it. */
static void finished(C *c, const Instr *x, int before) {
    if (c->gathers != before)
        BAD(c, x, "%s begins a text with gather() here and does not finish it in the same block with Text.written()",
            c->f->name);
}
static bool block(C *c, const Block *b) {
    const int before = c->gathers;
    for (int i = 0; i < b->n; i++) {
        const Instr *x = b->at[i];
        bool more = true;
        size_t n = (size_t)c->f->nvalue;
        switch (x->kind) {
        case I_LET: {
            const Type *t = operation(c, x);
            if (x->out->id < 0 || x->out->id >= c->f->nvalue || c->known[x->out->id])
                BAD(c, x, "Core error in %s: '%s' is made twice", c->f->name, x->out->name);
            if (t != x->out->type || t->kind == T_NOTHING)
                BAD(c, x, "Core error in %s: '%s' is %s, but its value is %s", c->f->name, x->out->name,
                    x->out->type->name, t->name);
            if (x->out->grows != (x->op == O_ROOM))
                BAD(c, x, "Core error in %s: only a list made with room can grow", c->f->name);
            if (c->f->proven && t->kind != T_ARRAY && core_holds(t))
                BAD(c, x, "%s is proven; types that hold lists are not supported there yet", c->f->name);
            if (t->kind == T_ARRAY && x->out->var && !x->out->grows &&
                (x->op == O_GET || x->op == O_LOAD || core_holds(t->elem)))
                BAD(c, x, "Core error in %s: '%s' cannot be changed in place", c->f->name, x->out->name);
            c->known[x->out->id] = x->out;
            if ((x->op == O_COPY || x->op == O_GET || x->op == O_LOAD) && core_holds(t) && !x->out->var)
                borrow(c, x->out, &x->arg[0]);
            c->ready[x->out->id] = x->op != O_LATER;
            break;
        }
        case I_CALL:
            if (x->op != O_CALL) BAD(c, x, "Core error in %s: a value is dropped", c->f->name);
            operation(c, x);
            break;
        case I_SET:
            name(c, x, x->out);
            if (!x->out->var) BAD(c, x, "Core error in %s: '%s' cannot change", c->f->name, x->out->name);
            if (x->out->type->kind == T_ARRAY && !x->out->grows)
                BAD(c, x, "Core error in %s: only a list made with room can be replaced", c->f->name);
            expect(c, x, 0, x->out->type);
            changes(c, x->out);
            c->ready[x->out->id] = 1;
            break;
        case I_SETFIELD: {
            const Type *t = place(c, x, x->out, x->path, x->npath);
            if (x->npath < 1 || x->path[x->npath - 1] < 0)
                BAD(c, x, "Core error in %s: this names no field", c->f->name);
            expect(c, x, 0, t);
            changes(c, x->out);
            break;
        }
        case I_STORE: {
            if (x->narg < 3 || x->arg[0].kind != A_VALUE)
                BAD(c, x, "Core error in %s: store needs an array", c->f->name);
            const Type *t = place(c, x, x->arg[0].v, x->path, x->npath);
            if (t->kind != T_ARRAY) BAD(c, x, "Core error in %s: store needs an array", c->f->name);
            index_of(c, x, 1);
            expect(c, x, 2, t->elem);
            if (x->npath || core_holds(t->elem)) changes(c, x->arg[0].v);
            break;
        }
        case I_ADD: {
            if (x->narg < 2 || x->arg[0].kind != A_VALUE) BAD(c, x, "Core error in %s: add needs a list", c->f->name);
            const Value *v = x->arg[0].v;
            const Type *t = place(c, x, v, x->path, x->npath);
            if (t->kind != T_ARRAY || (!x->npath && !v->grows))
                BAD(c, x, "Core error in %s: only a list made with room can grow", c->f->name);
            expect(c, x, 1, t->elem);
            changes(c, v);
            break;
        }
        case I_SHORTEN: {
            if (x->narg < 2 || x->arg[0].kind != A_VALUE)
                BAD(c, x, "Core error in %s: shorten needs a list", c->f->name);
            const Value *v = x->arg[0].v;
            const Type *t = place(c, x, v, x->path, x->npath);
            if (t->kind != T_ARRAY || (!x->npath && !v->grows))
                BAD(c, x, "Core error in %s: only a list made with room can get shorter", c->f->name);
            expect(c, x, 1, ly_int);
            changes(c, v);
            break;
        }
        case I_WRITE: {
            const Type *t = use(c, x, 0);
            if (t->kind >= T_ARRAY && !is_text(t))
                BAD(c, x, "Core error in %s: only numbers, text and yes-or-no can be written", c->f->name);
            break;
        }
        case I_CHECK: expect(c, x, 0, &ly_type[T_BOOL]); break;
        case I_RETURN:
            finished(c, x, 0);
            if (c->f->ret->kind == T_NOTHING ? x->narg != 0 : x->narg != 1)
                BAD(c, x, "Core error in %s: wrong number of results", c->f->name);
            if (x->narg) expect(c, x, 0, c->f->ret);
            more = false;
            break;
        case I_BREAK:
        case I_CONTINUE:
            if (!c->loops) BAD(c, x, "Core error in %s: this is not inside a loop", c->f->name);
            finished(c, x, c->outside);
            more = false;
            break;
        case I_IF: {
            expect(c, x, 0, &ly_type[T_BOOL]);
            unsigned char *start = arena_get(c->ly->arena, n), *yes = arena_get(c->ly->arena, n), *now = c->ready;
            memcpy(start, now, n);
            bool a = block(c, x->yes);
            memcpy(yes, c->ready, n);
            memcpy(c->ready, start, n);
            bool b2 = x->no ? block(c, x->no) : true;
            if (a && b2)
                for (size_t j = 0; j < n; j++) c->ready[j] &= yes[j];
            else if (a) memcpy(c->ready, yes, n);
            for (size_t j = 0; j < n; j++)
                if (!start[j] && !(c->known[j] && c->ready[j])) c->ready[j] = 0;
            more = a || b2;
            break;
        }
        case I_LOOP: {
            unsigned char *start = arena_get(c->ly->arena, n);
            memcpy(start, c->ready, n);
            changes_in(c, x->yes);
            c->loops++;
            int around = c->outside;
            c->outside = c->gathers;
            block(c, x->yes);
            c->outside = around;
            c->loops--;
            memcpy(c->ready, start, n);
            more = core_leaves(x->yes);
            break; /* what a pass makes is gone afterwards */
        }
        case I_BLOCK: {
            if (c->f->proven) BAD(c, x, "%s is proven; try and catch are not supported there yet", c->f->name);
            Open o = {c->open, x, arena_get(c->ly->arena, n), false, c->gathers};
            c->open = &o;
            if (block(c, x->yes)) meet(o.ready, c->ready, &o.left, n);
            c->open = o.up;
            memcpy(c->ready, o.ready, n);
            more = o.left;
            break;
        }
        case I_LEAVE: {
            Open *o = c->open;
            while (o && o->block != x->to) o = o->up;
            if (!o) BAD(c, x, "Core error in %s: this leaves a block it is not in", c->f->name);
            finished(c, x, o->gathers);
            meet(o->ready, c->ready, &o->left, n);
            more = false;
            break;
        }
        case I_MATCH: {
            const Type *t = use(c, x, 0);
            if (t->kind != T_CHOICE || x->narm != t->nfield)
                BAD(c, x, "Core error in %s: this match does not fit its value", c->f->name);
            if (c->f->proven)
                BAD(c, x, "%s is proven; values that can be one thing or another are not supported there yet",
                    c->f->name);
            unsigned char *start = arena_get(c->ly->arena, n), *end = arena_get(c->ly->arena, n);
            bool any = false;
            memcpy(start, c->ready, n);
            for (int k = 0; k <= x->narm; k++) {
                const Block *a = k < x->narm ? x->arm[k] : x->no;
                if (!a) {
                    if (k < x->narm && !x->no)
                        BAD(c, x, "Core error in %s: this match leaves out %s", c->f->name, t->ftype[k]->name);
                    continue;
                }
                memcpy(c->ready, start, n);
                const Value *v = k < x->narm ? x->bind[k] : NULL;
                if (k < x->narm &&
                    (v ? v->type != t->ftype[k] || v->var || v->id < 0 || v->id >= c->f->nvalue || c->known[v->id]
                       : t->ftype[k]->kind != T_NOTHING))
                    BAD(c, x, "Core error in %s: a match gives a name to the wrong thing", c->f->name);
                if (v) {
                    c->known[v->id] = v;
                    c->ready[v->id] = 1;
                    borrow(c, v, x->arg);
                }
                if (block(c, a)) meet(end, c->ready, &any, n);
            }
            memcpy(c->ready, end, n);
            more = any;
            break;
        }
        case I_TRAIL:
            if (x->slot < TRAIL_START || x->slot > TRAIL_RESUME || !x->text)
                BAD(c, x, "Core error in %s: this is not a step of a trail", c->f->name);
            break;
        case I_DIVERT: break;
        case I_GATHER: c->gathers++; break;
        case I_NAMES:
            for (int k = 0; k < x->narg; k++) use(c, x, k);
            break;
        case I_STOP: more = false; break;
        }
        if (!more) {
            if (i + 1 < b->n) BAD(c, b->at[i + 1], "Core error in %s: this line can never run", c->f->name);
            c->gathers = before; /* whoever leaves has finished, or has stopped the program */
            return false;
        }
    }
    if (b->n) finished(c, b->at[b->n - 1], before);
    return true;
}
static int look(Ly *ly, Function *f, bool asking) {
    Arena *mine = arena_new(), *keep = ly->arena;
    jmp_buf outer;
    memcpy(&outer, &ly->escape, sizeof outer);
    if (setjmp(ly->escape)) {
        ly->arena = keep;
        arena_free(mine);
        memcpy(&ly->escape, &outer, sizeof outer);
        longjmp(ly->escape, 1);
    }
    ly->arena = mine;
    volatile int found = -1;
    jmp_buf ask;
    static PER_THREAD C c;
    c = (C){.ly = ly,
            .f = f,
            .from = arena_get(mine, ((size_t)f->nvalue + 1) * sizeof(int)),
            .first = arena_get(mine, ((size_t)f->nvalue + 1) * sizeof(int)),
            .stale = arena_get(mine, (size_t)f->nvalue + 1),
            .known = arena_get(mine, ((size_t)f->nvalue + 1) * sizeof(Value *)),
            .ready = arena_get(mine, (size_t)f->nvalue + 1)};
    for (int i = 0; i < f->nparam; i++) {
        Param *p = &f->param[i];
        if (p->v->lent != (p->v->var && (p->v->type->kind != T_ARRAY || p->v->grows)) ||
            (p->v->var && p->v->type->kind == T_ARRAY && core_holds(p->v->type->elem) && !p->v->grows))
            ly_fail(ly, f->line, 0, "Core error in %s: '%s' is handed over in the wrong way", f->name, p->v->name);
        c.known[p->v->id] = p->v;
        c.ready[p->v->id] = 1;
        if (p->size) {
            c.known[p->size->id] = p->size;
            c.ready[p->size->id] = 1;
        }
    }
    for (int i = 0; i < f->nvalue; i++) c.from[i] = -1;
    if (asking) {
        c.ask = &ask;
        if (setjmp(ask)) {
            found = c.found;
            goto done;
        }
    }
    if (block(&c, f->body) && f->ret->kind != T_NOTHING)
        ly_fail(ly, f->line, 0, "%s does not give a result on every path", f->name);
done:
    ly->arena = keep;
    arena_free(mine);
    memcpy(&ly->escape, &outer, sizeof outer);
    return found;
}
void core_check(Ly *ly, Function *f) { look(ly, f, false); }
int core_stale(Ly *ly, Function *f) { return look(ly, f, true); }
