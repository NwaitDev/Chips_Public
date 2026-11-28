# 3. Arrays and shapes

Dataflows have one of three primitive types:

- **int** for integers,
- **float** for floating-point values,
- **bool** for `true` and `false`.

A dataflow of type `<T>` called `myDataflow` is declared by writing `<T> myDataflow`.

The square brackets operator **[]** declares static arrays. An array of 10 values of type `<T>` called `tenValues` is declared by writing `<T>[10] tenValues`.
The *n*-th element is accessed with `tenValues[n]`, where *n* must be in [0, 10): arrays are 0-indexed. Multi-dimensional arrays are declared by chaining sizes, as in `<T>[3][4] grid`.

An array is a single dataflow: the whole array is fresh or stale at once, and receives `stop` as a whole.

TODO: example showing that an array is updated as one dataflow.

## Shapes

TODO: the shape of a scalar is `{1}`; both sides of an assignment must have the same shape; an output takes the shape of its expression. Example of a shape mismatch error.

## Building arrays

TODO: `ones`, `zeros`, `range`, with examples.

See also: [Types and shapes](../reference/types.md), [Expressions](../reference/expressions.md).
