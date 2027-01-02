# Guide 1: First steps

This guide is for you if you have never programmed before. It takes about an hour. You need nothing but Lily.

A **program** is a list of instructions. Lily reads them from top to bottom and does what they say. That is all there is to it. The rest is learning which instructions there are.

## 1. Say hello

Open a terminal and type `lily`. Lily greets you and waits. Type this and press Enter:

```
print("hello")
```

It shows:

``` text
hello
```

`print` shows something on the screen. What goes in the brackets is what you want to see. Words go between quotation marks, so that Lily knows they are words and not instructions.

To leave, type `bye`.

## 2. Keep it in a file

What you type into `lily` is gone when you leave. To keep a program, write it in a file. Any simple text editor will do. Save this as `hello.lil`:

```
print("hello")
print("this is my first program")
```

Then type `lily run hello.lil` in the terminal. It shows:

``` text
hello
this is my first program
```

From here on, you can try every example either way.

## 3. Lily can calculate

```
print(2 + 3)
print(10 - 4)
print(6 * 7)
print(2^3)
```

It shows:

``` text
5
6
42
8
```

The star means "times", and `^` means "to the power of". Brackets work as they do in school.

Numbers with a dot are for measuring, and numbers without are for counting. Dividing shows the difference:

```
print(7 / 2)
print(div(7, 2))
print(7 % 2)
```

It shows:

``` text
3.5
3
1
```

Seven apples for two people: with `/`, Lily cuts the last apple in half, and each gets 3.5. With `div`, each gets 3 whole ones, and `%` says that 1 is left over.

## 4. Give things a name

```
price = 4
amount = 3
print(price * amount)
```

It shows:

``` text
12
```

`price = 4` means: from now on, `price` stands for 4. Pick names that say what something is. You will thank yourself next week.

You can put a value into the middle of a text. Write its name between `{` and `}`:

```
name = "Ada"
age = 7
print("{name} is {age} years old, and next year she is {age + 1}")
```

It shows:

``` text
Ada is 7 years old, and next year she is 8
```

## 5. Things that change

A name keeps its value for good. That way you can trust it. If something should change, say so with `var`, which is short for "variable":

```
var points = 0
points = points + 10
points += 5
print(points)
```

It shows:

``` text
15
```

`points += 5` is a short way to write `points = points + 5`.

**Try this:** take the word `var` away and run it again. Lily tells you which line is the problem, and what to write.

## 6. Mistakes are normal

Everybody who programs makes mistakes all day long. Lily's messages are there to help. Here is one. The program is:

``` text
count = 3
print(cuont)
```

Lily answers:

``` text
mistake.lil:2: I don't know 'cuont' here. Did you mean 'count'?
    print(cuont)
          ^
```

Read it in this order:

1. `mistake.lil:2` is the place: the file, and line 2.
2. The sentence says what happened, and often what to do.
3. The little `^` points at the exact spot.

## 7. Decide something

```
temperature = 31
if temperature > 30:
    print("it is hot")
    print("drink some water")
else if temperature > 15:
    print("it is nice")
else:
    print("take a coat")
```

It shows:

``` text
it is hot
drink some water
```

Two things matter here:

- The line that asks a question ends with a colon `:`.
- The lines that belong to it are **moved in by four spaces**. That is how Lily knows where they begin and end.

The questions you can ask:

| You write | It means |
|---|---|
| `a == b` | are they the same? (two signs, because one sign gives a name) |
| `a != b` | are they different? |
| `a < b`, `a > b` | smaller, larger |
| `a <= b`, `a >= b` | smaller or the same, larger or the same |
| `a > 3 and a < 9` | both must be true |
| `a == 1 or a == 2` | one is enough |
| `not done` | the opposite |

## 8. Do something many times

```
for _ in 1..3:
    print("knock")
```

It shows:

``` text
knock
knock
knock
```

Often you want to count along:

```
for i in 1..4:
    print("{i} times 7 is {i * 7}")
```

It shows:

``` text
1 times 7 is 7
2 times 7 is 14
3 times 7 is 21
4 times 7 is 28
```

`1..4` means from 1 to 4. The name `i` is 1 the first time, then 2, and so on. In the first example nobody asks for the number, so its name is just `_`.

With `by` you say how far each step goes. Below 0, it counts down:

```
for i in 10..1 by -3:
    print(i)
```

It shows:

``` text
10
7
4
1
```

And if you don't know how often, use `while`. It goes on as long as the answer is yes:

```
var money = 10
while money >= 3:
    print("one ice cream, please")
    money -= 3
print("{money} left")
```

It shows:

``` text
one ice cream, please
one ice cream, please
one ice cream, please
1 left
```

If a loop never ends, press Ctrl and C together. Nothing breaks.

## 9. Many things in one list

```
fruits = ["apple", "banana", "cherry"]
print(fruits)
print(length(fruits))
for fruit in fruits:
    print("I like {fruit}")
```

It shows:

``` text
[apple, banana, cherry]
3
I like apple
I like banana
I like cherry
```

Each thing has a place, and **the first place is 0**. Think of it as "how many steps from the beginning":

```
fruits = ["apple", "banana", "cherry"]
print(fruits[0])
print(fruits[2])
print(fruits[last])
print(fruits[1..])
```

It shows:

``` text
apple
cherry
cherry
[banana, cherry]
```

`fruits[1..]` is everything from place 1 on.

A list marked `var` can grow:

```
shopping = ["milk"]
add(shopping, "bread")
add(shopping, "tea")
print(sort(shopping))
```

It shows:

``` text
[bread, milk, tea]
```

With numbers, there is more to ask:

```
marks = [4, 9, 6, 8]
print(sum(marks), max(marks), min(marks), sort(marks))
```

It shows:

``` text
27 9 4 [4, 6, 8, 9]
```

## 10. Make your own instructions

`print` and `sum` are **functions**: instructions with a name. You can make your own. This one doubles a number:

```
double(x) = 2 * x
print(double(4))
print(double(double(4)))
```

It shows:

``` text
8
16
```

Read the first line as "the double of x is 2 times x". What you put in the brackets takes the place of `x`.

If it needs several steps, use a colon and move the steps in. The last line is the answer:

```
withtax(price):
    tax = price * 0.2
    price + tax
print(withtax(10.0))
```

It shows:

``` text
12.0
```

Functions are how people keep large programs easy to understand: each does one small thing, and its name says what.

## 11. A whole program

Here is everything together. It counts how often each word comes up.

```
text = "the cat and the dog and the bird"
counts = counts(split(text, " "))
for (word, n) in counts:
    if n > 1:
        print("{word}: {n} times")
```

It shows:

``` text
the: 3 times
and: 2 times
```

`split` cuts a text into a list of words. `counts` counts them. You did not have to write either: they come with Lily.

## From memory

Before you go on, answer these without looking, and then try them. It feels harder than reading the guide again, and it is what makes things stay.

1. What does `print(7 / 2, div(7, 2), 7 % 2)` show?
2. What is missing in `points = 0` if `points += 5` comes later?
3. What does `for i in 1..3: print(i)` show? And with `0..<3`?
4. `xs = [5, 6, 7]`. What is `xs[0]`, and what is `xs[last]`?
5. Write a function `half(x)` in one line.

Come back to them tomorrow. Two minutes are enough.

## What you know now

`print`, names, `var`, `if`, `for`, `while`, lists, and your own functions. That is enough for a great many programs. Good ones to try next:

1. Print the numbers from 1 to 30, but "fizz" for each that can be divided by 3. (Hint: `n % 3 == 0`.)
2. Make a list of your favourite films, and print them with their number in front. (Hint: `for (i, film) in enumerate(films)`.)
3. Write a function that tells whether a word reads the same from both ends. (Hint: `reverse(letters(word))`.)

Everything you write from now on can stay as it is. When you are curious whether it could be shorter, type `lily shorter hello.lil`: it shows you the next step, in your own program. [The ladder](../ladder.md) has all of them. And when a line in somebody else's program is too much at once, `lily longer FILE:12` unfolds line 12, step by step, into things you know.

When you want to do something and don't know how, type `help` in Lily, or `help for` to see what a word does, or go on to [Guide 2: Everyday Lily](2-everyday.md).
