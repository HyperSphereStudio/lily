# The library

Write `use statistics` at the top of your program, and `mean(xs)` is yours. What is under "base" is always there.

```
use statistics, linear
heights = [1.62, 1.75, 1.80, 1.68]
print(mean(heights), std(heights))
print(solve([[2.0, 1.0], [1.0, 3.0]], [3.0, 5.0]))      # 2x + y = 3 and x + 3y = 5
```

All of it is written in Lily, in `compiler/library`, so you can read how anything works, and copy it if you like. It is built into the compiler, and was checked against NumPy and SciPy on 234 cases of random data.

| Module | What is in it |
|---|---|
| base (no `use`) | `copy` for a value of its own; lists, sorting and searching; `Grid[T]` with any number of dimensions: `build`, `permute`, `slice`, `selectdim`, `join`, `tile`, `roll`, `reshape`, `collapse`, `eachline`, `contract`, `outer`, stretching `map`; `tan`, `atan`, `hypot`, `clamp`, `spaced` and other small functions |
| base, for keys and sets | `Dict`, `dict`, `get`, `remove`, `keys`, `values`, `merge`, `mapvalues`, `counts`, `groupby`; `Set`, `set`, `add`, `union`, `common`, `without`, `issubset`; `map` and `filter` on both; `numbered`, `pairs`, `sortby`, `takelast`, `insert`, `removeat` |
| `collections` | `Queue` and `Heap`: `queue`, `heap`, `add`, `next`, `take` |
| base, for text | `letters`, `slice`, `split`, `lines`, `join`, `trim`, `replace`, `find`, `contains`, `startswith`, `endswith`, `repeated`, `bytes`; `\x1b` for the character with that number; `round(x, digits: 2)` for the closest number with two digits after the dot |
| base, for reading | `read(Int, "42")`, `read(Real, "2.5")`, `read(Header, bytes)`, `Stream` and `rest` for bytes that are read one thing after another |
| base, for whole numbers | `bitand`, `bitor`, `bitxor`, `shiftleft`, `shiftright`, `wrapadd`, `wrapmul` |
| base, for a fixed dot | `Fixed`: real numbers for chips that have only whole ones, with 16 bits after the dot, and `sin`, `exp`, `sqrt` and others made by shifting and adding. `Fixed8`, `Fixed4`, `Fixed2`: from -1 to just below 1 in 8, 4 or 2 bits, for machine learning. `fixed(x)`, `fixed8(x)`, `fixed4(x)`, `fixed2(x)` make them; `nearest(Fixed4, x)` never stops, but takes the closest there is |
| `terminal` | colours and styles, `moveto`, `clearscreen`, `screensize`, `read(Key, Keyboard)`, `ask`, `editline`, `typedwithin`, `width` |
| `os` | time, programs, settings, folders and the computer: `now`, `ticks`, `sleep`, `run`, `setting`, `set`, `home`, `processors`, `memorysize`, `iswindows`, `exit`. See [the operating system](os.md) |
| `libc`, `posix`, `linux`, `macos`, `windows` | what each system offers, as numbers, structs and functions. `os` is built on them |
| `bindings` | writes such definitions down for C, Python, Julia, C# and Rust |
| `files` | `read(Text, File(name))`, `write(x, File(name))`, `add(File(name), text)`, `exists`, `islink`, `remove`, `rename`, `replace` (writes beside it first, so a file is never half there), `make(Folder(name))`, `contents(Folder(name))`, `warn` |
| `contexts` | compiles and runs text in contexts that your program opens: `source`, `newcontext(code, "gpu")`, `add`, `run`, `ask`, `close` |
| `foreign` | for calling C: `Address`, `memory`, `free`, `read(T, address)`, `write(x, address)`, `withzero`, `untilzero`, `wide`, `lasterror`, `whynot` |
| `linear` | `solve`, `inverse`, `determinant`, `lu`, `qr`, `cholesky`, `leastsquares`, `eigen`, `eigensymmetric`, `schur`, `svd`, `rank`, `condition`, `pseudoinverse`, `exponential`, `norm`, `kronecker` |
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

## How it fits together

There is one name for one idea, and the types decide what happens. `read` reads a number from text, a struct from bytes and a text from a file. `remove` removes a key from a dictionary and a file from the disk. So there are no names like `read_int_from_file`, and your own types can join in with `extend`. [Guide 3](guide/3-going-deep.md) has the list of functions to extend, so that a type of yours behaves like a built-in one.

## How general it is
- Dictionaries, sets, queues, heaps, pairs and everything about lists work for every type, yours included, and for lists, grids and dictionaries inside each other.
- `solve`, `inverse`, `determinant`, `lu`, products and `contract` work for every number type that can be added, multiplied and divided.
- `qr`, `leastsquares`, `cholesky`, `eigen` and `exponential` work for reals and complex numbers. `svd` and `eigensymmetric` are for reals only.
- The number of dimensions is checked while running, not while compiling: sizes are not part of types yet.
- Statistics, distributions, optimisation and curves are for `Real` only.

## Limits

- No upper and lower case, CSV, JSON, dates or sparse grids yet.
- A dictionary gives the same order on every machine, so its hashes are no secret. Someone who chooses the keys on purpose can make it slow; for keys from strangers, set a limit on how many you accept.
- `get(d, key)` gives `none` when nothing is there. If the values themselves can be `none`, the two look the same, so ask `key in d`.
- `Grid` keeps the first dimension together in memory, as Julia, MATLAB and Fortran do. NumPy and C do the opposite. When two grids with a different number of dimensions are combined, their first dimensions are lined up.
- Numbers have their true size in a list, but a list of `i4` or `i2` still takes a whole byte for each; `pack` puts two or four into one. There are no small real numbers, such as `f16` or `bf16`, yet.
- Everything is interpreted, so heavy calculations are many times slower than C or NumPy.
- `solve` refuses only grids that are exactly singular. Look at `condition` when the answer matters.
- Matrices are kept in full, so the module suits hundreds of rows, not tens of thousands.
