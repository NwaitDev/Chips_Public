# 3. Arrays and shapes

Dataflows have one of three primitive types:

- **int** for integers,
- **float** for floating-point values,
- **bool** for `true` and `false`.

A dataflow of type `<T>` called `myDataflow` is declared by writing `<T> myDataflow`.

The square brackets operator **[]** declares static arrays. An array of 10 values of type `<T>` called `tenValues` is declared by writing `<T>[10] tenValues`.
The *n*-th element is accessed with `tenValues[n]`, where *n* must be in [0, 10): arrays are 0-indexed. Multi-dimensional arrays are declared by chaining sizes, as in `<T>[3][4] grid`.

When declaring an array in Chips, its values are, by default:
- [0,0, ... ,0,0] if it is an *int* array
- [0.,0., ... ,0.,0.] if it is a *float* array
- [false, false, ... , false, false] if it is a *bool* array

## Shapes

The shape of a scalar is `{1}`. When assigning data to variables, both sides of the assignment must have the same shape.
In the context of a functional block output, the output takes the shape of its expression. Arrays can be assigned slice by slice as shown in the `SliceAssignment` functional block example below.

## Loops

Chips doesn't define conditional loops (`while` loops) in order to always be able to bound the size or the execution time of a model. However, that doesn't mean we cannot iterate over arrays! To do so, Chips provides the `for <iterator> in <array>` statement. The iterator has the shape of the elements contained in the array. So, if the array is `[[1,2],[4,5],[7,8]]`, then the iterator successive values will be `[1,2]`, `[4,5]` and `[7,8]`.

## Building arrays

To make it easier to build arrays, Chips provides the functions `ones(int)`, `zeros(int)` and `range(int)`. They all output 1D arrays of *integers* of the size passed as parameter.

```c
logical Counter()
init {
    int c = 0;
} then {
    c = c+1;
} -> out(c)

logical Integer32ToBoolArray(int number)
init{}
then{
    bool[32] arr;
    int temp = number;
    for i in range(32) {
        arr[i] = 1 == (temp%2);
        temp = temp / 2;
    }
}->array(arr)

logical ThreeRandomIntegers()
init{}
then{
    int[3] rv;
    for i in range(3){
        rv[i] = (int)(randin01()*100.);
    }
}->out(rv)

logical SliceAssignment(int[3] three_values)
init{
    int[4][3] twelveSpots;
    int rank = 0;
} then {
    twelveSpots[rank] = three_values;
    rank = (rank+1)%4;
}->wholearray(twelveSpots)

logical Printer32(bool[32] data)
init {} 
then { probe(data); }

logical Printer4x3(int[4][3] data)
init {} 
then { probe(data); }

system {
    Counter counter;
    Integer32ToBoolArray converter;
    Printer32 printer;

    converter.number(counter.out);
    printer.data(converter.array);

    ThreeRandomIntegers tri;
    SliceAssignment slassig;
    Printer4x3 printer2;

    slassig.three_values(tri.out);
    printer2.data(slassig.wholearray);
}
```

## Unspecified Behavior

For the moment, Chips doesn't formally specify any operation on arrays apart from the assignment operation. For insurances on the behavior on the models, only use `+`,`-`,`*`,`/`,`/`,`==`,`!=`, etc, on scalar values instead of arrays.

See also: [Types and shapes](../reference/types.md), [Expressions](../reference/expressions.md).
