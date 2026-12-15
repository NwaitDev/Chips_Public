# Statements

## Declarations

```
<T>[d1]...[dn] id;
<T>[d1]...[dn] id = expr;
```

A variable without initializer is filled with `0`, `0.0` or `false`. The initializer must have the declared type.

Scope:

- A variable declared directly in an `init` section is part of the **inner state** of the block: it keeps its value from one tick to the next and can be used in the `then` section and in the outputs.
- A variable declared directly in a `then` section exists for one tick only.
- A variable declared in the body of a loop or an `if` only exists in that body.
- `init` and `then` share their names: declaring in `then` a variable with the name of an `init` variable is an error (`duplicate variable`).
- A variable cannot have the name of a parameter of its block (`variable '<x>' has the name of a parameter of '<block>'`, see [Functional blocks](functions.md)).

## Assignments

```
x = expr;
x[i]...[j] = expr;
ctx.x = expr;
ctx.x[i] = expr;
```

- The value must have the type of the variable.
- `x = expr;` requires `expr` to have the shape of `x`.
- `x[i] = expr;` replaces part of an array: `expr` must have the size of that part (`x[i]` of an `int [2][3]` takes an `int [3]`).
- `ctx.x = expr;` writes a contextual of the node the block runs on. It is not allowed in `init` sections, nor in collective operations.
- Parameters can be assigned. The new value is only visible until the block receives its next input on that parameter (see [Execution model](execution-model.md)).

## Conditions

```
if (cond) { ... }
if (cond) { ... } else { ... }
```

The condition must be a `bool`. There is no `else if`: if you need to write one, nest an `if` inside the `else` block.

With a `bool` array as condition, the body runs if all its elements are `true`. A stopped condition counts as `false` (stop values can only be found in collective operation definitions).

## Loops

```
for x in array { ... }
for i in generator(n) { ... }
```

- `for x in array`: `x` takes, in order, each element of the first dimension of `array`. With an `int [3] v`, `x` is each `int` of `v`; with an `int [2][3] m`, `x` is each `int [3]` row of `m`. `array` can be indexed: `for x in m[1]`.
- `for i in generator(n)`, with `generator` being `range`, `zeros` or `ones`: exactly one `int` argument is accepted.
  - `i` takes the values of the generated array: `for i in ones(3)` gives `1, 1, 1`.
- The loop variable only exists in the loop body.
- There is no `while` loop and no `break`.

## `probe`

```
probe(expr);
```

- Only allowed in `init` and `then` sections of functional blocks (not in `with` sections, collective operations or the system section).
- Each execution writes one line to a CSV file: the tick number, followed by the value. A scalar takes one column; an array takes one column per element of its first dimension; elements with more dimensions are written as quoted nested arrays (`"[1,2]"`).
- Floats are written with a decimal point, booleans as `true` / `false`.
- There is one file per `probe` statement and per instance, named `<block>_l<line>c<column>_<instance>.csv`. An `index.csv` file lists the files, with columns `file,instance,location,expression`.
- The files are written in the folder `<output folder>/<model>.probes`, where `<output folder>` is the folder given with `chipsc -o` (`CHIPS_GENERATED` by default). The files of the previous run are deleted.
- After a run, `chipsc` gathers all the probes into `<output folder>/<model>.table.csv`, with one row per tick and one column per probe and instance. `--plot` also draws them in `probes.pdf`.
- Probes in an `init` section are written with tick `0`; the probe statements of the first `then` section will report data for tick `1` if the `init` section contained a probe statement, otherwise, it will write for tick `0`.
- After a block has been reset (see [`reset`](#reset)), its probes write to new files: the instance name gets the suffix `_reset<n>`, where `<n>` is the number of resets so far. For example, the probes of instance `c1` go to `..._c1.csv` until its first reset, then to `..._c1_reset1.csv`, then to `..._c1_reset2.csv`. `index.csv` and `<model>.table.csv` use the suffixed name too, so each run of the block has its own columns.

## `fromfile`

```
id[suffixes] = fromfile("path", "MODE")[suffixes];
```

- Only allowed in `init` and `then` sections of functional blocks.
- `id` must be a variable or a parameter of the block; the value read must match its type and shape.
- Relative paths are resolved from the `.chips` file containing the statement.
- One line is read per execution of the enclosing section. All the reads of a section are done at its start, even those inside an `if` branch that is not taken. Every `fromfile` of the section on the same file with the same mode gets the same line. Each instance reads the file independently.
- A line is read as a one-dimensional array; a single value has shape `{1}`. Quoted values such as `"[1,2]"` add dimensions; all the values of a line must then have the same shape.
- Values follow the literal syntax: `int` values like `-3`, `float` values with a dot like `2.0` or `.5` (`2` is rejected for a `float`), `bool` values `true` or `false`.
- `ONCE`: reads the next line at each execution; reading past the last line is an error.
- `LOOP`: like `ONCE`, but starts over from the first line after the last one.
- `TIMED`: the first column of each line is a tick number, the rest is the value. A line is used at its tick, and its value is kept until the tick of the next line; after the last line, the last value is kept. Tick numbers must increase. The first line must be for the tick of the first read (`0` in `init`, `1` for the first `then`). (TO VERIFY)

Errors:

| Message | Cause |
| --- | --- |
| `unknown fromfile mode "<m>", expected "ONCE", "LOOP" or "TIMED"` | Invalid mode (compile time). |
| `'<id>' is not a variable known by '<block>'` | The assigned name is not a variable or parameter (compile time). |
| `chips_fromfile: <loc>: cannot open '<path>'` | The file does not exist or cannot be read. |
| `chips_fromfile: <loc>: no more lines to read in '<path>'` | `ONCE` read past the last line. |
| `chips_fromfile: <loc>: no line to read in '<path>'` | Empty file. |
| `chips_fromfile: <loc>: value '<v>' read from '<path>' is not a valid <type> literal` | A value does not match the type of the variable. |
| `chips_fromfile: <loc>: values of inconsistent shapes {..} and {..} in '<path>'` | The quoted arrays of a line have different shapes. |
| `chips_fromfile: <loc>: malformed array '<v>'` / `unbalanced brackets in '<v>'` | A quoted array is badly written. |
| `chips_fromfile: unterminated quoted field in '<line>'` | A quote is not closed. |
| `chips_fromfile: <loc>: tick <t> was missed (current tick is <n>)` | `TIMED`: a line's tick has already passed when it is read. |
| `chips_fromfile: <loc>: no value before tick <t> (current tick is <n>)` | `TIMED`: the first line is for a later tick than the first read. |
| `chips_fromfile: <loc>: line '<line>' has no value after its tick column` | `TIMED`: a line only has a tick. |

## `reset`

```
reset();
```

- Only allowed in the `then` section of a functional block, including inside its `if` and `for` bodies. Anywhere else it is a compile-time error.
- It takes no argument.
- It does not interrupt the `then` section: the following statements still run, and calling `reset()` several times in a tick has the same effect as calling it once.
- The tick ends normally: the contextuals are written back and the outputs are sent. Then, instead of starting a new tick, the block is reset, and the values still waiting in its input and output buffers are discarded.
- The block then starts over as at the beginning of the model (see [Execution model](execution-model.md#reset)): its tick goes back to `0`, its parameters take their default values, and its `init` section runs again.
- Contextuals are not reset: they belong to the node, not to the block.
