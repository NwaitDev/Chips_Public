# 5. Handling data in a simulation context

`probe` and `fromfile` are debugging statements: they only make sense when simulating components behaviours.
Both can only be used in the `init` and `then` sections of a function.

## Observing with `probe`

`probe(expr);` records the value of `expr` each time the statement is executed.

```chips
logical counter() init {
    int i = 0;
    float f = 0.5;
    int [3] a;
} then {
    i = i + 1;
    f = f * 3.0;
    a[0] = i;
    a[1] = i + 1;
    probe(i);
    probe(f);
    probe(a);
}

system {
    counter c1;
}
```

Each `probe` statement writes one CSV file per component instance, named `<definition>_l<line>c<column>_<instance>.csv`. For example, the first probe above writes `counter_l10c5_c1.csv`. After an instance has been reset with `reset();`, its probes write to new files, named with `<instance>_reset<n>` (`counter_l10c5_c1_reset1.csv`, ...).
These files go into the folder `<input file without extension>.probes` when the system runs. The files written by the previous run are deleted.

Each line starts with the tick number, followed by the value:

```csv
1,1
2,2
3,3
```

Floats are always written with a decimal point (`1.5`, `1000.0`). Booleans are written `true` or `false`.
A one-dimensional array takes one column per element (`probe(a)` above):

```csv
1,1,2,0
2,2,3,0
```

An array with more dimensions takes one column per element of its first dimension, written as a quoted nested array. For an `int [2][2] m`:

```csv
1,"[0,0]","[1,0]"
2,"[0,0]","[2,0]"
```

The folder also contains an `index.csv` file. It gives, for each probe file, the instance, the location in the source and the probed expression:

```csv
file,instance,location,expression
counter_l10c5_c1.csv,c1,counter.chips:10:5,i
```

## Reading values with `fromfile`

`x = fromfile("file.csv", "MODE");` assigns to `x` a value read from a CSV file. The CSV file relative path must be specified (relatively to the `.chips` file).

```chips
logical reader() init {
    int x = -1;
} then {
    x = fromfile("data.csv", "ONCE");
    probe(x);
}
```

With `data.csv`:

```csv
4
8
15
```

`x` takes the value `4` at tick 1, `8` at tick 2 and `15` at tick 3.

The values must match the type of the assigned variable: `int` values like `-3`, `float` values with a decimal point like `2.0` or `.5` (`2` is rejected for a `float`), `bool` values `true` or `false`.
Each instance reads the file independently from the others.
All the `fromfile` reads of a section are done at the start of that section, even the ones inside an `if` branch that is not taken. Two `fromfile` statements of a section that use the same file and the same mode get the same line.

## Reading modes

### `ONCE`

Each execution reads the next line. Reading past the last line stops the simulation with an error.

```chips
x = fromfile("once.csv", "ONCE");
```

```csv
1
2
3
```

`x` takes the values `1`, `2` and `3` at ticks 1 to 3, then the simulation fails at tick 4.

### `LOOP`

Like `ONCE`, but the file starts over from its first line after the last one.

```chips
x = fromfile("loop.csv", "LOOP");
```

```csv
1
2
3
```

`x` takes the values `1, 2, 3, 1, 2, 3, ...`.

### `TIMED`

The first column of each line is a tick number, and the rest of the line is the value. A line is used at its tick, and the value is kept until the tick of the next line. After the last line, the last value is kept.

```chips
x = fromfile("timed.csv", "TIMED");
```

```csv
1,10
3,30
7,70
```

`x` takes the value `10` at ticks 1 and 2, `30` from tick 3 to tick 6, and `70` from tick 7 on.
Tick numbers must be in increasing order. The first line must be for the tick of the first read (the first `then` section runs at tick 1). If a line's tick has already passed when it is read, the simulation stops with an error.
A probe file has this format, so `fromfile` with the `TIMED` mode can read it back.

## Reading arrays

A line with several values is read as a one-dimensional array:

```chips
logical arrayreader() init {
    int [3] a;
} then {
    a = fromfile("array.csv", "ONCE");
}
```

```csv
0,3,2
3,4,2
```

`a` takes the value `{0, 3, 2}`, then `{3, 4, 2}`.

To read an array with more dimensions, write each element of the first dimension as a quoted nested array. All elements must have the same shape:

```chips
int [2][2] m;
...
m = fromfile("matrix.csv", "LOOP");
```

```csv
"[1,2]","[3,4]"
"[5,6]","[7,8]"
```

The result of `fromfile` can be indexed to keep only part of the line:

```chips
x = fromfile("array.csv", "ONCE")[1];
```

With `array.csv` above, `x` takes the value `3`, then `4`.

See also: [Statements: probe and fromfile](../reference/statements.md).
