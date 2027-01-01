/* Writing numbers. Plain arithmetic, no library, so they look the same on every computer. */
typedef unsigned char U8; typedef unsigned int U32; typedef unsigned long long U64;

/* ---- numbers as text: the fewest digits that read back as the same number (Steele and White, with exact arithmetic) */
enum { WORDS = 40 };
typedef struct { U32 w[WORDS]; int n; } Big;
static void big_set(Big *b, U64 v) { b->n = 0; while (v) { b->w[b->n++] = (U32)v; v >>= 32; } }
static void big_times(Big *b, U32 k) { U64 c = 0; for (int i = 0; i < b->n; i++) { c += (U64)b->w[i] * k; b->w[i] = (U32)c; c >>= 32; } if (c) b->w[b->n++] = (U32)c; }
static void big_shift(Big *b, int k) { if (!b->n) return; int by = k / 32; big_times(b, 1u << k % 32); for (int i = b->n - 1; i >= 0; i--) b->w[i + by] = b->w[i]; for (int i = 0; i < by; i++) b->w[i] = 0; b->n += by; }
static void big_ten(Big *b, int k) { for (; k >= 9; k -= 9) big_times(b, 1000000000u); U32 t = 1; while (k-- > 0) t *= 10; big_times(b, t); }
static int big_order(const Big *a, const Big *b) { if (a->n != b->n) return a->n < b->n ? -1 : 1; for (int i = a->n - 1; i >= 0; i--) if (a->w[i] != b->w[i]) return a->w[i] < b->w[i] ? -1 : 1; return 0; }
static void big_add(Big *a, const Big *b) { U64 c = 0; for (int i = 0; i < a->n || i < b->n || c; i++) { if (i >= a->n) { a->w[i] = 0; a->n = i + 1; } c += (U64)a->w[i] + (i < b->n ? b->w[i] : 0); a->w[i] = (U32)c; c >>= 32; } }
static void big_less(Big *a, const Big *b) { long long c = 0; for (int i = 0; i < a->n; i++) { c += (long long)a->w[i] - (i < b->n ? b->w[i] : 0); a->w[i] = (U32)c; c >>= 32; } while (a->n && !a->w[a->n - 1]) a->n--; }
static int big_sum_order(const Big *a, const Big *b, const Big *c) { Big s = *a; big_add(&s, b); return big_order(&s, c); }
static int digits_of(U64 m, int e, int hidden, int lowest, char *out, int *point) { /* m * 2^e, m > 0 -> the digits, and where the point goes */
    Big r, s, up, down; int even = !(m & 1), edge = m == (U64)1 << hidden && e > lowest, bits = 0, n = 0; for (U64 v = m; v; v >>= 1) bits++;
    big_set(&r, m); big_set(&s, 1); big_set(&up, 1); if (e >= 0) { big_shift(&r, e + 1); big_shift(&s, 1); big_shift(&up, e); } else { big_shift(&r, 1); big_shift(&s, 1 - e); }
    down = up; if (edge) { big_shift(&r, 1); big_shift(&s, 1); big_shift(&up, 1); }
    int k = (e + bits - 1) * 1233 / 4096; if (k >= 0) big_ten(&s, k); else { big_ten(&r, -k); big_ten(&up, -k); big_ten(&down, -k); }
    while (big_sum_order(&r, &up, &s) >= (even ? 0 : 1)) { big_times(&s, 10); k++; }
    for (;;) { Big r1 = r, u1 = up; big_times(&r1, 10); big_times(&u1, 10); if (big_sum_order(&r1, &u1, &s) >= (even ? 0 : 1)) break; r = r1; up = u1; big_times(&down, 10); k--; }
    for (*point = k;;) {
        big_times(&r, 10); big_times(&up, 10); big_times(&down, 10); int d = 0; while (big_order(&r, &s) >= 0) { big_less(&r, &s); d++; }
        int low = big_order(&r, &down) < (even ? 1 : 0), high = big_sum_order(&r, &up, &s) >= (even ? 0 : 1);
        if (!low && !high) { out[n++] = (char)('0' + d); continue; }
        if (high && low) { int half = big_sum_order(&r, &r, &s); high = half > 0 || (!half && d % 2); }     /* halfway: the even one */
        d += high;
        out[n++] = (char)('0' + d); return n;
    }
}
static int nat_text(U64 v, char *out) { char t[20]; int n = 0, k = 0; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) out[k++] = t[--n]; return k; }
static int int_text(long long v, char *out) { if (v >= 0) return nat_text((U64)v, out); *out = '-'; return 1 + nat_text(0 - (U64)v, out + 1); }
static int real_text(double x, int narrow, char *out) {   /* at most 40 letters; always with a point or an exponent */
    union { double d; U64 u; } a = {x}; int n = 0, point, exponent, count, hidden = narrow ? 23 : 52, most = narrow ? 6 : 15; U64 m; char digit[20];
    if (x != x) { out[0] = out[2] = 'n'; out[1] = 'a'; return 3; }
    if (a.u >> 63) out[n++] = '-';
    if (narrow) { union { float f; U32 u; } b = {(float)x}; exponent = (int)(b.u >> 23 & 255); m = b.u & 0x7FFFFF; if (exponent == 255) exponent = 2047; }
    else { exponent = (int)(a.u >> 52 & 2047); m = a.u & 0xFFFFFFFFFFFFFull; }
    if (exponent == 2047) { out[n++] = 'i'; out[n++] = 'n'; out[n++] = 'f'; return n; }
    if (!exponent && !m) { out[n++] = '0'; out[n++] = '.'; out[n++] = '0'; return n; }
    if (exponent) m |= (U64)1 << hidden; else exponent = 1;
    count = digits_of(m, exponent - (narrow ? 150 : 1075), hidden, narrow ? -149 : -1074, digit, &point); int p = point - 1; if (count > most) most = count;
    if (p < -4 || p >= most) {
        out[n++] = digit[0]; if (count > 1) out[n++] = '.'; for (int i = 1; i < count; i++) out[n++] = digit[i];
        out[n++] = 'e'; out[n++] = p < 0 ? '-' : '+'; if (p < 0) p = -p; if (p < 10) out[n++] = '0'; return n + nat_text((U64)p, out + n);
    }
    if (point <= 0) { out[n++] = '0'; out[n++] = '.'; for (int i = point; i < 0; i++) out[n++] = '0'; for (int i = 0; i < count; i++) out[n++] = digit[i]; return n; }
    for (int i = 0; i < count || i < point; i++) { if (i == point) out[n++] = '.'; out[n++] = i < count ? digit[i] : '0'; }
    if (count <= point) { out[n++] = '.'; out[n++] = '0'; } return n;
}
