/* Mathematics for one size of numbers, F. maths.c reads this file twice.

   The idea: work things out as a Pair, two numbers that add up to the result with about twice the digits, and round once at the end.
   Tables bring every value close to 0, where a short series is enough. Only its first terms need to be pairs; the rest is so small
   that the digits of one number do. A bare 0.5 would be a double and bring longer numbers in, so it is written (F)0.5. */
typedef struct N(Pair) { F high, low; } N(Pair);
#include "maths_numbers.inc"
#define PAIR N(Pair)

/* ---- pairs */
static inline PAIR N(sum)(F a, F b) {                    /* exactly a + b */
    F s = a + b, t = s - a;
    return (PAIR){s, (a - (s - t)) + (b - t)};
}
static inline PAIR N(tidy)(F a, F b) {                   /* the same, where a is the larger one */
    F s = a + b;
    return (PAIR){s, b - (s - a)};
}
static inline PAIR N(product)(F a, F b) {                /* exactly a * b */
    F p = a * b, c = (SPLITTER) * a, d = (SPLITTER) * b;
    F ah = c - (c - a), al = a - ah, bh = d - (d - b), bl = b - bh;
    return (PAIR){p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
}
static inline PAIR N(add)(PAIR a, PAIR b) {
    PAIR s = N(sum)(a.high, b.high), t = N(sum)(a.low, b.low);
    s = N(tidy)(s.high, s.low + t.high);
    return N(tidy)(s.high, s.low + t.low);
}
static inline PAIR N(addone)(PAIR a, F b) {
    PAIR s = N(sum)(a.high, b);
    return N(tidy)(s.high, s.low + a.low);
}
static inline PAIR N(minus)(PAIR a) { return (PAIR){-a.high, -a.low}; }
static inline PAIR N(times)(PAIR a, PAIR b) {
    PAIR p = N(product)(a.high, b.high);
    return N(tidy)(p.high, p.low + (a.high * b.low + a.low * b.high));
}
static inline PAIR N(timesone)(PAIR a, F b) {
    PAIR p = N(product)(a.high, b);
    return N(tidy)(p.high, p.low + a.low * b);
}
static inline PAIR N(by)(PAIR a, F b) { return (PAIR){a.high * b, a.low * b}; }      /* only for a power of 2 */
static inline PAIR N(over)(PAIR a, PAIR b) {
    F q = a.high / b.high;
    PAIR r = N(add)(a, N(minus)(N(timesone)(b, q)));
    F q2 = r.high / b.high;
    r = N(add)(r, N(minus)(N(timesone)(b, q2)));
    PAIR s = N(tidy)(q, q2);
    return N(addone)(s, r.high / b.high);
}
static inline PAIR N(root)(PAIR a) {
    if (!(a.high > 0)) return (PAIR){0, 0};
    F s = ROOT(a.high);
    PAIR r = N(add)(a, N(minus)(N(product)(s, s)));
    return N(tidy)(s, r.high / (2 * s));
}
static inline PAIR N(single)(F a) { return (PAIR){a, 0}; }

/* ---- the parts of a number */
static inline F N(power2)(int e) {                       /* for the exponents of ordinary numbers */
    WORD w = (WORD)(e + BIAS) << (MATHS_BITS - 1);
    F f;
    memcpy(&f, &w, sizeof f);
    return f;
}
static F N(scaled)(F a, int e) {                         /* a * 2^e, rounded once, for a near 1 */
    if (e > 2 * BIAS) e = 2 * BIAS;
    if (e < -2 * BIAS) e = -2 * BIAS;
    return a * N(power2)(e / 2) * N(power2)(e - e / 2);
}
static inline F N(size)(F a) { return a < 0 ? -a : a; }
static F N(sized)(F a, F as) {                           /* a with the sign of `as`, which may be -0.0 */
    WORD w, s, top = (WORD)1 << (sizeof(F) * 8 - 1);
    memcpy(&w, &a, sizeof w);
    memcpy(&s, &as, sizeof s);
    w = (w & (top - 1)) | (s & top);
    memcpy(&a, &w, sizeof a);
    return a;
}
static bool N(negative)(F a) { return N(sized)(1, a) < 0; }
static inline bool N(finite)(F a) { return a - a == 0; }
static F N(apart)(F a, int *e) {                         /* a = result * 2^e, with the result from 1 up to 2; a > 0 */
    int more = 0;
    if (a < N(power2)(1 - BIAS)) a *= N(power2)(MATHS_BITS), more = -MATHS_BITS;
    WORD w;
    memcpy(&w, &a, sizeof w);
    *e = (int)(w >> (MATHS_BITS - 1)) - BIAS;
    F m = a * N(power2)(-(*e / 2)) * N(power2)(-(*e - *e / 2));
    *e += more;
    return m;
}
static F N(nothing)(F a) { return (a - a) / (a - a); }   /* not a number */
static inline F N(endless)(void) { return 1 / (F)0; }

/* ---- exp and log */
/* e^a - 1 = (1 + result) * 2^k - 1. With k = 0 and a small a, the result has all its digits */
static PAIR N(grow)(PAIR a, int *k) {
    F n = DOWN(a.high * (32 / N(ln2).high) + (F)0.5);
    int i = (int)n, j = i & 31;
    *k = (i - j) / 32;
    PAIR r = a;
    if (i) r = N(add)(a, N(minus)(N(by)(N(timesone)(N(ln2), n), (F)0.03125)));
    F x = r.high;
    F tail = x * x * x * x * (1 / (F)24 + x * (1 / (F)120 + x * (1 / (F)720 + x * (1 / (F)5040 + x * (1 / (F)40320 + x / 362880)))));
    PAIR square = N(times)(r, r), p = N(addone)(N(times)(N(times)(square, r), N(sixth)), tail);
    p = N(add)(r, N(add)(N(by)(square, (F)0.5), p));
    if (!j) return p;
    PAIR t = N(power)[j];
    return N(add)(N(addone)(t, -1), N(times)(t, p));
}
static PAIR N(exppair)(PAIR a, int *k) { return N(addone)(N(grow)(a, k), 1); }
static PAIR N(lesspair)(PAIR a) {                        /* e^a - 1, where it fits easily */
    int k;
    PAIR p = N(grow)(a, &k);
    if (!k) return p;
    F by = N(power2)(k);
    return N(addone)(N(by)(N(addone)(p, 1), by), -1);
}
static PAIR N(logpair)(PAIR a) {                         /* a > 0 */
    int k;
    F m = N(apart)(a.high, &k);
    F low = a.low ? a.low * N(power2)(-(k / 2)) * N(power2)(-(k - k / 2)) : 0;
    if (m > (F)1.4140625) m *= (F)0.5, low *= (F)0.5, k++;
    int j = (int)(m * 64 + (F)0.5);
    F c = N(inverse)[j - 45];
    PAIR r = N(product)(m, c);
    r = N(add)(N(addone)((PAIR){r.high, 0}, -1), N(sum)(r.low, low * c));
    F x = r.high, tail = 0;
    for (int n = MATHS_BITS == 53 ? 13 : 9; n >= 4; n--) tail = tail * x + (n % 2 ? 1 : -1) / (F)n;
    PAIR square = N(times)(r, r), p = N(addone)(N(times)(N(times)(square, r), N(third)), x * x * x * x * tail);
    p = N(add)(r, N(add)(N(by)(square, (F)-0.5), p));
    if (j != 64) p = N(add)(N(loginverse)[j - 45], p);
    return k ? N(add)(N(timesone)(N(ln2), (F)k), p) : p;
}
F N(exp)(F x) {
    if (x != x) return x;
    if (x > EXP_MOST) return N(endless)();
    if (x < EXP_LEAST) return 0;
    int k;
    PAIR p = N(exppair)(N(single)(x), &k);
    return N(scaled)(p.high, k);
}
F N(expm1)(F x) {
    if (x != x || N(size)(x) < SMALL) return x;
    if (x > EXP_MOST) return N(endless)();
    if (x < -2 * MATHS_BITS) return -1;
    int k;
    PAIR p = N(grow)(N(single)(x), &k);
    if (!k) return p.high;
    p = N(addone)(p, 1);
    if (k > 2 * MATHS_BITS) return N(scaled)(p.high, k);
    return N(scaled)(N(addone)(p, -N(power2)(-k)).high, k);
}
F N(log)(F x) {
    if (x != x) return x;
    if (x < 0) return N(nothing)(x);
    if (x == 0) return -N(endless)();
    return N(finite)(x) ? N(logpair)(N(single)(x)).high : x;
}
F N(log1p)(F x) {
    if (x != x || N(size)(x) < SMALL) return x;
    if (x < -1) return N(nothing)(x);
    if (x == -1) return -N(endless)();
    return N(finite)(x) ? N(logpair)(N(sum)(1, x)).high : x;
}
F N(cbrt)(F x) {
    if (x == 0 || !N(finite)(x)) return x;
    int k;
    PAIR p = N(exppair)(N(times)(N(logpair)(N(single)(N(size)(x))), N(third)), &k);
    return N(sized)(N(scaled)(p.high, k), x);
}
F N(pow)(F x, F y) {
    if (y == 0 || x == 1) return 1;
    if (x != x || y != y) return x + y;
    F a = N(size)(x), half = y * (F)0.5;
    bool whole = DOWN(y) == y, odd = whole && N(finite)(y) && DOWN(half) != half, turn = odd && N(negative)(x);
    F out;
    if (!N(finite)(y)) return a == 1 ? 1 : (a > 1) == (y > 0) ? N(endless)() : 0;
    if (a == 0 || !N(finite)(a)) out = (a == 0) == (y > 0) ? 0 : N(endless)();
    else if (x < 0 && !whole) return N(nothing)(x);
    else if (a == 1) out = 1;
    else if (N(size)(y) >= POW_MOST) out = (a > 1) == (y > 0) ? N(endless)() : 0;
    else {
        PAIR p = N(timesone)(N(logpair)(N(single)(a)), y);
        if (p.high > EXP_MOST) out = N(endless)();
        else if (p.high < EXP_LEAST) out = 0;
        else {
            int k;
            p = N(exppair)(p, &k);
            out = N(scaled)(p.high, k);
        }
    }
    return turn ? -out : out;
}
F N(sinh)(F x) {
    F a = N(size)(x);
    if (x != x || !N(finite)(x) || a < TINY) return x;
    if (a > EXP_MOST + 1) return N(sized)(N(endless)(), x);
    if (a > MATHS_BITS) {                                /* the other half no longer counts */
        int k;
        PAIR p = N(exppair)(N(single)(a), &k);
        return N(sized)(N(scaled)(p.high, k - 1), x);
    }
    PAIR e = N(lesspair)(N(single)(a));
    return N(sized)(N(add)(e, N(over)(e, N(addone)(e, 1))).high * (F)0.5, x);
}
F N(cosh)(F x) {
    F a = N(size)(x);
    if (x != x) return x;
    if (a > EXP_MOST + 1) return N(endless)();
    int k;
    PAIR p = N(exppair)(N(single)(a), &k);
    if (a > MATHS_BITS) return N(scaled)(p.high, k - 1);
    p = N(by)(p, N(power2)(k));
    return N(add)(p, N(over)(N(single)(1), p)).high * (F)0.5;
}
F N(tanh)(F x) {
    F a = N(size)(x);
    if (x != x || a < TINY) return x;
    if (a > MATHS_BITS) return N(sized)(1, x);
    PAIR e = N(lesspair)(N(single)(2 * a));
    return N(sized)(N(over)(e, N(addone)(e, 2)).high, x);
}

/* ---- angles */
/* How far x is from the nearest multiple of pi / 2, and which one that is. In whole numbers, with as many digits of 2 / pi as it
   takes: for a large x almost all of x * 2 / pi is full turns, and what matters comes long after the dot. */
static PAIR N(turned)(F x, int *quarter) {
    if (N(size)(x) <= (F)0.78515625) {
        *quarter = 0;
        return N(single)(x);
    }
    int e;
    F m = N(apart)(N(size)(x), &e);
    uint64_t whole = (uint64_t)(m * N(power2)(MATHS_BITS - 1));
    e -= MATHS_BITS - 1;                                 /* x = whole * 2^e */
    int skip = e >= 34 ? (e - 2) / 32 : 0, dot = 224 - (e - 32 * skip);
    uint32_t p[10] = {0};                                /* whole * seven words of 2 / pi; the lowest first */
    for (int part = 0; part < 2; part++) {
        uint64_t by = part ? whole >> 32 : whole & 0xFFFFFFFFu, carry = 0;
        for (int i = 0; i < 7; i++) {
            carry += by * twooverpi[skip + 6 - i] + p[i + part];
            p[i + part] = (uint32_t)carry;
            carry >>= 32;
        }
        p[7 + part] = (uint32_t)carry;
    }
    int q = 0;
#define BIT(at) (p[(at) / 32] >> ((at) % 32) & 1u)
    q = (int)(BIT(dot) | BIT(dot + 1) << 1);
    bool up = BIT(dot - 1);                              /* more than half way to the next one: go back from there */
    PAIR r = {0, 0};
    int at = dot - 1, taken = 0;
    while (at >= 0 && BIT(at) == (uint32_t)up) at--;
    for (; at >= 0 && taken < 2 * MATHS_BITS + 8; taken += 16) {      /* sixteen digits at a time */
        uint32_t piece = 0;
        int from = at;
        for (int i = 0; i < 16; i++, at--) piece = piece << 1 | (at >= 0 ? BIT(at) ^ (uint32_t)up : 0);
        r = N(addone)(r, (F)piece * N(power2)(from - 15 - dot + 64) * N(power2)(-64));
    }
#undef BIT
    if (up) q++, r = N(minus)(r);
    r = N(times)(r, N(halfpi));
    if (x < 0) q = -q, r = N(minus)(r);
    *quarter = q & 3;
    return r;
}
static void N(circle)(PAIR a, PAIR *sine, PAIR *cosine) {      /* for a from -0.8 to 0.8 */
    bool turn = a.high < 0;
    if (turn) a = N(minus)(a);
    int i = (int)(a.high * 16 + (F)0.5);
    PAIR r = i ? N(addone)(a, -(F)i * (F)0.0625) : a, square = N(times)(r, r);
    F x = r.high, z = square.high;
    F tail = x * z * z * (1 / (F)120 - z * (1 / (F)5040 - z * (1 / (F)362880 - z / 39916800)));
    PAIR s = N(add)(r, N(addone)(N(minus)(N(times)(N(times)(square, r), N(sixth))), tail));
    tail = z * z * (1 / (F)24 - z * (1 / (F)720 - z * (1 / (F)40320 - z * (1 / (F)3628800 - z / 479001600))));
    PAIR c = N(addone)(N(by)(square, (F)-0.5), tail);    /* cos - 1 */
    if (i) {
        PAIR S = N(sines)[i], C = N(cosines)[i];
        PAIR both = N(add)(S, N(add)(N(times)(S, c), N(times)(C, s)));
        *cosine = N(add)(C, N(add)(N(times)(C, c), N(minus)(N(times)(S, s))));
        s = both;
    } else *cosine = N(addone)(c, 1);
    *sine = turn ? N(minus)(s) : s;
}
F N(sin)(F x) {
    if (!N(finite)(x)) return N(nothing)(x);
    if (N(size)(x) < TINY) return x;
    int q;
    PAIR s, c, r = N(turned)(x, &q);
    N(circle)(r, &s, &c);
    F out = q % 2 ? c.high : s.high;
    return q >= 2 ? -out : out;
}
F N(cos)(F x) {
    if (!N(finite)(x)) return N(nothing)(x);
    int q;
    PAIR s, c, r = N(turned)(x, &q);
    N(circle)(r, &s, &c);
    F out = q % 2 ? s.high : c.high;
    return q == 1 || q == 2 ? -out : out;
}
F N(tan)(F x) {
    if (!N(finite)(x)) return N(nothing)(x);
    if (N(size)(x) < TINY) return x;
    int q;
    PAIR s, c, r = N(turned)(x, &q);
    N(circle)(r, &s, &c);
    return q % 2 ? -N(over)(c, s).high : N(over)(s, c).high;
}
static PAIR N(steep)(PAIR y, PAIR x) {                   /* the angle of (x, y), for 0 <= y and 0 <= x, not both 0 */
    bool turn = y.high > x.high;
    PAIR t = turn ? N(over)(x, y) : N(over)(y, x);
    int i = (int)(t.high * 16 + (F)0.5);
    if (i) {
        F c = (F)i * (F)0.0625;
        t = N(over)(N(addone)(t, -c), N(addone)(N(timesone)(t, c), 1));
    }
    F u = t.high, z = u * u, tail = 0;
    for (int n = MATHS_BITS == 53 ? 17 : 9; n >= 5; n -= 2) tail = tail * z + (n % 4 == 1 ? 1 : -1) / (F)n;
    PAIR p = N(addone)(N(minus)(N(times)(N(times)(N(times)(t, t), t), N(third))), u * z * z * tail);
    p = N(add)(t, p);
    if (i) p = N(add)(N(arctangents)[i], p);
    return turn ? N(add)(N(halfpi), N(minus)(p)) : p;
}
F N(atan)(F x) {
    if (x != x || N(size)(x) < TINY) return x;
    if (N(size)(x) > 1 / (TINY * TINY)) return N(sized)(N(halfpi).high, x);
    return N(sized)(N(steep)(N(single)(N(size)(x)), N(single)(1)).high, x);
}
F N(asin)(F x) {
    F a = N(size)(x);
    if (x != x || a < TINY) return x;
    if (a > 1) return N(nothing)(x);
    PAIR c = N(root)(N(addone)(N(minus)(N(product)(a, a)), 1));
    return N(sized)(N(steep)(N(single)(a), c).high, x);
}
F N(acos)(F x) {
    F a = N(size)(x);
    if (x != x) return x;
    if (a > 1) return N(nothing)(x);
    PAIR p = N(steep)(N(root)(N(addone)(N(minus)(N(product)(a, a)), 1)), N(single)(a));
    return x < 0 ? N(add)(N(pi), N(minus)(p)).high : p.high;
}
F N(atan2)(F y, F x) {
    if (x != x || y != y) return x + y;
    F a = N(size)(x), b = N(size)(y);
    bool back = N(negative)(x);
    PAIR p;
    if (b == 0) p = N(single)(0);
    else if (a == 0) p = N(halfpi);
    else if (!N(finite)(a) || !N(finite)(b))
        p = N(finite)(b) ? N(single)(0) : N(finite)(a) ? N(halfpi) : N(by)(N(halfpi), (F)0.5);
    else {
        int i, j;
        F m = N(apart)(a, &i), n = N(apart)(b, &j);
        if (j - i > 2 * MATHS_BITS + 4) p = N(halfpi);
        else if (i - j > 2 * MATHS_BITS + 4) {           /* so flat that the angle is y / x itself */
            if (!back) return N(sized)(N(scaled)(n / m, j - i), y);
            p = N(single)(0);
        } else p = N(steep)(N(single)(j > i ? n : n * N(power2)(j - i)), N(single)(j > i ? m * N(power2)(i - j) : m));
    }
    if (back) p = N(add)(N(pi), N(minus)(p));
    return N(sized)(p.high, y);
}
F N(hypot)(F x, F y) {
    F a = N(size)(x), b = N(size)(y);
    if (a == N(endless)() || b == N(endless)()) return N(endless)();
    if (x != x || y != y) return x + y;
    if (a < b) {
        F c = a;
        a = b, b = c;
    }
    if (b == 0) return a;
    int i, j;
    F m = N(apart)(a, &i), n = N(apart)(b, &j);
    if (i - j > MATHS_BITS + 2) return a;
    n *= N(power2)(j - i);
    return N(scaled)(N(root)(N(add)(N(product)(m, m), N(product)(n, n))).high, i);
}

/* ---- erf and gamma */
static PAIR N(bell)(F x, int *k) { return N(exppair)(N(minus)(N(product)(x, x)), k); }      /* e^(-x * x) */
static PAIR N(erfpair)(F x) {                            /* 0 <= x < 2.5: a series in which nothing cancels */
    PAIR square = N(by)(N(product)(x, x), 2), term = N(single)(x), total = term;
    for (int n = 3; term.high > total.high * SMALL; n += 2) {
        term = N(over)(N(times)(term, square), N(single)((F)n));
        total = N(add)(total, term);
    }
    int k;
    PAIR e = N(bell)(x, &k);
    return N(by)(N(times)(N(times)(total, e), N(twooverrootpi)), N(power2)(k));
}
static F N(erfcfar)(F x) {                               /* 2.5 <= x: a continued fraction */
    PAIR f = N(single)(x);
    for (int n = 10 + (int)(350 / (x * x)); n > 0; n--) f = N(addone)(N(over)(N(single)((F)n * (F)0.5), f), x);
    int k;
    PAIR e = N(bell)(x, &k);
    return N(scaled)(N(over)(N(by)(N(times)(e, N(twooverrootpi)), (F)0.5), f).high, k);
}
F N(erf)(F x) {
    F a = N(size)(x);
    if (x != x) return x;
    if (a < TINY) return N(timesone)(N(twooverrootpi), x * N(power2)(2 * MATHS_BITS)).high * N(power2)(-2 * MATHS_BITS);
    if (a >= 7) return N(sized)(1, x);
    return N(sized)(a < (F)2.5 ? N(erfpair)(a).high : 1 - N(erfcfar)(a), x);
}
F N(erfc)(F x) {
    if (x != x) return x;
    F a = N(size)(x);
    if (a < SMALL) return 1;
    if (a < (F)2.5) {
        PAIR p = N(erfpair)(a);
        return N(addone)(x < 0 ? p : N(minus)(p), 1).high;
    }
    if (x < 0) return a >= 7 ? 2 : 2 - N(erfcfar)(a);
    return a > ERFC_MOST ? 0 : N(erfcfar)(a);
}
static PAIR N(stirling16)(PAIR z) {                      /* the logarithm of gamma(z), for z >= 16 */
    PAIR r = N(over)(N(single)(1), z);
    F q = r.high * r.high, tail = 0;
    for (int i = 10; i >= 0; i--) tail = tail * q + N(stirling)[i];
    PAIR p = N(addone)(N(times)(r, N(twelfth)), tail * q * r.high);
    PAIR l = N(add)(N(times)(N(addone)(z, (F)-0.5), N(logpair)(z)), N(minus)(z));
    return N(add)(l, N(add)(N(halflogtwopi), p));
}
static PAIR N(upto16)(PAIR *z) {                         /* steps z up to 16: gamma(before) = gamma(after) / result */
    PAIR p = N(single)(1);
    while (z->high < 16) p = N(times)(p, *z), *z = N(addone)(*z, 1);
    return p;
}
static PAIR N(sinepi)(F x) {                             /* sin(pi * x) without its sign, for x that is not whole */
    F r = N(size)(x - DOWN(x + (F)0.5));                 /* 0 to 0.5 */
    PAIR s, c;
    if (r <= (F)0.25) N(circle)(N(timesone)(N(pi), r), &s, &c);
    else N(circle)(N(timesone)(N(pi), (F)0.5 - r), &c, &s);
    return s;
}
F N(gamma)(F x) {
    if (x != x || x == N(endless)()) return x;
    if (x == 0) return 1 / x;
    if (x < 0 && DOWN(x) == x) return N(nothing)(x);     /* -endless too */
    if (N(size)(x) < SMALL) return 1 / x;
    if (x > GAMMA_MOST) return N(endless)();
    bool odd = false;
    if (x < 0) {
        F half = DOWN(x) * (F)0.5;
        odd = half != DOWN(half);
        if (x < GAMMA_LEAST) return odd ? -(F)0 : 0;
    }
    int k;
    PAIR z = x < 0 ? N(sum)(1, -x) : N(single)(x), down = N(upto16)(&z), g = N(exppair)(N(stirling16)(z), &k);
    if (x > 0) return N(scaled)(N(over)(g, down).high, k);
    F out = N(scaled)(N(over)(N(times)(N(pi), down), N(times)(N(sinepi)(x), g)).high, -k);
    return odd ? -out : out;
}
static PAIR N(nearone)(F d) {                            /* the logarithm of gamma(1 + d), for d from -0.25 to 0.25 */
    F tail = 0;
    for (int i = 27; i >= 0; i--) tail = tail * d + N(zetas)[i];
    PAIR square = N(product)(d, d);
    PAIR p = N(addone)(N(minus)(N(timesone)(N(times)(square, N(thirdzeta3)), d)), square.high * square.high * tail);
    p = N(add)(N(times)(square, N(halfzeta2)), p);
    return N(add)(N(minus)(N(timesone)(N(euler), d)), p);
}
static PAIR N(lgammapair)(PAIR z) {                      /* z > 0 */
    PAIR d = N(addone)(z, -1);
    if (N(size)(d.high) <= (F)0.25 && !d.low) return d.high ? N(nearone)(d.high) : d;
    d = N(addone)(z, -2);
    if (N(size)(d.high) <= (F)0.25 && !d.low) return d.high ? N(add)(N(nearone)(d.high), N(logpair)(N(sum)(1, d.high))) : d;
    if (z.high >= 16) return N(stirling16)(z);
    PAIR down = N(upto16)(&z);
    return N(add)(N(stirling16)(z), N(minus)(N(logpair)(down)));
}
F N(lgamma)(F x) {
    if (x != x) return x;
    if (!N(finite)(x) || (x <= 0 && DOWN(x) == x)) return N(endless)();
    F a = N(size)(x);
    if (a < SMALL) return -N(logpair)(N(single)(a)).high;
    if (x > (F)0x1p60) {                                   /* x * (log(x) - 1), made smaller on the way */
        PAIR l = N(addone)(N(logpair)(N(single)(x)), -1);
        return N(timesone)(l, x * N(power2)(-64)).high * N(power2)(64);
    }
    if (x > 0) return N(lgammapair)(N(single)(x)).high;
    PAIR l = N(logpair)(N(over)(N(pi), N(sinepi)(x)));
    return N(add)(l, N(minus)(N(lgammapair)(N(sum)(1, a)))).high;
}
#undef PAIR
