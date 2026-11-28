# Statements

## Declarations

TODO: syntax `<T>[dims] id (= expr)?;`, scope (inner state in `init`, local in `then`).

## Assignments

TODO: `x = expr;`, `x[i] = expr;` (slice assignment), `ctx.x = expr;`, shape rules.

## Conditions

TODO: `if (cond) { ... }` and `if (cond) { ... } else { ... }`; type of the condition.

## Loops

TODO: `for x in array { ... }` and `for i in generator(args) { ... }`; what the loop variable holds in each form.

## `probe`

TODO:
- Syntax: `probe(expr);`
- Only allowed in `init` and `then` sections.
- CSV columns: `instance,ticks,location,expression,value`.
- Where the probe file is written.

## `fromfile`

TODO:
- Syntax: `id[suffixes] = fromfile("path", "MODE")[suffixes];`
- Only allowed in `init` and `then` sections.
- Relative paths are resolved from the `.chips` file containing the statement.
- One line is read per call of the enclosing section; every `fromfile` on the same file and mode in that section shares the line.
- A line is a one-dimensional array; quoted values such as `"[1,2]"` add dimensions.
- `ONCE`: next line each call; error at end of file.
- `LOOP`: next line each call; restarts from the first line after the last.
- `TIMED`: first column is the tick; a line is used when its tick equals the current tick; the previous value is kept otherwise; error before the first tick and on a missed tick; the last value is kept after the end of the file.
- Runtime errors and their messages.
