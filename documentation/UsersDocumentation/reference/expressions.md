# Expressions

## Operators

| Operator | Operands | Result |
| --- | --- | --- |
| `+ - * /` | two `int` or two `float` of the same shape | same type, element-wise |
| `%` | two `int` of the same shape | `int`, element-wise |
| `< > <= >=` | two `int` or two `float` of the same shape | `bool`, element-wise |
| `== !=` | two `int` or two `float` of the same shape | `bool`, element-wise |
| `&& \|\|` | two `bool` of the same shape | `bool`, element-wise |
| `!` | one `bool` | `bool`, element-wise |
| unary `-` | one `int` or one `float` | same type, element-wise |

Both operands of a binary operator must have the same type: `1 + 2.0` is a type error. Division and modulo by zero stop the simulation.

`==` and `!=` on `bool` values, and unary `-` on a `bool` value, pass the type checker, but crash the simulation (unbounded recursion in the runtime). Do not use them: write `a && b || !a && !b` with parentheses, or compare `int` values.

There is no `^` (exclusive or) operator in the language.

### Precedence

From the tightest to the loosest binding:

1. literals, variables, function calls, parenthesized expressions, casts;
2. `!`, which only applies to the item that directly follows it: `!a && b` is `(!a) && b`;
3. `*`, `/`, `%`;
4. unary `-`;
5. binary `+` and `-`;
6. `<`, `>`, `<=`, `>=`, `==`, `!=`, `&&` and `||`, all at the **same** level.

Because comparisons and logical operators share one level, `a < 3 && b > 1` is read as `a < (3 && (b > 1))` and is rejected. Put each comparison between parentheses: `(a < 3) && (b > 1)`.

Unary `-` can start an operand of `+` or `-`, but not of `*`, `/` or `%`: `a - -2` is valid, `a * -2` is a syntax error; write `a * (-2)`.

### Associativity

The grammar groups operators of the same level from the right: `10 - 3 - 2` is parsed as `10 - (3 - 2)`.

- In functional blocks and collective operations, the generated C++ code is evaluated with the usual left-to-right grouping: `10 - 3 - 2` gives `5`.
- In the system section, expressions are evaluated on the parse tree: `10 - 3 - 2` gives `9`. The same holds for `/`.

Use parentheses whenever an expression chains `-` or `/`.

## Casts

```
(int) expr
(float) expr
```

A cast converts an `int` to a `float` or a `float` to an `int` (truncation toward zero). Casting to `bool`, or casting a `bool`, is an error.

A cast applies to the item that directly follows it: `(float) a + 1.0` is `((float) a) + 1.0`. Use parentheses to convert a larger expression: `(float) (a + 1)`.

## Variables and indexing

- `x` refers to a variable or a parameter of the current block.
- `x[i]`, `x[i][j]`: indexing; each index is an `int` expression. Indices start at `0`; an index out of bounds stops the simulation.
- `ctx.x`: a contextual of the node the block runs on (see [Nodes](nodes.md)). It cannot be used in an `init` section.
- Partial indexing returns a sub-array: with `float [2][3] m`, `m[1]` is a `float [3]`.

In collective operations, two more forms exist: `input`, and `channel.acc` to read the accumulator variable `acc` received through `channel` (see [Collective operations](collectives.md)).

## Built-in functions

| Function | Signature | Notes |
| --- | --- | --- |
| `ones`, `zeros`, `range` | `(int d1, ..., int dn) -> int [d1]...[dn]` | Each dimension is an `int` scalar. Filled with `1`, `0`, or `0, 1, 2, ...` in row-major order. In a `for` loop, only one dimension is accepted. |
| `min`, `max` | `(T a, T b) -> T`, `T` is `int` or `float` | Element-wise; `a` and `b` must have the same shape. Translated to `imin`/`fmin`, `imax`/`fmax`. |
| `sqrt` | `(int x) -> int`, `(float x) -> float` | Scalar only. The `int` version (`isqrt`) truncates. |
| `sin`, `cos`, `tan`, `asin`, `acos`, `atan` | `(float x) -> float` | Scalar only. Angles in radians. |
| `exp`, `log` | `(float x) -> float` | Scalar only. `log` is the natural logarithm. |
| `random` | `() -> float` | Uniform in [0, 1]. Translated to `randin01`. |
| `isFresh` | `(any x) -> bool` | `true` if `x` received a value during the current tick. Its result is never stopped. Translated to `is_fresh`. |

The runtime names (`imin`, `imax`, `fmin`, `fmax`, `isqrt`, `fsqrt`, `randin01`, `is_fresh`) are also accepted in Chips code. Any other function name is an error (`unknown function`).

"Scalar only" is checked at runtime: passing an array stops the simulation with `<name> only accepts singletons`.

The functions can be used in `init`, `then`, outputs, parameter default values and collective operations. In the system section, only `range`, `zeros` and `ones` are evaluated by the compiler; they are meant to be used as the iterable of a `for` loop.
