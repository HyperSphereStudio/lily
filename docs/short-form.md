# The short form: the same program in the least room

Lily has one language and two ways to write it down. The usual one is made for reading, by anybody, from the first day. The short one is for people who know Lily well and want as much as possible in front of their eyes at once. It is never needed, and nothing else in these documents uses it.

``` text
lily shorter hello.lil > hello.lils      # into the short form
lily longer hello.lils > hello.lil       # and back
```

This program

```
type Account:
    owner: Text
    balance: Real

public take(a: Account, wanted: Real) -> Account:
    if wanted > a.balance or not (wanted > 0):
        return a
    Account(a.owner, a.balance - wanted)

var mine = Account("Ada", 100)
for x in [30, 90]:
    mine = take(mine, x)
    print(x, mine.balance)
```

is this in the short form:

``` text
typ Account{owner:Text;balance:Real}

pub take(a:Account,wanted:Real)->Account{
 if wanted>a.balance|!(wanted>0){ret a}
 Account(a.owner,a.balance-wanted)}

var mine=Account("Ada",100)
for x in[30,90]{mine=take(mine,x);print(x,mine.balance)}
```

## How it differs

Both are the same words in the same order, one for one. So there is nothing to decide when going from one to the other, and nothing gets lost: names, remarks and empty lines stay.

- **A block goes in braces,** `{` and `}`, and a `;` or a new line goes between its steps. Spaces at the start of a line mean nothing. A block that has one step on the same line keeps its `:`, as in `if x>1:ret x`.
- **Spaces are left out** wherever the words can be told apart without them. In `[1 -2;3 4]` they stay, because there they mean something.
- **The long words of Lily have short ones:**

| | | | |
|---|---|---|---|
| `and` `&` | `or` `\|` | `not` `!` | `else` `el` |
| `return` `ret` | `break` `brk` | `continue` `cnt` | `while` `whl` |
| `match` `mat` | `where` `whr` | `catch` `cch` | `finally` `fin` |
| `type` `typ` | `concept` `cpt` | `claim` `clm` | `context` `ctx` |
| `public` `pub` | `open` `opn` | `extend` `ext` | `proven` `prv` |
| `quote` `quo` | | | |

`if`, `for`, `in`, `use`, `var` and `try` are short enough.

- **A name that is one of these short words** gets a `` ` `` in front: a value called `ret` is `` `ret ``. In the usual form, `ret`, `el` and the others are names like any other.
- **What stands in a text** between `{` and `}`, as in `"{length(xs)}"`, is written as always.

The names of functions and types stay as they are, because they belong to the library and to you. Whoever wants shorter ones makes them: `len = length`.

## Working with it

A file whose name ends in `.lils` is in the short form. It runs, and other files can use it, like any other: `lily run hello.lils`, `use hello`. If `hello.lil` is there too, `use hello` takes that one. A package is always in the usual form, since others have to read it before they approve it. Mistakes are shown in the line as you wrote it.

`lily longer` lays a program out anew: four spaces for each step inwards, and one step on each line. Where you had spread one step over several lines and it fits in one, it comes back as one.

## When to write shorter, and when shorter words

The short form leaves out letters. It does not leave out steps. A loop is still a loop there, and `sum(xs .^ 2)` says more in less room than any spelling of that loop. That way of writing less comes first, and [interfaces](interfaces.md) shows it.
