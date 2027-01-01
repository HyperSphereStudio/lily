/* What each operation of Core does: one case for each, in the order of ir.h. */
#include "inside.h"
#include "maths.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void put_int(Frame *f, const Instr *x, const Type *t, int64_t v, bool big, Cell *o) {
    if (!int_fits(v, big, t)) run_trap(f->r, f->f, x, false);
    o->i = v;
}
static double real(const Type *t, const Cell *c) { return t->kind == T_F32 ? (double)c->f : c->d; }
static int field_at(const Instr *x, const Type *t) {
    int at = 0;
    for (int i = 0; i < x->npath; i++) {
        for (int k = 0; k < x->path[i]; k++) at += run_cells(t->ftype[k]);
        t = t->ftype[x->path[i]];
    }
    return at;
}

static uint64_t mixed(uint64_t h) { /* every bit of the answer depends on every bit of h */
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9u;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBu;
    return h ^ (h >> 31);
}
static uint64_t hash(const Type *t, const Cell *a) {
    if (is_text(t)) {
        uint64_t h = 0xCBF29CE484222325u;
        for (long long i = 0; i < a[1].i; i++) h = (h ^ a[0].p[i].u) * 0x100000001B3u;
        return mixed(h);
    }
    if (t->kind == T_BOOL) return mixed(a->b ? 2 : 1);
    if (is_int(t)) return mixed(a->u + 0x9E3779B97F4A7C15u);
    double d = real(t, a) + 0.0; /* -0.0 and 0.0 are the same number */
    uint64_t u;
    memcpy(&u, &d, sizeof u);
    return mixed(u + 0x9E3779B97F4A7C15u);
}
#define REAL(name, expr_d, expr_f)                                                                                     \
    case name:                                                                                                         \
        if (t->kind == T_F64) {                                                                                        \
            double p = a->d, q = b->d;                                                                                 \
            (void)q;                                                                                                   \
            o->d = expr_d;                                                                                             \
        } else {                                                                                                       \
            float p = a->f, q = b->f;                                                                                  \
            (void)q;                                                                                                   \
            o->f = expr_f;                                                                                             \
        }                                                                                                              \
        break;
void run_operation(Frame *f, const Instr *x, Cell *o) {
    const Type *t = x->type;
    Cell ta, tb;
    const Cell *a = x->narg ? run_value(f, &x->arg[0], &ta) : NULL,
               *b = x->narg > 1 ? run_value(f, &x->arg[1], &tb) : a;
    switch (x->op) {
    case O_COPY: memmove(o, a, (size_t)run_cells(x->out->type) * sizeof *o); return;
    case O_LATER: return;
    case O_DATA: {
        Data *d = x->data;
        if (!d->cells) {
            d->cells = arena_get(f->r->m->ly->arena, 2 * sizeof *o);
            run_fixed(f->r->m->ly->arena, d, d->cells);
        }
        memcpy(o, d->cells, 2 * sizeof *o);
        return;
    }
    case O_AND: o->b = a->b && b->b; return;
    case O_NOT: o->b = !a->b; return;
    case O_HASH: o->u = hash(t, a); return;
    case O_LOAD: {
        const Cell *e = run_element(f, x, x->arg[0].type, a, &x->arg[1]);
        memmove(o, e, (size_t)run_cells(x->out->type) * sizeof *o);
        return;
    }
    case O_SIZE:
        if (!int_fits(a[1].i, false, t)) run_trap(f->r, f->f, x, false);
        o->i = a[1].i;
        return;
    case O_GET: memmove(o, a + field_at(x, x->arg[0].type), (size_t)run_cells(x->out->type) * sizeof *o); return;
    case O_MAKE:
        for (int i = 0; i < x->narg; i++) {
            int n = run_cells(t->ftype[i]);
            a = run_value(f, &x->arg[i], &ta);
            memmove(o, a, (size_t)n * sizeof *o);
            o += n;
        }
        return;
    case O_CLONE: {
        int n = run_cells(x->out->type);
        memmove(o, a, (size_t)n * sizeof *o);
        Cell *to = run_take(f->r, run_lists_size(x->out->type, o), 1);
        if (!to) run_trap(f->r, f->f, x, false);
        run_lists_move(x->out->type, o, &to);
        return;
    }
    case O_WRITTEN: { /* what was written since the last I_GATHER */
        Run *r = f->r;
        if (r->gathers < 1)
            run_stop(r, "%s:%d: no text was begun here", f->f->file,
                     x->line); /* check.c has made sure; twice is better */
        size_t at = r->began[--r->gathers], n = r->words.len - at;
        Cell *s = run_take(r, (long long)n, 1);
        if (!s) run_trap(r, f->f, x, false);
        for (size_t i = 0; i < n; i++) s[i].u = (unsigned char)r->words.data[at + i];
        r->words.len = at;
        o[0].p = s;
        o[1].i = (long long)n;
        return;
    }
    case O_WORDS: {
        Arena *h = run_borrow(f->r);
        const unsigned char *s = (const unsigned char *)run_letters(h, a);
        long long n = run_as_text(s, a[1].i, NULL);
        Cell *to = run_take(f->r, n, 1);
        if (to) run_as_text(s, a[1].i, to);
        run_give_back(f->r);
        if (!to) run_trap(f->r, f->f, x, false);
        o[0].p = to;
        o[1].i = n;
        return;
    }
    case O_BYTES: {
        long long n = a[1].i;
        const Cell *from = a[0].p;
        Cell *s = run_take(f->r, n, 1);
        if (!s) run_trap(f->r, f->f, x, false);
        if (n) memcpy(s, from, (size_t)n * sizeof *s);
        o[0].p = s;
        o[1].i = n;
        return;
    }
    case O_TO_BYTES: c_to_bytes(f, x, a, o); return;
    case O_FROM_BYTES: c_from_bytes(f, x, a, o); return;
    case O_ON: run_elsewhere(f, x, o); return;
    case O_HOST: {
        Run *r = f->r;
        static PER_THREAD Buf mine;
        Buf *got = &mine;
        mine.len = 0;
        buf_add(&mine, "", 0);
        if (r->m->only_computes || run_meter)
            run_stop_in(r, f->f,
                        "%s:%d: this asks the computer something, which is only possible while the program runs",
                        f->f->file, x->line);
        if (x->slot == SYSTEM) buf_fmt(got, "%s", ly_target->system);
        else if (x->slot == LAST_ERROR) buf_fmt(got, "%lld", (long long)run_last_error);
        else if (x->slot == CONTEXTS) {
            Arena *h = arena_new();
            const char *s = a ? run_letters(h, a) : "";
            if (!r->gathers && !r->into) fflush(stdout);
            contexts_ask(r->m, s, a ? (size_t)a[1].i : 0, got);
            arena_free(h);
        } else if (r->m->host) {
            Arena *h = arena_new();
            const char *s = a ? run_letters(h, a) : "";
            if (!r->gathers) fflush(stdout);
            got = r->m->host(r->m, x->slot, s, a ? (size_t)a[1].i : 0);
            arena_free(h);
        }
        Cell *p = run_take(r, (long long)got->len, 1);
        if (!p) run_trap(r, f->f, x, false);
        for (size_t i = 0; i < got->len; i++) p[i].u = (unsigned char)got->data[i];
        o[0].p = p;
        o[1].i = (long long)got->len;
        return;
    }
    case O_ROOM:
        o[0].p = NULL;
        o[1].i = 0;
        return;
    case O_LIST:
    case O_FILL: {
        if (!in_frame(x, f->f)) {
            int each = run_cells(t->elem);
            long long k = a->i;
            Cell *s = run_take(f->r, k, each);
            if (!s) run_trap(f->r, f->f, x, false);
            const Cell *v = run_value(f, &x->arg[1], &ta);
            for (long long i = 0; i < k; i++) {
                if (!(i & 0xFFFF) && sys_stopped)
                    run_stop(f->r, "%s:%d: stopped, because you pressed Ctrl+C", f->f->file, x->line);
                memcpy(s + i * each, v, (size_t)each * sizeof *s);
            }
            o[0].p = s;
            o[1].i = k;
            return;
        }
        Cell *s = f->c + x->slot;
        int n = run_cells(t->elem), k = x->op == O_LIST ? x->narg : (int)x->arg[0].i;
        for (int i = 0; i < k; i++)
            memmove(s + i * n, run_value(f, &x->arg[x->op == O_LIST ? i : 1], &ta), (size_t)n * sizeof *s);
        o[0].p = s;
        o[1].i = k;
        return;
    }
    case O_EITHER:
        if (a) memmove(o + 1, a, (size_t)run_cells(x->arg[0].type) * sizeof *o);
        o->i = x->slot;
        return;
    case O_CALL: run_invoke(f->r, x->callee, x, f, o); return;
    case O_FROM: {
        const Type *g = x->arg[0].type;
        if (is_int(t) && is_float(g)) {
            double d = real(g, a);
            if (d != floor(d) || !(d >= -0x1p63 && d < 0x1p64)) run_trap(f->r, f->f, x, false);
            bool big = d >= 0x1p63;
            put_int(f, x, t, big ? (int64_t)(uint64_t)d : (int64_t)d, big, o);
            return;
        }
        if (is_int(t)) {
            put_int(f, x, t, a->i, !is_signed(g) && a->i < 0, o);
            return;
        }
        if (t->kind == T_F64) o->d = is_float(g) ? real(g, a) : is_signed(g) ? (double)a->i : (double)a->u;
        else o->f = is_float(g) ? (float)real(g, a) : is_signed(g) ? (float)a->i : (float)a->u;
        return;
    }
    default: break;
    }
    if (is_text(t) && x->op >= O_LT && x->op <= O_GE) { /* in the order of the numbers of the letters */
        long long n = a[1].i < b[1].i ? a[1].i : b[1].i, i = 0;
        while (i < n && a[0].p[i].u == b[0].p[i].u) i++;
        int c = i < n ? (a[0].p[i].u < b[0].p[i].u ? -1 : 1) : a[1].i < b[1].i ? -1 : a[1].i > b[1].i;
        o->b = x->op == O_LT ? c < 0 : x->op == O_LE ? c <= 0 : x->op == O_GT ? c > 0 : c >= 0;
        return;
    }
    if (is_text(t)) {
        bool same = a[1].i == b[1].i;
        for (long long i = 0; same && i < a[1].i; i++) same = a[0].p[i].u == b[0].p[i].u;
        o->b = same == (x->op == O_EQ);
        return;
    }
    if (t->kind == T_BOOL) {
        o->b = (a->b == b->b) == (x->op == O_EQ);
        return;
    }
    if (x->op >= O_EQ && x->op <= O_GE) {
        int less, same;
        if (is_float(t)) {
            double p = real(t, a), q = real(t, b);
            less = p < q;
            same = p == q;
            int more = p > q;
            o->b = x->op == O_EQ   ? same
                   : x->op == O_NE ? !same
                   : x->op == O_LT ? less
                   : x->op == O_LE ? less || same
                   : x->op == O_GT ? more
                                   : more || same;
            return;
        }
        less = is_signed(t) ? a->i < b->i : a->u < b->u;
        same = a->u == b->u;
        o->b = x->op == O_EQ   ? same
               : x->op == O_NE ? !same
               : x->op == O_LT ? less
               : x->op == O_LE ? less || same
               : x->op == O_GT ? !less && !same
                               : !less;
        return;
    }
    if (is_float(t)) {
        switch (x->op) {
            /* clang-format off */
        REAL(O_ADD, p + q, p + q)
        REAL(O_SUB, p - q, p - q)
        REAL(O_MUL, p * q, p * q)
        REAL(O_DIV, p / q, p / q)
        REAL(O_NEG, -p, -p)
        REAL(O_MIN, p != p || p < q ? p : q, p != p || p < q ? p : q)
        REAL(O_MAX, p != p || p > q ? p : q, p != p || p > q ? p : q)      /* not a number stays that way */
        REAL(O_ABS, fabs(p), fabsf(p))
        REAL(O_SQRT, sqrt(p), sqrtf(p))
        REAL(O_SIN, real_sin(p), single_sin(p))
        REAL(O_COS, real_cos(p), single_cos(p))
        REAL(O_EXP, real_exp(p), single_exp(p))
        REAL(O_LOG, real_log(p), single_log(p))
        REAL(O_FLOOR, floor(p), floorf(p))
        REAL(O_ROUND, round(p), roundf(p))
        REAL(O_TAN, real_tan(p), single_tan(p))
        REAL(O_ASIN, real_asin(p), single_asin(p))
        REAL(O_ACOS, real_acos(p), single_acos(p))
        REAL(O_ATAN, real_atan(p), single_atan(p))
        REAL(O_SINH, real_sinh(p), single_sinh(p))
        REAL(O_COSH, real_cosh(p), single_cosh(p))
        REAL(O_TANH, real_tanh(p), single_tanh(p))
        REAL(O_EXPM1, real_expm1(p), single_expm1(p))
        REAL(O_LOG1P, real_log1p(p), single_log1p(p))
        REAL(O_CBRT, real_cbrt(p), single_cbrt(p))
        REAL(O_ERF, real_erf(p), single_erf(p))
        REAL(O_ERFC, real_erfc(p), single_erfc(p))
        REAL(O_GAMMA, real_gamma(p), single_gamma(p))
        REAL(O_LGAMMA, real_lgamma(p), single_lgamma(p))
        REAL(O_ATAN2, real_atan2(p, q), single_atan2(p, q))
        REAL(O_HYPOT, real_hypot(p, q), single_hypot(p, q))
        REAL(O_POW, real_pow(p, q), single_pow(p, q))
        /* clang-format on */
        default: abort(); /* the checker has ruled this out */
        }
        return;
    }
    if (x->op >= O_BAND && x->op <= O_WMUL) { /* on the bits. Only wrap_ ones may run over the end */
        int w = type_bits(t);
        uint64_t p = a->u, q = b->u, v;
        if ((x->op == O_SHL || x->op == O_SHR) && b->u >= (uint64_t)w) run_trap(f->r, f->f, x, false);
        v = x->op == O_BAND   ? p & q
            : x->op == O_BOR  ? p | q
            : x->op == O_BXOR ? p ^ q
            : x->op == O_SHL  ? p << q
            : x->op == O_SHR  ? is_signed(t) ? (uint64_t)(a->i >> q) : p >> q
            : x->op == O_WADD ? p + q
                              : p * q;
        if (w < 64) {
            v &= ((uint64_t)1 << w) - 1;
            if (is_signed(t) && v >> (w - 1)) v |= ~(uint64_t)0 << w;
        }
        o->u = v;
        return;
    }
    bool over = false;
#define WHOLE(type, sign)                                                                                              \
    {                                                                                                                  \
        type p = a->sign, q = b->sign, v = 0;                                                                          \
        switch (x->op) {                                                                                               \
        case O_ADD: over = __builtin_add_overflow(p, q, &v); break;                                                    \
        case O_SUB: over = __builtin_sub_overflow(p, q, &v); break;                                                    \
        case O_MUL: over = __builtin_mul_overflow(p, q, &v); break;                                                    \
        case O_NEG: over = __builtin_sub_overflow((type)0, p, &v); break;                                              \
        case O_ABS:                                                                                                    \
            if (p < 0) over = __builtin_sub_overflow((type)0, p, &v);                                                  \
            else v = p;                                                                                                \
            break;                                                                                                     \
        case O_MIN: v = p < q ? p : q; break;                                                                          \
        case O_MAX: v = p > q ? p : q; break;                                                                          \
        case O_DIV:                                                                                                    \
        case O_MOD:                                                                                                    \
            if (!q) run_trap(f->r, f->f, x, true);                                                                     \
            if (q == (type) - 1 && p < 0) {                                                                            \
                if (x->op == O_DIV) over = __builtin_sub_overflow((type)0, p, &v);                                     \
                break;                                                                                                 \
            } /* the smallest number has no opposite */                                                                \
            v = p / q;                                                                                                 \
            {                                                                                                          \
                type m = p % q;                                                                                        \
                if (m && (m < 0) != (q < 0)) {                                                                         \
                    v--;                                                                                               \
                    m += q;                                                                                            \
                }                                                                                                      \
                if (x->op == O_MOD) v = m;                                                                             \
            }                                                                                                          \
            break; /* division rounds down */                                                                          \
        default: abort();                                                                                              \
        }                                                                                                              \
        o->sign = v;                                                                                                   \
    }
    if (is_signed(t)) WHOLE(int64_t, i)
    else WHOLE(uint64_t, u)
#undef WHOLE
    if (over || !int_fits(o->i, !is_signed(t) && o->i < 0, t)) run_trap(f->r, f->f, x, false);
}
