# Types and shapes

## Primitive types

Dataflow types are the usual primitive types found in most programming languages:

- **int** for integers,
- **float** for floating-point values (double precision at runtime),
- **bool** for `true` and `false`.

These types are the input and output types of every component in a Chips model. They are manipulated with classical imperative operators inside functional block definitions, which are the only place where dataflows can be operated on.

There is no implicit conversion between them. `int` and `float` can be converted with a cast (see [Expressions](expressions.md)); nothing converts to or from `bool`.

## Arrays

### Syntax

```
<T>[d1][d2]...[dn] id
```

The dimensions are written between the type and the name: `int [3] v;`, `float [2][4] m;`. The same syntax is used for parameters (`logical f(int [3] v)`), contextuals (`ctx float [2] pos;`), collective accumulators and arrays of instances in the system section (`Cell [5] cells;`).

### Semantics

An array of 10 values of type `<T>` called `tenValues` is declared by writing `<T>[10] tenValues`. Its *n*-th element is `tenValues[n]`, with *n* in [0, 10): arrays are 0-indexed.

An array is a single dataflow: freshness and `stop` apply to the whole array.

A declared array is filled with `0`, `0.0` or `false` until it is assigned.

### Dimensions

Dimensions must be computable at compile time:

- In functional blocks, a dimension must be an `int` expression made of literals, of variables that have a value known at compile time (without indexing), and of `+`, `-`, `*`, `/` and `%`. Otherwise, the transformation to BIP prints `a dimension of <name> cannot be computed statically, 1 is used instead`, while the generated C++ still uses the expression: the two disagree, so do not rely on it. (TO FIX SOMEDAY)
- For contextuals, dimensions must be constant expressions: referring to a variable results in a compile-time error. (TO FIX SOMEDAY)
- In the system section, dimensions can use the system variables declared before them.

## Shapes

The shape of a value is the list of its dimensions.

- The shape of a scalar is `{1}`. A variable declared without dimensions is a scalar, whatever value it is later assigned.
- Both sides of an assignment must have the same shape. Assigning an array to a scalar variable, or an array of another shape, is a runtime error. Only assignments to part of an array (`x[i] = ...`) compare the size of the part with the size of the value.
- Element-wise operators (`+`, `-`, `*`, `/`, `%`, comparisons, `&&`, `||`) and `min` / `max` require operands of the same shape. Scalars are not broadcast: `v + 1` with `v` an `int [3]` is a runtime error; use `v + ones(3)`, or write a loop instead.
- An output takes the shape of its expression at each tick.
- A parameter declared with dimensions keeps them: the values it receives must have that shape.
- Indexing with fewer indices than dimensions returns a sub-array: with `int [2][3] m`, `m[1]` has shape `{3}` and `m[1][2]` has shape `{1}`.
- Shapes are only checked when the model runs. The compiler checks types, not shapes.

## Errors

A shape error stops the simulation with a message such as:

```
operator+ : shape mismatch between lhs {3} and rhs {1}
    at model.chips:12:5: total = v + 1;
```

The message names the operation (`operator+`, `chips::operator=`, `imin`, ...), the two shapes, and the location and text of the statement being executed. See [Diagnostics](diagnostics.md) for the other runtime errors.
