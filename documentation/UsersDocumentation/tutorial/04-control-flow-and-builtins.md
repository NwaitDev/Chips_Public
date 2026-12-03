# 4. Control flow and built-ins

## Conditions

Chips procedural syntax includes the `if` and `if`/`else` control flow statement in the form of 
```c
if (<boolean expression>){
    // procedural statements evaluated if <boolean expression> == true
}
// or
if (<boolean expression>) {
    // procedural statements evaluated if <boolean expression> == true
} else {
    // procedural statements evaluated otherwise
}
```
## Loops

Chips doesn't define conditional loops (`while` loops) in order to always be able to bound the size or the execution time of a model. However, that doesn't mean we cannot iterate over arrays! To do so, Chips provides the `for <iterator> in <array>` statement. The iterator has the shape of the elements contained in the array. So, if the array is `[[1,2],[4,5],[7,8]]`, then the iterator successive values will be `[1,2]`, `[4,5]` and `[7,8]`.

```c
for <iterator_id> in <array expression> {
    // procedural statements evaluated each with <iterator id>
    // referencing to a different value in the <array expression>
}
```
The iterator does NOT point to the values in the array expression. These values are COPIED into the iterator for each iteration. 


## Casts

Chips prohibits the use of integers intead of floating point values, and vice-versa. You must explicitly cast integers to floats if you need to compute them together. `(float) <int_expression>` is a correcly typed float expression, `(int) <float_expression>` is a correctly typed int expression.

## Built-in functions
Within `init` and `then` sections, and in the outputs of collective operator definitions (`target`, `default` and channeled outputs), some functions (in the sense of functions in most programming languages, not functional blocks) are available.
The types of the arguments are checked at compile time. The shape requirements (scalar arguments, matching shapes) are only checked at runtime.
They are:

| Chips function | Runtime function | Arguments | Returns | Notes |
| --- | --- | --- | --- | --- |
| `min(a, b)` | `imin` / `fmin` | two `int` or two `float` of the same shape | same type as the arguments | Element-wise minimum |
| `max(a, b)` | `imax` / `fmax` | two `int` or two `float` of the same shape | same type as the arguments | Element-wise maximum |
| `sqrt(x)` | `isqrt` / `fsqrt` | one `int` or one `float` scalar | same type as the argument | `isqrt` truncates the result |
| `sin(x)` | `sin` | one `float` scalar | `float` | Parameter in radians |
| `cos(x)` | `cos` | one `float` scalar | `float` | Parameter in radians |
| `tan(x)` | `tan` | one `float` scalar | `float` | Parameter in radians |
| `asin(x)` | `asin` | one `float` scalar | `float` | Result in radians |
| `acos(x)` | `acos` | one `float` scalar | `float` | Result in radians |
| `atan(x)` | `atan` | one `float` scalar | `float` | Result in radians |
| `exp(x)` | `exp` | one `float` scalar | `float` | |
| `log(x)` | `log` | one `float` scalar | `float` | Natural logarithm |
| `ones(d1, ..., dn)` | `ones` | one or more `int` scalars (dimensions) | `int` array of shape `{d1, ..., dn}` | Filled with `1` |
| `zeros(d1, ..., dn)` | `zeros` | one or more `int` scalars (dimensions) | `int` array of shape `{d1, ..., dn}` | Filled with `0` |
| `range(d1, ..., dn)` | `range` | one or more `int` scalars (dimensions) | `int` array of shape `{d1, ..., dn}` | Filled with `0, 1, ...` in row-major order |
| `random()` | `randin01` | none | `float` scalar | Uniform in [0, 1] |
| `isFresh(x)` | `is_fresh` | any variable | `bool` scalar | `true` if `x` was assigned since the last clock cycle of the component |

The runtime names (e.g. `fsqrt`, `randin01`, `is_fresh`) are also accepted directly in Chips code.

In the `system` section, only `range`, `zeros` and `ones` can be used, and only as the iterable of a `foreach` loop (`foreach i in range(n) { ... }`). There they take exactly one `int` argument. (Could be modified in future versions of the compiler)

See also: [Statements](../reference/statements.md), [Expressions](../reference/expressions.md).
