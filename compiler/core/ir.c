/* Core, the custom IR: types, and the text form. Core text is itself valid Lily, so it can be read back. */
#include "compile.h"
#include <stdlib.h>
#include <string.h>
#define X(a, b) b,
const char *const op_name[O_COUNT] = {OPS(X)};
#undef X
PER_THREAD Context *ly_context;
void context_begin(Context *c, const Target *machine) {
    static const char *const name[T_NOTHING + 1] = {
        [T_I2] = "i2",   [T_I4] = "i4",   [T_I8] = "i8",   [T_I16] = "i16",   [T_I32] = "i32",    [T_I64] = "i64",
        [T_U2] = "u2",   [T_U4] = "u4",   [T_U8] = "u8",   [T_U16] = "u16",   [T_U32] = "u32",    [T_U64] = "u64",
        [T_F32] = "f32", [T_F64] = "f64", [T_BOOL] = "Bool", [T_WORDS] = "Text", [T_NOTHING] = "nothing"};
    *c = (Context){.target = machine, .none = {.kind = T_STRUCT, .name = "none", .id = -1}};
    for (int i = 0; i <= T_NOTHING; i++) c->base[i] = (Type){.kind = (TypeKind)i, .name = name[i]};
    c->base[T_WORDS].kind = T_ARRAY;
    c->base[T_WORDS].elem = &c->base[T_U8];
    c->base[T_WORDS].words = true;
    for (int i = 0; i < T_NOTHING; i++) c->lists[i] = (Type){.kind = T_ARRAY, .name = "Array", .elem = &c->base[i]};
}
Context *context_enter(Context *c) {
    Context *was = ly_context;
    ly_context = c;
    return was;
}
Type *type_base(const char *s) {
    for (int i = 0; i < T_NOTHING; i++)
        if (!strcmp(ly_type[i].name, s)) return &ly_type[i];
    if (!strcmp(s, "none")) return &ly_none;
    if (!strcmp(s, "Int") && ly_target) return ly_int; /* what these two are, the context says */
    return !strcmp(s, "Real") && ly_target ? ly_real : NULL;
}
Type *type_array(Ly *ly, Type *elem) {
    if (elem->kind < T_NOTHING) return &ly_context->lists[elem->kind];
    if (!elem->array_of) {
        Type *t = arena_get(ly->arena, sizeof *t);
        t->kind = T_ARRAY;
        t->name = "Array";
        t->elem = elem;
        elem->array_of = t;
    }
    return elem->array_of;
}
const char *core_words(Arena *a, const char *s, size_t n) {
    uint64_t *at = arena_get(a, 2 * sizeof *at + n + 1);
    char *c = (char *)(at + 2);
    memcpy(at, &c, sizeof c); /* as the interpreter reads it, also where an address has 4 bytes */
    at[1] = n;
    memcpy(c, s, n);
    return c;
}
bool int_fits(int64_t v, bool big, const Type *t) {
    int b = type_bits(t);
    if (big) return b == 64 && !is_signed(t);
    return b == 64        ? is_signed(t) || v >= 0
           : is_signed(t) ? v >= -((int64_t)1 << (b - 1)) && v < (int64_t)1 << (b - 1)
                          : v >= 0 && v < (int64_t)1 << b;
}
void core_print_type(Buf *b, const Type *t) {
    if (can_fail(t)) {
        bool maybe = t->nfield == 2 && t->ftype[1] == &ly_none;
        for (int i = 0; i < t->nfield - maybe; i++) {
            if (i) buf_fmt(b, " or ");
            core_print_type(b, t->ftype[i]);
        }
        if (maybe) buf_fmt(b, "?");
        return;
    }
    if (!is_list(t)) {
        buf_fmt(b, "%s", t->name);
        return;
    }
    buf_fmt(b, "Array[");
    core_print_type(b, t->elem);
    buf_fmt(b, "]");
}
/* The name a reader knows a type by, for messages: Int and Real rather than i64 and f64. */
const char *type_said(const Type *t) { return t == ly_int ? "Int" : t == ly_real ? "Real" : t->name; }
static void atom(Buf *b, const Atom *a) { buf_fmt(b, "%s", a->kind == A_VALUE ? a->v->name : a->text); }
static void atoms(Buf *b, const Instr *x, int from) {
    for (int i = from; i < x->narg; i++) {
        if (i > from) buf_fmt(b, ", ");
        atom(b, &x->arg[i]);
    }
}
static void steps(Buf *b, const Instr *x, const Type *t, const int *p, int n) {
    for (int i = 0; i < n; i++) {
        if (p[i] < 0) {
            buf_fmt(b, "[");
            atom(b, &x->arg[-p[i] - 1]);
            buf_fmt(b, "]");
            t = t->elem;
        } else {
            buf_fmt(b, ".%s", t->field[p[i]]);
            t = t->ftype[p[i]];
        }
    }
}
static void path(Buf *b, const Instr *x, const Type *t) { steps(b, x, t, x->path, x->npath); }
void core_quoted(Buf *b, const char *s, size_t n) { /* a text as the source would write it */
    buf_fmt(b, "\"");
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '\n') buf_fmt(b, "\\n");
        else if (c == '\t') buf_fmt(b, "\\t");
        else if (c < 32 || c == 127) buf_fmt(b, "\\x%02x", c);
        else buf_fmt(b, strchr("\"\\{}", c) ? "\\%c" : "%c", c);
    }
    buf_fmt(b, "\"");
}
static PER_THREAD bool spoken;                       /* for people, and not for Core */
static void data(Buf *b, const Data *d) { /* as the source would write it */
    const Type *t = d->type;
    if (t->kind == T_CHOICE) {
        if (t->ftype[d->which]->kind != T_NOTHING) data(b, d->kid[0]);
        return;
    }
    if (t->kind == T_BOOL) buf_fmt(b, d->i ? "true" : "false");
    else if (is_text(t)) core_quoted(b, d->text, (size_t)d->n);
    else if (is_float(t) && d->f - d->f != 0)
        buf_fmt(b, d->f != d->f ? "(0.0 / 0.0)" : d->f > 0 ? "(1.0 / 0.0)" : "(-1.0 / 0.0)");
    else if (is_float(t)) {
        char s[40];
        snprintf(s, sizeof s, "%.17g", d->f);
        buf_fmt(b, strpbrk(s, ".en") ? "%s" : "%s.0", s);
    } else if (is_int(t)) {
        if (is_signed(t)) buf_fmt(b, "%lld", (long long)d->i);
        else buf_fmt(b, "%llu", (unsigned long long)d->u);
    } else {
        if (t->kind == T_STRUCT) {
            if (spoken) type_say(b, t);
            else buf_fmt(b, "%s", t->name);
            if (d->n) buf_fmt(b, "(");
        } else buf_fmt(b, "[");
        for (long long i = 0; i < d->n; i++) {
            if (i) buf_fmt(b, ", ");
            data(b, t->kind == T_STRUCT && t->boxed && t->boxed[i] && d->kid[i]->n ? d->kid[i]->kid[0] : d->kid[i]);
        }
        if (t->kind == T_ARRAY || d->n) buf_fmt(b, t->kind == T_ARRAY ? "]" : ")");
    }
}
void core_data(Buf *b, const Data *d) {
    spoken = true;
    data(b, d);
    spoken = false;
}
static void operation(Buf *b, const Instr *x) {
    switch (x->op) {
    case O_COPY: atom(b, x->arg); break;
    case O_LATER: buf_fmt(b, "..."); break;
    case O_DATA:
        buf_fmt(b, "@");
        data(b, x->data);
        break;
    case O_CALL:
        buf_fmt(b, "%s(", x->callee->name);
        for (int i = 0; i < x->callee->nparam; i++) {
            if (i) buf_fmt(b, ", ");
            if (x->callee->param[i].v->var) buf_fmt(b, "var ");
            atom(b, &x->arg[i]);
            if (x->in) steps(b, x, x->arg[i].type, x->in[i].path, x->in[i].npath);
        }
        buf_fmt(b, ")");
        break;
    case O_MAKE:
        core_print_type(b, x->type);
        buf_fmt(b, "(");
        atoms(b, x, 0);
        buf_fmt(b, ")");
        break;
    case O_LIST:
        buf_fmt(b, "[");
        atoms(b, x, 0);
        buf_fmt(b, "]");
        break;
    case O_GET:
        atom(b, x->arg);
        path(b, x, x->arg->type);
        break;
    case O_FILL: /* written the way the function is called, with the value first */
        buf_fmt(b, "%s(", op_name[x->op]);
        atom(b, &x->arg[1]);
        buf_fmt(b, ", ");
        atom(b, x->arg);
        buf_fmt(b, ")");
        break;
    case O_LOAD:
    case O_SIZE:
    case O_CLONE:
    case O_TO_BYTES:
    case O_FROM_BYTES:
        buf_fmt(b, "%s(", x->op == O_CLONE && x->slot ? "frozen" : op_name[x->op]);
        atoms(b, x, 0);
        buf_fmt(b, ")");
        break;
    case O_EACH: /* parallel for ys_place in a..<b: one_pass(ys_place, xs) */
        buf_fmt(b, "parallel for %s_place in ", x->out->name);
        atom(b, x->arg);
        buf_fmt(b, x->slot ? ".." : "..<");
        atom(b, &x->arg[1]);
        buf_fmt(b, ": %s(%s_place", x->callee->name, x->out->name);
        for (int i = 2; i < x->narg; i++) {
            buf_fmt(b, ", ");
            atom(b, &x->arg[i]);
        }
        buf_fmt(b, ")");
        break;
    case O_ON:
        buf_fmt(b, "in context ");
        for (const char *s = x->callee->core->context->target->name; *s; s++) buf_add(b, *s == '-' ? "_" : s, 1);
        buf_fmt(b, ": %s(", x->callee->name);
        atoms(b, x, 0);
        buf_fmt(b, ")");
        break;
    case O_HOST:
        buf_fmt(b, "host(%d", x->slot);
        if (x->narg) buf_fmt(b, ", ");
        atoms(b, x, 0);
        buf_fmt(b, ")");
        break;
    case O_EITHER:
        buf_fmt(b, "either(");
        atoms(b, x, 0);
        buf_fmt(b, ")");
        break;
    case O_FROM:
        buf_fmt(b, "%s.from_%s(", x->type->name, x->arg->type->name);
        atom(b, x->arg);
        buf_fmt(b, ")");
        break;
    default:
        buf_fmt(b, "%s.%s(", x->type->name, op_name[x->op]);
        atoms(b, x, 0);
        buf_fmt(b, ")");
    }
}
static void block(Buf *b, const Block *k, int d);
static void quoted(Buf *b, const char *s) { core_quoted(b, s, strlen(s)); }
static void instr(Buf *b, const Instr *x, int d) {
    buf_fmt(b, "%*s", d * 4, "");
    switch (x->kind) {
    case I_LET:
        buf_fmt(b, "%s%s: ", x->out->var ? "var " : "", x->out->name);
        core_print_type(b, x->out->type);
        buf_fmt(b, " = ");
        operation(b, x);
        break;
    case I_CALL: operation(b, x); break;
    case I_SET:
        buf_fmt(b, "%s = ", x->out->name);
        atom(b, x->arg);
        break;
    case I_SETFIELD:
        buf_fmt(b, "%s", x->out->name);
        path(b, x, x->out->type);
        buf_fmt(b, " = ");
        atom(b, x->arg);
        break;
    case I_STORE:
        buf_fmt(b, "store(");
        atom(b, x->arg);
        path(b, x, x->arg[0].type);
        buf_fmt(b, ", ");
        atom(b, &x->arg[1]);
        buf_fmt(b, ", ");
        atom(b, &x->arg[2]);
        buf_fmt(b, ")");
        break;
    case I_ADD:
        buf_fmt(b, "add(");
        atom(b, x->arg);
        path(b, x, x->arg[0].type);
        buf_fmt(b, ", ");
        atom(b, &x->arg[1]);
        buf_fmt(b, ")");
        break;
    case I_SHORTEN:
        buf_fmt(b, "shorten(");
        atom(b, x->arg);
        path(b, x, x->arg[0].type);
        buf_fmt(b, ", ");
        atom(b, &x->arg[1]);
        buf_fmt(b, ")");
        break;
    case I_WRITE:
        buf_fmt(b, x->slot ? "writewords(" : "write(");
        atom(b, x->arg);
        buf_fmt(b, ")");
        break;
    case I_CHECK:
        buf_fmt(b, "check(");
        atom(b, x->arg);
        buf_fmt(b, ", ");
        quoted(b, x->text);
        buf_fmt(b, ")");
        break;
    case I_TRAIL:
        buf_fmt(b, "trail(");
        quoted(b, x->text ? x->text : "");
        buf_fmt(b, ", %d)", x->slot);
        break;
    case I_DIVERT: buf_fmt(b, "divert()"); break;
    case I_GATHER: buf_fmt(b, "gather()"); break;
    case I_NAMES: buf_fmt(b, "pass()"); break;
    case I_STOP: buf_fmt(b, x->slot ? "stop(%d)" : "stop()", x->slot); break;
    case I_LEAVE: buf_fmt(b, "leave(%s)", x->to->text); break;
    case I_BREAK: buf_fmt(b, "break"); break;
    case I_CONTINUE: buf_fmt(b, "continue"); break;
    case I_RETURN:
        buf_fmt(b, x->narg ? "return " : "return");
        if (x->narg) atom(b, x->arg);
        break;
    case I_IF:
        buf_fmt(b, "if ");
        atom(b, x->arg);
        buf_fmt(b, ":\n");
        block(b, x->yes, d + 1);
        if (x->no && x->no->n) {
            buf_fmt(b, "%*selse:\n", d * 4, "");
            block(b, x->no, d + 1);
        }
        return;
    case I_BLOCK:
        buf_fmt(b, "with exit = %s:\n", x->text);
        block(b, x->yes, d + 1);
        return;
    case I_MATCH:
        buf_fmt(b, "match ");
        atom(b, x->arg);
        buf_fmt(b, ":\n");
        for (int i = 0; i < x->narm; i++)
            if (x->arm[i]) {
                buf_fmt(b, "%*s", d * 4 + 4, "");
                if (x->bind[i]) {
                    buf_fmt(b, "(%s: ", x->bind[i]->name);
                    core_print_type(b, x->bind[i]->type);
                    buf_fmt(b, "):\n");
                } else buf_fmt(b, "nothing:\n");
                block(b, x->arm[i], d + 2);
            }
        if (x->no) {
            buf_fmt(b, "%*selse:\n", d * 4 + 4, "");
            block(b, x->no, d + 2);
        }
        return;
    case I_LOOP:
        buf_fmt(b, "while true");
        for (int i = 0; i < x->nwhere; i++) {
            buf_fmt(b, i ? ", " : " where ");
            node_show(b, x->where[i]);
        }
        buf_fmt(b, ":\n");
        block(b, x->yes, d + 1);
        return;
    }
    buf_fmt(b, "\n");
}
static void block(Buf *b, const Block *k, int d) {
    if (!k->n) buf_fmt(b, "%*spass()\n", d * 4, "");
    for (int i = 0; i < k->n; i++) instr(b, k->at[i], d);
}
void core_print(Buf *b, const Function *f) {
    buf_fmt(b, "%s%s%s(", f->proven ? "proven " : "", f->exported ? "public " : "", f->name);
    for (int i = 0; i < f->nparam; i++) {
        const Param *p = &f->param[i];
        buf_fmt(b, "%s%s: %s", i ? ", " : "", p->v->name, p->v->var ? "var " : "");
        if (p->v->type->kind == T_ARRAY && (p->size || p->fixed >= 0)) {
            buf_fmt(b, "Array[");
            core_print_type(b, p->v->type->elem);
            if (p->size) buf_fmt(b, ", %s]", p->size->name);
            else buf_fmt(b, ", %lld]", p->fixed);
        } else core_print_type(b, p->v->type);
    }
    buf_fmt(b, ")");
    if (f->ret->kind == T_NOTHING) buf_fmt(b, " -> nothing");
    else {
        buf_fmt(b, f->result ? " -> (%s: " : " -> ", f->result);
        core_print_type(b, f->ret);
        if (f->result) buf_fmt(b, ")");
    }
    for (int i = 0; i < f->nwhere; i++) {
        buf_fmt(b, i ? ", " : " where ");
        node_show(b, f->where[i]);
    }
    if (f->library) {
        buf_fmt(b, " = foreign(");
        if (f->finder) buf_fmt(b, "%s()", f->finder->name);
        else quoted(b, f->library);
        buf_fmt(b, ", ");
        quoted(b, f->symbol);
        if (f->before_dots < f->nparam) buf_fmt(b, ", %d", f->before_dots);
        buf_fmt(b, ")\n");
        return;
    }
    buf_fmt(b, ":\n");
    block(b, f->body, 1);
}
/* Every value is made of cells. A number is one, a Text is two (where it is, how long), a type is its fields in a row, and a choice is
   which one it is and then room for the largest. What is shared, a list or a `mutable type`, is one: where it is. A type without fields takes one too, so that a list of them has a size. */
int core_cells(const Type *t) {
    if (t->cells) return t->cells;
    long long n = 0;
    if (t->kind == T_ARRAY) n = t->words ? 2 : 1;
    else if (t->mutable) n = 1;
    else if (t->kind == T_CHOICE) {
        for (int i = 0; i < t->nfield; i++) {
            int k = t->ftype[i]->kind == T_NOTHING ? 0 : core_cells(t->ftype[i]);
            if (k > n) n = k;
        }
        n++;
    } else if (t->kind == T_STRUCT)
        for (int i = 0; i < t->nfield && n <= MOST_CELLS; i++) n += core_cells(t->ftype[i]);
    if (n < 1) n = 1;
    if (n > MOST_CELLS) n = MOST_CELLS + 1;
    if (t->nfield >= 0 && !t->arrow) ((Type *)t)->cells = (int)n;
    return (int)n;
}
bool core_holds(const Type *t) {
    if (t->kind == T_ARRAY || t->mutable) return true;
    if (t->kind != T_STRUCT && t->kind != T_CHOICE) return false;
    if (t->holds) return t->holds == 2;
    bool yes = false;
    for (int i = 0; i < t->nfield; i++) yes |= core_holds(t->ftype[i]);
    if (t->nfield >= 0) ((Type *)t)->holds = yes ? 2 : 1;
    return yes;
}
bool core_shared_way(const Type *t, const int *path, int n) {
    bool boxed = false; /* a field that is kept as a list of one is still a part of the value */
    for (int i = 0; i < n; i++) {
        if (path[i] < 0) {
            if (!boxed) return true;
            boxed = false;
            t = t->elem;
        } else {
            if (t->mutable) return true;
            boxed = t->boxed && t->boxed[path[i]];
            t = t->ftype[path[i]];
        }
    }
    return t->kind == T_ARRAY && !boxed && !t->words;
}
/* Is there a way from this type back to itself? It has to go through something that can change, or nobody could ever close the circle. */
enum { MOST_TYPES_ON_A_WAY = 400 };
typedef struct { const Type *to, *seen[MOST_TYPES_ON_A_WAY]; bool by[MOST_TYPES_ON_A_WAY]; int n; } Ring;
static bool way_back(Ring *g, const Type *t, bool changes, bool start) {
    if (t->kind != T_ARRAY && t->kind != T_STRUCT && t->kind != T_CHOICE) return false;
    if (t->arrow) return true; /* more functions may still be put into it */
    if (!start && t == g->to) return changes;
    for (int i = 0; i < g->n; i++)
        if (g->seen[i] == t && g->by[i] == changes) return false;
    if (g->n == MOST_TYPES_ON_A_WAY) return true;
    g->seen[g->n] = t;
    g->by[g->n++] = changes;
    if (t->kind == T_ARRAY) return !t->words && way_back(g, t->elem, changes, false);
    for (int i = 0; i < t->nfield; i++) {
        const Type *w = t->ftype[i];
        if (way_back(g, w, changes || w->mutable || (is_list(w) && !(t->boxed && t->boxed[i])), false)) return true;
    }
    return false;
}
bool core_rings(const Type *t) {
    if (t->rings) return t->rings == 2;
    Ring g = {.to = t};
    const bool yes = way_back(&g, t, false, true);
    ((Type *)t)->rings = yes ? 2 : 1;
    return yes;
}
bool core_makes_lists(const Block *b) {
    for (int i = 0; i < b->n; i++) {
        const Instr *x = b->at[i];
        if (x->kind == I_LET && core_holds(x->out->type) &&
            (x->op == O_CLONE || (x->op >= O_WRITTEN && x->op <= O_HOST) ||
             (x->op == O_FILL && !(x->arg[0].kind == A_INT && x->arg[0].i >= 1 && x->arg[0].i <= 64)) ||
             x->op == O_CALL || x->op == O_EACH))
            return true;
        if (x->kind == I_CALL && core_holds(x->callee->ret)) return true;
        if ((x->yes && core_makes_lists(x->yes)) || (x->no && core_makes_lists(x->no))) return true;
        for (int k = 0; k < x->narm; k++)
            if (x->arm[k] && core_makes_lists(x->arm[k])) return true;
    }
    return false;
}
void core_forget(Function *f) {
    arena_free(f->arena);
    f->arena = NULL;
    f->body = NULL;
}
/* What a program says when an operation cannot be done. zero: the divisor was zero. */
void core_trap(Buf *b, const char *file, const Instr *x, bool zero) {
    buf_fmt(b, "%s:%d: ", file, x->line);
    if (x->kind == I_CHECK) buf_fmt(b, "%s", x->text);
    else if (x->op == O_FILL && x->kind == I_LET) buf_fmt(b, "'%s' cannot make a list of that length", x->text);
    else if (x->op == O_EACH) buf_fmt(b, "no room left for what '%s' gives", x->text);
    else if (x->op == O_CLONE || (x->op >= O_WRITTEN && x->op <= O_HOST)) buf_fmt(b, "no room left for lists");
    else if (x->op == O_SHL || x->op == O_SHR) buf_fmt(b, "'%s' moves the bits too far", x->text);
    else if (x->op == O_FROM && is_float(x->arg->type))
        buf_fmt(b, "'%s' is not a whole number that fits in %s; use floor or round first", x->text, type_said(x->type));
    else if (x->kind == I_SHORTEN) buf_fmt(b, "'%s' is not possible, because the list is shorter than that", x->text);
    else if (x->op == O_LOAD && x->slot) buf_fmt(b, "there is nothing at '%s'", x->text);
    else if (x->kind == I_ADD) buf_fmt(b, "no room left for lists");
    else if (core_in_place(x) || x->op == O_LOAD || x->op == O_CALL)
        buf_fmt(b, "there is nothing at '%s', because it is outside the list", x->text);
    else if (zero) buf_fmt(b, "'%s' divides by zero", x->text);
    else buf_fmt(b, "'%s' does not fit in %s", x->text, type_said(x->type));
}
void core_sizes(Buf *b, const char *file, const Function *f, const Param *p, bool too_long) {
    buf_fmt(b, "%s:%d: ", file, f->line);
    if (too_long) buf_fmt(b, "the array '%s' of %s is too long", p->v->name, f->name);
    else if (p->size)
        buf_fmt(b, "the arrays of %s that share the length '%s' have different lengths", f->name, p->size->name);
    else buf_fmt(b, "the array '%s' of %s must have length %lld", p->v->name, f->name, p->fixed);
}
bool core_leaves(const Block *b) { /* is there a break that ends this loop? */
    for (int i = 0; i < b->n; i++) {
        const Instr *x = b->at[i];
        if (x->kind == I_BREAK) return true;
        if (x->kind != I_LOOP && ((x->yes && core_leaves(x->yes)) || (x->no && core_leaves(x->no)))) return true;
        for (int k = 0; k < x->narm; k++)
            if (x->arm[k] && core_leaves(x->arm[k])) return true;
    }
    return false;
}
