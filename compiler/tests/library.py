"""The library against NumPy and SciPy on random data. Each case is a line of Lily that prints numbers, and the numbers expected."""

import re, subprocess, sys, tempfile
import numpy as np
from scipy import interpolate, linalg, optimize, signal, special, stats

R = np.random.default_rng(20261231)
sh = lambda *a: subprocess.run(a, capture_output=True, text=True, timeout=600)


def lit(a):
    a = np.asarray(a)
    if a.ndim == 0:
        if np.iscomplexobj(a):
            return f"Complex({float(a.real)!r}, {float(a.imag)!r})"
        return repr(a.item())
    if a.ndim == 1:
        return "[" + ", ".join(lit(x) for x in a) + "]"
    if a.ndim == 2:  # a column of one needs ;; to be a grid, and a minus is no subtraction here
        return "[" + "; ".join(" ".join(lit(x) for x in row) for row in a) + (";;]" if a.shape[1] == 1 else "]")
    parts = [lit(a[..., k]) for k in range(a.shape[-1])]
    return "[" + (";" * a.ndim).join(parts) + (";" * a.ndim if len(parts) == 1 else "") + "]"


def shown(a):
    """The values in the order in which a grid is printed: page after page, and each row by row."""
    a = np.asarray(a)
    return a.ravel() if a.ndim < 3 else a.transpose(*range(a.ndim - 1, 1, -1), 0, 1).ravel()


def numbers(s):
    return [
        complex(float(m[0]), float((m[1] or "+").replace(" ", "") + m[2])) if m[2] else float(m[0])
        for m in re.findall(
            r"(-?(?:inf|nan|\d[\d.]*(?:e[-+]?\d+)?))(?:( [-+] )(-?(?:inf|nan|\d[\d.]*(?:e[-+]?\d+)?))i)?", s
        )
    ]


ALL = "use complex, linear, statistics, special, random, distributions, calculus, optimize, fitting, signal, polynomials, integers, fractions, automatic\n"


def cases():
    f = lambda *s: R.normal(size=s)
    z = lambda *s: f(*s) + 1j * f(*s)
    out = []
    C = lambda name, code, want, tol=1e-9: out.append((name, code, shown(want), tol))
    for n in (1, 2, 5, 9):
        for make in (f, z):
            a, b, B = make(n, n), make(n), make(n, 3)
            k = "complex" if make is z else "real"
            C(f"solve {k} {n}", f"print(solve({lit(a)}, {lit(b)}) catch [])", np.linalg.solve(a, b)) if n > 1 else None
            C(f"solve many {k} {n}", f"q = {lit(B)}\nprint(solve({lit(a)}, q) catch q)", np.linalg.solve(a, B))
            C(f"inverse {k} {n}", f"q = {lit(a)}\nprint(inv(q) catch q)", np.linalg.inv(a))
            C(f"determinant {k} {n}", f"print(det({lit(a)}))", np.linalg.det(a))
            C(f"matrix_exp {k} {n}", f"print(expm({lit(a)}))", linalg.expm(a), 1e-8)
            C(f"norm {k} {n}", f"print(norm({lit(b)}), norm({lit(b)}, 3.0))", [np.linalg.norm(b), np.linalg.norm(b, 3)])
            t = make(n + 3, n)
            C(
                f"qr {k} {n}",
                f"q = {lit(t)}\nf = qr(q)\nprint(norm(f.q * f.r - q) + norm(f.q' * f.q - identity({n + 3}, q[0, 0])) + norm(tril(f.r) - map((x, y) => x * y, f.r, build({n + 3}, {n}, (i, j) => if i == j: one(q[0, 0]) else: zero(q[0, 0])))))",
                [0.0],
                1e-12,
            )
            y = make(n + 3)
            C(
                f"least squares {k} {n}",
                f"print(leastsquares({lit(t)}, {lit(y)}) catch [])",
                np.linalg.lstsq(t, y, rcond=None)[0],
            )
            h = t.conj().T @ t
            h = (h + h.conj().T) / 2
            C(f"cholesky {k} {n}", f"q = {lit(h)}\nprint(cholesky(q) catch q)", np.linalg.cholesky(h))
            w = np.linalg.eigvals(a)
            C(
                f"eigen {k} {n}",
                f"q = map(x => complex(x), {lit(a)})\ne = eigen(q)\nprint(norm(q * e.vectors - map((v, l) => v * l, e.vectors, transpose(e.values))), sum(e.values), product(e.values))",
                [0, w.sum(), w.prod()],
                1e-8,
            )
        a = f(n, n)
        s = a + a.T
        w, v = np.linalg.eigh(s)
        C(
            f"symmetric eigenvalues {n}",
            f"q = {lit(s)}\ne = eigensymmetric(q)\nprint(e.values, norm(q * e.vectors - map((v, l) => v * l, e.vectors, transpose(e.values))), norm(transpose(e.vectors) * e.vectors - identity({n})))",
            [*w, 0, 0],
            1e-10,
        )
        for m in (n, n + 2, max(n - 1, 1)):
            a = f(n, m)
            C(
                f"svd {n} x {m}",
                f"q = {lit(a)}\nf = svd(q)\nprint(f.values, norm(f.u * diagm(f.values) * f.v' - q), rank(q), cond(q))",
                [*np.linalg.svd(a, compute_uv=False), 0, np.linalg.matrix_rank(a), np.linalg.cond(a)],
                1e-9,
            )
            C(f"pseudo inverse {n} x {m}", f"print(pinv({lit(a)}))", np.linalg.pinv(a))
    a = np.outer(f(4), f(4)) + np.outer(f(4), f(4))
    C(
        "svd of rank 2",
        f"q = {lit(a)}\nf = svd(q)\nprint(rank(q), norm(f.u * diagm(f.values) * f.v' - q), norm(transpose(f.u) * f.u - identity(4)))",
        [2, 0, 0],
        1e-10,
    )
    C("pseudo inverse of rank 2", f"print(pinv({lit(a)}))", np.linalg.pinv(a, rcond=1e-12), 1e-6)
    C(
        "eigenvalues of a defective grid",
        "print(sum(map(v => abs(v - Complex(2.0, 0.0)), eigvals([2.0 1.0 0.0; 0.0 2.0 1.0; 0.0 0.0 2.0]))))",
        [0.0],
        1e-4,
    )
    # grids of any number of dimensions
    a, b = f(3, 4, 2), f(3, 1)
    p = f(2, 3, 4, 2)
    q = f(4, 5, 2)
    C(
        "broadcast",
        f"print({lit(a)} .* {lit(b)})",
        a * b.reshape(b.shape + (1,) * (a.ndim - b.ndim)),
    )
    C("permutedims", f"print(permutedims({lit(p)}, [2, 0, 3, 1]))", p.transpose(2, 0, 3, 1))
    C("contract", f"print(contract({lit(p)}, {lit(q)}, [2, 3], [0, 2]))", np.tensordot(p, q, ([2, 3], [0, 2])))
    for d in range(3):
        C(
            f"sum along {d}",
            f"q = {lit(a)}\nprint(sum(q, dims: {d}), max(q, {d}), mapslices(median, q, {d}), cumsum(q, {d}), reverse(q, {d}), circshift(q, 3, {d}), selectdim(q, {d}, 1))",
            np.concatenate(
                [
                    shown(x)
                    for x in (
                        a.sum(d, keepdims=True),
                        a.max(d, keepdims=True),
                        np.median(a, d, keepdims=True),
                        a.cumsum(d),
                        np.flip(a, d),
                        np.roll(a, 3, d),
                        a.take(1, d),
                    )
                ]
            ),
        )
    C(
        "repeat and cat",
        f"q = {lit(a)}\nprint(repeat(q, [2, 1, 3]), cat(q, q, 1), q[1..2, 0..1, 1..1])",
        np.concatenate([shown(x) for x in (np.tile(a, (2, 1, 3)), np.concatenate([a, a], 1), a[1:3, 0:2, 1:2])]),
    )
    C("kronecker", f"print(kron({lit(a[0])}, {lit(b)}))", np.kron(a[0], b))
    # statistics
    for n in (2, 5, 40):
        x, y = f(n) * 3 + 1, f(n)
        s = ", ".join
        X, Y = lit(x), lit(y)
        l = stats.linregress(x, y) if n > 2 else None
        C(
            f"statistics {n}",
            f"x = {X}\nprint(mean(x), std(x), median(x), quantile(x, 0.1), quantile(x, 0.77), skewness(x), kurtosis(x), covariance(x, {Y}), correlation(x, {Y}), rankcorrelation(x, {Y}))",
            [
                x.mean(),
                x.std(ddof=1),
                np.median(x),
                np.quantile(x, 0.1),
                np.quantile(x, 0.77),
                stats.skew(x),
                stats.kurtosis(x),
                np.cov(x, y)[0, 1],
                np.corrcoef(x, y)[0, 1],
                stats.spearmanr(x, y)[0],
            ],
        )
        if l:
            C(
                f"fit_line {n}",
                f"f = fit(Line, {X}, {Y})\nprint(f.slope, f.start, f.r2, f.slopeerror, f.starterror)",
                [l.slope, l.intercept, l.rvalue**2, l.stderr, l.intercept_stderr],
            )
            t = stats.ttest_ind(x, y, equal_var=False)
            u = stats.ttest_1samp(x, 0.5)
            C(
                f"t tests {n}",
                f"a = ttest({X}, {Y})\nb = ttest({X}, 0.5)\nprint(a.statistic, a.pvalue, b.statistic, b.pvalue)",
                [t.statistic, t.pvalue, u.statistic, u.pvalue],
            )
        c, e = np.histogram(x, 7)
        C(f"histogram {n}", f"h = histogram({X}, 7)\nprint(h.edges, h.counts)", [*e, *c])
    r = np.round(f(30), 1)
    C(
        "ranks and sorting with ties",
        f"x = {lit(r)}\nprint(ranks(x), sort(x), order(x), unique(x))",
        [*stats.rankdata(r), *np.sort(r), *np.argsort(r, kind="stable"), *np.unique(r)],
    )
    # special functions and distributions
    for a, x in [(0.3, 0.1), (0.5, 3.0), (2.5, 1.7), (10.0, 12.0), (100.0, 90.0), (1000.0, 1100.0)]:
        C(
            f"gammalower({a}, {x})",
            f"print(gammalower({a}, {x}), gammaupper({a}, {x}), digamma({a}), beta({a}, {x}))",
            [special.gammainc(a, x), special.gammaincc(a, x), special.digamma(a), special.beta(a, x)],
            1e-10,
        )
    for a, b, x in [(0.5, 0.5, 0.3), (2.0, 3.0, 0.4), (20.0, 5.0, 0.9), (100.0, 200.0, 0.3), (0.1, 4.0, 0.01)]:
        C(f"betalower({a}, {b}, {x})", f"print(betalower({a}, {b}, {x}))", [special.betainc(a, b, x)], 1e-10)
    C("digamma below zero", "print(digamma(-1.5), digamma(-0.3))", [special.digamma(-1.5), special.digamma(-0.3)])
    for name, d, xs in [
        ("Normal(1.5, 2.0)", stats.norm(1.5, 2), (-3.0, 1.0, 4.0)),
        ("Uniform(1.0, 4.0)", stats.uniform(1, 3), (2.0, 3.5)),
        ("Exponential(0.7)", stats.expon(scale=1 / 0.7), (0.1, 5.0)),
        ("StudentT(3.0)", stats.t(3), (-2.0, 0.5, 6.0)),
        ("StudentT(50.5)", stats.t(50.5), (-2.0, 0.5)),
        ("ChiSquared(4.0)", stats.chi2(4), (0.5, 9.0)),
        ("FisherF(3.0, 8.0)", stats.f(3, 8), (0.5, 4.0)),
        ("Gamma(2.5, 1.5)", stats.gamma(2.5, scale=1.5), (0.5, 6.0)),
        ("Beta(2.0, 5.0)", stats.beta(2, 5), (0.1, 0.6)),
    ]:
        for x in xs:
            C(f"{name} at {x}", f"d = {name}\nprint(density(d, {x}), below(d, {x}))", [d.pdf(x), d.cdf(x)], 1e-10)
        for p in (1e-6, 0.025, 0.5, 0.9, 0.999):
            C(f"{name} quantile {p}", f"print(quantile({name}, {p}))", [d.ppf(p)], 1e-8)
    for name, d in [("Binomial(12, 0.3)", stats.binom(12, 0.3)), ("Poisson(4.5)", stats.poisson(4.5))]:
        C(
            name,
            f"d = {name}\nprint(for k in 0..12: density(d, k), for k in 0..12: below(d, k))".replace(
                "print(for k in 0..12: density(d, k), for", "a = for k in 0..12: density(d, k)\nprint(a)\nb = for"
            ).replace("below(d, k))", "below(d, k)\nprint(b)"),
            [*d.pmf(range(13)), *d.cdf(range(13))],
            1e-10,
        )
    C(
        "far tails keep their digits",
        "print(below(Normal(0.0, 1.0), -30.0) * 1e197, below(StudentT(4.0), -1e5) * 1e19)",
        [stats.norm.cdf(-30) * 1e197, stats.t(4).cdf(-1e5) * 1e19],
        1e-9,
    )
    # signals
    for n in (1, 2, 7, 8, 12, 30):
        x = z(n)
        C(f"fft {n}", f"x = {lit(x)}\nprint(fft(x), inversefft(x))", [*np.fft.fft(x), *np.fft.ifft(x)])
    x = f(3, 4, 5)
    C(
        "fft in 3 dimensions",
        f"x = {lit(x)}\ny = fft(x)\nprint(y, inversefft(y))",
        [*shown(np.fft.fftn(x)), *shown(x)],
    )
    a, b = f(50), f(60)
    C("convolve", f"print(convolve({lit(a)}, {lit(b)}))", np.convolve(a, b))
    a, b = f(3, 4), f(2, 3)
    C("convolve in 2 dimensions", f"print(convolve({lit(a)}, {lit(b)}))", signal.convolve2d(a, b))
    # curves
    for n in (2, 3, 4, 9):
        x, y = np.sort(f(n)), f(n)
        at = np.linspace(x[0] - 0.1, x[-1] + 0.1, 11)
        s = interpolate.CubicSpline(x, y)
        C(
            f"spline through {n}",
            f"s = spline({lit(x)}, {lit(y)})\nys = for x in {lit(at)}: evaluate(s, x)\nprint(ys)",
            s(at),
            1e-7,
        )
    x = np.linspace(0, 2, 12)
    y = f(12)
    C(
        "fit_polynomial",
        f"print((fit(Polynomial[Real], {lit(x)}, {lit(y)}, 4) catch Polynomial([0.0])).terms)",
        np.polynomial.polynomial.polyfit(x, y, 4),
        1e-8,
    )
    a = f(4, 5, 3)
    C(
        "interpolate in 3 dimensions",
        f"print(interpolate({lit(a)}, [1.3, 2.7, 0.4]))",
        interpolate.RegularGridInterpolator([range(k) for k in a.shape], a)([1.3, 2.7, 0.4]),
    )
    c = f(7)
    C(
        "roots",
        f"p = Polynomial({lit(c)})\nr = roots(p)\nprint(sum(r), product(r), sum(for z in r: abs(evaluate(p, z))))",
        [np.roots(c[::-1]).sum(), np.roots(c[::-1]).prod(), 0],
        1e-8,
    )
    q, r = np.polydiv(c[::-1], c[3::-1])
    C(
        "divide polynomials",
        f"d = divide(Polynomial({lit(c)}), Polynomial({lit(c[:4])}))\nprint(d.quotient.terms, d.rest.terms)",
        [*q[::-1], *r[::-1]],
        1e-8,
    )
    # calculus
    C(
        "integrals",
        "inf = 1.0 / 0.0\nprint(integrate(x => sqrt(x), 0.0, 1.0).value, integrate(x => 1.0 / (1.0 + x * x), -inf, inf).value, integrate(x => exp(-x), 1.0, inf).value, integrate(x => abs(x - 0.3), 1.0, 0.0).value, integrate(x => log(x), 0.0, 1.0).value, integrate(x => sin(50.0 * x), 0.0, 3.0).value)",
        [2 / 3, np.pi, np.exp(-1), -0.29, -1, (1 - np.cos(150)) / 50],
        1e-8,
    )
    C(
        "integrals in 2 to 4 dimensions",
        "print(integrate(p => exp(-(p[0]^2 + p[1]^2)), [-3.0, -3.0], [3.0, 3.0], 1e-8).value, integrate(p => sin(p[0] + 2.0 * p[1] * p[2]), [0.0, 0.0, 0.0], [1.0, 1.0, 1.0], 1e-8).value, integrate(p => p[0] * p[1] * p[2] * p[3], [0.0, 0.0, 0.0, 0.0], [1.0, 1.0, 1.0, 2.0], 1e-8).value)",
        [np.pi * special.erf(3) ** 2, 0.7475397063, 0.25],
        1e-6,
    )
    from scipy.integrate import solve_ivp, tplquad

    out[-1] = (
        *out[-1][:2],
        np.array(
            [np.pi * special.erf(3) ** 2, tplquad(lambda a, b, c: np.sin(c + 2 * a * b), 0, 1, 0, 1, 0, 1)[0], 0.25]
        ),
        1e-6,
    )
    lorenz = lambda t, y: [10 * (y[1] - y[0]), y[0] * (28 - y[2]) - y[1], y[0] * y[1] - 8 / 3 * y[2]]
    C(
        "the Lorenz equations",
        "f = (t, y) => [10.0 * (y[1] - y[0]), y[0] * (28.0 - y[2]) - y[1], y[0] * y[1] - 8.0 / 3.0 * y[2]]\nmatch solveode(f, [1.0, 1.0, 1.0], 0.0, 3.0, 1e-11):\n    StepTooSmall: print(0.0)\n    p: print(final(p))",
        solve_ivp(lorenz, (0, 3), [1, 1, 1], rtol=1e-12, atol=1e-12, method="DOP853").y[:, -1],
        1e-6,
    )
    C(
        "a complex equation, backwards",
        "match solveode((t, y) => [Complex(0.0, 1.0) * y[0]], [Complex(1.0, 0.0)], 2.0, 0.0, 1e-10):\n    StepTooSmall: print(0.0)\n    p: print(final(p))",
        [np.exp(-2j)],
        1e-7,
    )
    # derivatives and lowest points
    C(
        "derivatives",
        "print(derivative(x => exp(sin(x)) / (1.0 + x^2), 0.7), derivative(x => derivative(y => tanh(y) * log(y), x), 1.3), derivative(x => sqrt(atan(x) + pow(x, 2.5)), 0.9))",
        [optimize.approx_fprime([v], g, 1e-7)[0] for v, g in []] or [*derivs()],
        1e-9,
    )
    C(
        "zeros",
        "print(findroot(x => cos(x) - x, 0.0, 1.0) catch 9.0, findroot(x => x^3 - 2.0 * x - 5.0, 2.0, 3.0) catch 9.0, solveequations(v => [v[0]^2 + v[1]^2 - 4.0, exp(v[0]) + v[1] - 1.0], [1.0, -1.7]) catch [9.0, 9.0])",
        [
            optimize.brentq(lambda x: np.cos(x) - x, 0, 1, xtol=1e-15),
            optimize.brentq(lambda x: x**3 - 2 * x - 5, 2, 3, xtol=1e-15),
            *optimize.fsolve(lambda v: [v[0] ** 2 + v[1] ** 2 - 4, np.exp(v[0]) + v[1] - 1], [1, -1.7], xtol=1e-14),
        ],
        1e-9,
    )
    C(
        "lowest points",
        "print(minimize(v => 100.0 * (v[1] - v[0]^2)^2 + (1.0 - v[0])^2 + 100.0 * (v[2] - v[1]^2)^2 + (1.0 - v[1])^2, [-1.2, 1.0, 0.5]).at, minimizerough(v => abs(v[0] - 2.0) + (v[1] + 1.0)^2, [0.5, 0.5]).at)",
        [1, 1, 1, 2, -1],
        1e-5,
    )
    x = np.linspace(0, 4, 25)
    y = 2.5 * np.exp(-1.3 * x) + 0.5 + 0.05 * f(25)
    C(
        "fit",
        f"print(fit((p, x) => p[0] * exp(-p[1] * x) + p[2], {lit(x)}, {lit(y)}, [1.0, 1.0, 0.0]).at)",
        optimize.curve_fit(lambda x, a, b, c: a * np.exp(-b * x) + c, x, y, [1, 1, 0], xtol=1e-14, ftol=1e-14)[0],
        1e-6,
    )
    # exact numbers
    C(
        "fractions",
        "h = build(6, 6, (i, j) => fraction(1, i + j + 1))\nprint(sum(map(x => Real(x), inv(h) catch h)), length(filter(x => x == fraction(1), (inv(h) catch h) * h)))",
        [36.0, 6],
    )
    return out


def derivs():
    import cmath

    g = lambda x: cmath.exp(cmath.sin(x)) / (1 + x * x)
    h = lambda x: cmath.sqrt(cmath.atan(x) + x**2.5)
    k = lambda y: (1 - cmath.tanh(y) ** 2) * cmath.log(y) + cmath.tanh(y) / y
    e = 1e-30j
    return [(g(0.7 + e)).imag / 1e-30, (k(1.3 + e)).imag / 1e-30, (h(0.9 + e)).imag / 1e-30]


def main(lily, check):
    d = tempfile.mkdtemp()
    todo = cases()
    bad = 0
    for i, (name, code, want, tol) in enumerate(todo):
        open(f"{d}/a.lil", "w").write(ALL + code + "\n")
        r = sh(lily, "run", f"{d}/a.lil")
        got = np.array(numbers(r.stdout))
        ok = r.returncode == 0 and got.shape == want.shape and np.allclose(got, want, rtol=tol, atol=tol)
        if not ok:
            bad += 1
            check(
                f"library: {name}",
                False,
                (
                    r.stderr
                    or f"got {got[:6]}, want {want[:6]}, off by {np.max(np.abs(got - want)) if got.shape == want.shape else 'shape'}"
                )[:500],
            )
    check(f"the library agrees with NumPy and SciPy in {len(todo)} cases", not bad, f"{bad} differ")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "./lily", lambda n, ok, w="": print("pass" if ok else "FAIL", n, w))
