# The library

Write `use statistics` at the top of your program, and `mean(xs)` is yours. What is under "base" is always there.

```
use statistics, linear
heights = [1.62, 1.75, 1.80, 1.68]
print(mean(heights), std(heights))
print([2.0 1.0; 1.0 3.0] \ [3.0, 5.0])      # 2x + y = 3 and x + 3y = 5
```

All of it is written in Lily, in `compiler/library`, so you can read how anything works, and copy it if you like. It is built into the compiler, and was checked against NumPy and SciPy on 234 cases of random data.

| Module | What is in it |
|---|---|
| base (no `use`) | `copy` for a value of its own; lists, sorting and searching; arrays of any number of dimensions, see [below](#arrays); `tan`, `atan`, `hypot`, `clamp`, `spaced` and other small functions |
| base, for keys and sets | `Dict`, `dict`, `get`, `remove`, `keys`, `values`, `merge`, `mapvalues`, `counts`, `groupby`; `Set`, `set`, `add`, `union`, `common`, `without`, `issubset`; `map` and `filter` on both; `enumerate`, `pairs`, `sortby`, `takelast`, `insert`, `removeat` |
| `collections` | `Queue` and `Heap`: `queue`, `heap`, `add`, `next`, `take` |
| base, for text | `letters`, `slice`, `split`, `lines`, `join`, `trim`, `replace`, `find`, `contains`, `startswith`, `endswith`, `repeat`, `uppercase`, `lowercase`, `bytes`; `\x1b` for the character with that number; `round(x, digits: 2)` for the closest number with two digits after the dot |
| base, for reading | `read(Int, "42")`, `read(Real, "2.5")`, `read(Header, bytes)`, `Stream` and `rest` for bytes that are read one thing after another |
| base, for whole numbers | `bitand`, `bitor`, `bitxor`, `shiftleft`, `shiftright`, `wrapadd`, `wrapmul` |
| base, for a fixed dot | `Fixed`: real numbers for chips that have only whole ones, with 16 bits after the dot, and `sin`, `exp`, `sqrt` and others made by shifting and adding. `Fixed8`, `Fixed4`, `Fixed2`: from -1 to just below 1 in 8, 4 or 2 bits, for machine learning. `fixed(x)`, `fixed8(x)`, `fixed4(x)`, `fixed2(x)` make them; `nearest(Fixed4, x)` never stops, but takes the closest there is |
| `terminal` | colours and styles, `moveto`, `clearscreen`, `screensize`, `read(Key, Keyboard)`, `ask`, `editline`, `typedwithin`, `width` |
| `os` | time, programs, settings, folders and the computer: `now`, `ticks`, `sleep`, `arguments`, `run`, `setting`, `set`, `home`, `processors`, `memorysize`, `iswindows`, `exit`. See [the operating system](os.md) |
| `libc`, `posix`, `linux`, `macos`, `windows` | what each system offers, as numbers, structs and functions. `os` is built on them |
| `bindings` | writes such definitions down for C, Python, Julia, C# and Rust |
| `files` | `read(Text, File(name))`, `write(x, File(name))`, `add(File(name), text)`, `exists`, `islink`, `remove`, `rename`, `replace` (writes beside it first, so a file is never half there), `make(Folder(name))`, `contents(Folder(name))`, `warn` |
| `contexts` | compiles and runs text in contexts that your program opens: `source`, `newcontext(code, "gpu")`, `add`, `run`, `ask`, `close` |
| `compiler` | the compiler's own structs, with the names and fields they have in C: `parse(text)` gives the syntax tree, a `Node`; `tokens(text)` its words; `compiled(text)` the whole program as `Core`. `findall(tree, N_CALL)` finds every call, and `sourceof(tree)` writes a tree as a program again, also one that you changed or made |
| `foreign` | for calling C: `Address`, `memory`, `free`, `read(T, address)`, `write(x, address)`, `withzero`, `untilzero`, `wide`, `lasterror`, `whynot` |
| `linear` | `solve` or `a \ b`, `inv`, `det`, `tr`, `lu`, `qr`, `cholesky`, `leastsquares`, `eigen`, `eigvals`, `eigensymmetric`, `schur`, `svd`, `svdvals`, `rank`, `cond`, `pinv`, `exp` of a matrix, `norm`, `kron`, `cross`, `identity`, `diag`, `diagm`, `triu`, `tril`, `issymmetric` |
| `complex`, `fractions` | complex numbers over any real type; exact fractions |
| `packed` | many small numbers in little room: `pack` for a list of `i2`, `i4`, `i8`, `Fixed4` and so on; `quantize(i4, xs)` for real numbers as small whole ones with a scale, and `dot` on them |
| `integers` | `gcd`, `isprime`, `primes`, `factor`, `divisors`, `powermod`, and `Mod` for numbers modulo m |
| `automatic` | exact derivatives of ordinary code: `derivative`, `gradient`, `jacobian`, `hessian` |
| `calculus` | `integrate` in one or more dimensions and to infinity, `solveode`, `trapezoid` |
| `optimize` | `findroot`, `solveequations`, `minimize`, `minimizerough`, `fit` |
| `statistics` | `mean`, `std`, `median`, `quantile`, `correlation`, `histogram`, `fit(Line, x, y)`, `ranks`, `summary` |
| `distributions` | `density`, `below`, `quantile`, `draw` for ten distributions; t-tests and a chi-squared test |
| `random` | repeatable random numbers from a seed you hold. Not for secrets |
| `special` | `gamma`, `erf`, `beta`, `digamma`, and their incomplete forms |
| `signal` | `fft` of any length in any number of dimensions, `convolve`, `powerspectrum` |
| `polynomials`, `fitting` | arithmetic, division and `roots`; splines, interpolation, `fit(Polynomial[Real], x, y, degree)` |

## Arrays

An `Array[T, N]` holds values of the type `T` in `N` dimensions: `Array[Real, 2]` is a matrix of reals. `Array[T]` is short for `Array[T, 1]`, a list. All of this is in base, and nearly everything is written once, for every `N`. [Guide 3](guide/3-going-deep.md#arrays-with-any-number-of-dimensions) shows how it is written. Names and rules are Julia's.

| For | There is |
|---|---|
| making one | `[1 2; 3 4]`, `zeros(2, 3)`, `ones(Int, 2, 3)`, `fill(7, 2, 3)`, `build(2, 3, (i, j) => ...)`, `reshape(xs, 2, 3)` |
| its size | `size`, `length`, `ndims`, `axes`, `eachindex`, `cartesianindices` |
| parts | `g[a, b]`, `slice(g, a, b)`, `selectdim`, `eachrow`, `eachcol`, `eachslice`, `vec`, `dropdims` |
| putting together | `[a b; c d]`, `cat(a, b, dims: 1)`, `vcat`, `hcat`, `stack`, `repeat` |
| another order | `g'`, `transpose`, `permutedims`, `reverse`, `circshift`, `rotl90`, `rotr90`, `rot180` |
| along a dimension | `sum`, `product`, `min`, `max`, `cumsum`, `cumprod`, `diff`, `sort`, `mapslices`, all with `dims` |
| searching | `findall`, `argmax`, `argmin`, `count`, `any`, `all`, `x in g`. The last three of the functions take a question, `any(x => x > 3, g)`, or the answers, `any(g .> 3)` |
| products | `a * b`, `outer`, `contract` for any number of dimensions |

A size, and a place in all dimensions at once, is a tuple: `size(g)` is `(2, 3)`, and `g[(1, 2)]` is `g[1, 2]`. Where a size goes, the numbers can also stand side by side: `zeros(2, 3)` is `zeros((2, 3))`. To work with any array in a function of your own, ask for `size(a)` and `items(a)`, which is all values as a list.

What is not as in Julia: counting starts at 0. `map` needs arrays of one size, and a dot stretches. A list is a plain column, so `v' * v` is a list of one value; `dot(v, v)` is the number. `div` rounds down, as `fld` does there, and not towards 0. A part is a copy, never a view.

## How it fits together

There is one name for one idea, and the types decide what happens. `read` reads a number from text, a struct from bytes and a text from a file. `remove` removes a key from a dictionary and a file from the disk. So there are no names like `read_int_from_file`, and your own types can join in with `extend`. [Guide 3](guide/3-going-deep.md) has the list of functions to extend, so that a type of yours behaves like a built-in one.

## Tuples

`(1, "a", 2.5)` puts values together without a type of its own, in any length. `t[0]` and `t[last]` are its parts, and `(a, b, c) = t` gives each a name. How long it is, is part of its type, so it needs no memory from a list.

If all parts have one type, it is an `NTuple[T, N]` and can do what a list can: loops, `t[i]`, `sum`, `in`, `sort`. `N` is then an ordinary number in the function, and known before the program runs:

```lily
scalar(a: NTuple[T, N], b: NTuple[T, N]) = sum(for i in 0..<N: a[i] * b[i])
print(scalar((1.0, 2.0, 2.0), (3.0, 0.0, 1.0)))    # 5.0
print(ntuple(i => i * i, 4))                       # (0, 1, 4, 9)
```

## How general it is
- Dictionaries, sets, queues, heaps, pairs and everything about lists work for every type, yours included, and for arrays and dictionaries inside each other.
- `solve`, `inv`, `det`, `lu`, products and `contract` work for every number type that can be added, multiplied and divided.
- `qr`, `leastsquares`, `cholesky`, `eigen` and `exp` work for reals and complex numbers. `svd` and `eigensymmetric` are for reals only.
- The number of dimensions is part of the type and known before the program runs. How long they are is checked while it runs.
- Statistics, distributions, optimisation and curves are for `Real` only.

## Limits

- No upper and lower case, CSV, JSON, dates or sparse matrices yet.
- A dictionary gives the same order on every machine, so its hashes are no secret. Someone who chooses the keys on purpose can make it slow; for keys from strangers, set a limit on how many you accept.
- `get(d, key)` gives `none` when nothing is there. If the values themselves can be `none`, the two look the same, so ask `key in d`.
- An array keeps the first dimension together in memory, as Julia, MATLAB and Fortran do. NumPy and C do the opposite. When two arrays with a different number of dimensions are combined, their first dimensions are lined up.
- Numbers have their true size in a list, but a list of `i4` or `i2` still takes a whole byte for each; `pack` puts two or four into one. There are no small real numbers, such as `f16` or `bf16`, yet.
- Everything is interpreted, so heavy calculations are many times slower than C or NumPy.
- `solve` refuses only matrices that are exactly singular. Look at `cond` when the answer matters.
- Matrices are kept in full, so the module suits hundreds of rows, not tens of thousands.
