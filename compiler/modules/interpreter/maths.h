/* sin, exp and the others, the same to the last digit on every machine.

   The mathematics library of each system rounds in its own way, and changes with its version. So Lily brings its own, made only of
   what IEEE 754 fixes exactly: + - * / and the square root. Twice, by the same rules: real_ for 64 bits, and single_ for 32 bits,
   which never touches a longer number, so a chip that only has short ones can use it. */
#ifndef LILY_MATHS_H
#define LILY_MATHS_H
/* A compiler may otherwise join a * b + c into one step, or keep more digits than a number has; both change the last digit. */
#ifdef __FAST_MATH__
#error "Lily's numbers have to be the same everywhere, which -ffast-math does not allow; please build without it"
#endif
#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize("fp-contract=off")
#ifdef __i386__
#pragma GCC target("sse2,fpmath=sse")
#endif
#endif
#define MATHS_ONE(X) \
    X(sin) X(cos) X(tan) X(asin) X(acos) X(atan) X(sinh) X(cosh) X(tanh) X(exp) X(expm1) X(log) X(log1p) X(cbrt) X(erf) X(erfc) \
    X(gamma) X(lgamma)
#define MATHS_TWO(X) X(atan2) X(hypot) X(pow)
#define DECLARE(name) double real_##name(double); float single_##name(float);
MATHS_ONE(DECLARE)
#undef DECLARE
#define DECLARE(name) double real_##name(double, double); float single_##name(float, float);
MATHS_TWO(DECLARE)
#undef DECLARE
#endif
