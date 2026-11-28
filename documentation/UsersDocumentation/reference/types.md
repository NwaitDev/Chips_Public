# Types and shapes

## Primitive types

Dataflow types are the usual primitive types found in most programming languages:

- **int** for integers,
- **float** for floating-point values,
- **bool** for `true` and `false`.

These types are the input and output types of every component in a Chips model. They are manipulated with classical imperative operators inside functional block definitions, which are the only place where dataflows can be operated on.

## Arrays

### Syntax

```
<T>[d1][d2]...[dn] id
```

### Semantics

An array of 10 values of type `<T>` called `tenValues` is declared by writing `<T>[10] tenValues`. Its *n*-th element is `tenValues[n]`, with *n* in [0, 10): arrays are 0-indexed.

An array is a single dataflow: freshness and `stop` apply to the whole array.

TODO: whether dimensions must be constant expressions.

## Shapes

TODO:
- The shape of a scalar is `{1}`.
- Both sides of an assignment must have the same shape.
- An output takes the shape of its expression.
- Indexing with fewer indices than dimensions returns a sub-array.

## Errors

TODO: shape mismatch error message and example.
