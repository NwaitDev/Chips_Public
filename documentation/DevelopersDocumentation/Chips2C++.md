# Chips to C++ generator (Chips2Cpp)

Chips2Cpp writes `bip_importable.hpp/.cpp`: the C++ bodies of the components' functions, which bipc links into the generated system.

| Argument | Meaning | Default |
| --- | --- | --- |
| `input` | Chips file (the merged file when `--include` is used) | — |
| `-o` / `-oh` | Generated source / header | `bip_importable.cpp` / same name `.hpp` |
| `--max-ticks` | THEN cycles after which each core component stops | 1000 |
| `--probe-dir` | Folder where `probe` statements write one CSV per statement and instance | `<input>.probes` |
| `--source-map` | `<first line>\t<path>` per merged file, for error and probe locations | — |

- `src/main.cpp` parses the file, walks it with `CodeGenListener`, and prepends the runtime header (`cppHeaderAutoInclude.hpp`) to the generated header.
- `src/CodeGenListener.cpp` has one `translate*` function per construct (loops, ifs, assignments, contextual assignments, expressions). A statement with no translation is copied verbatim and reported as `unhandled:`.
- Loops: `for x in array` becomes `for (auto x : chips_iterable(array))`, where `chips_iterable` turns an indexed array (a `slice_proxy`) into a `chips<T>`, so that `x` is always a `chips<T>`. `for i in range(n)` (or `zeros`, `ones`) stores the generated array in a temporary and iterates over its values, as the ATL transformation does in the system section.
- `probe(expr);` becomes `chips_probe(instance, ticks, "<function>_l<line>c<col>", "file:line:col", "<expr text>", value)`, which appends `tick,value` to `<probe dir>/<function>_l<line>c<col>_<instance>.csv`. Probes are only allowed in the `init` and `then` sections of a function.

## Generated function interface

TODO: the contract between the generated C++ and the BIP atoms produced by the ATL rules:

- Name escaping (`CppNames.h`): every `_` of a Chips name is doubled, so the names of the user only contain even runs of underscores, while the generator only adds single underscores. Names emitted without suffix (local and loop variables, accumulator fields) also get a trailing `_` when the escaped name is a C++ keyword or a runtime name (`cppName`). The ATL transformation escapes the function names it calls the same way (`protect()`).
- Function names: `init_<name>`, `then_<name>`, `defaults_<name>`, `<collective>`, `<collective>_root`, where `<name>` and `<collective>` are escaped.
- Parameter suffixes: `_in` (parameters), `_inner` (inner state), `_ctx` (contextuals), `_out` (outputs), `_acc` / `_up` (collective accumulators), added to the escaped name; contextuals read by a collective operation are named `ctx_<name>`.
- Parameter order: parameters are sorted by name (`joinSortedByName`); the ATL rules must use the same order.
- Extra parameters `chips_instance` and `chips_ticks`, added when a function contains `probe` or `fromfile`.
- Accumulator structs (`Aggr<Fields>_t`) for collective operations.

## Runtime header

TODO: what `cppHeaderAutoInclude.hpp` provides:

- `chips<T>` (`chips_int`, `chips_float`, `chips_bool`): shape, flat data, age, `stopFlag`, slicing.
- `chips_any` and when the generator falls back to it.
- `chips_diag`: source positions and error context (`chips_diag::at`, `function_scope`).
- Built-in functions (`ones`, `zeros`, `range`, `imin`, `fsqrt`, ...).
- Probe runtime and `fromfile` runtime.

## `fromfile`

`fromfile` is a simulation and test feature: code generated for a real target must never contain it (see [Walkthrough](Walkthrough.md#simulation-only-statements)).

TODO: how `fromfile` is translated:

- Relative paths are resolved at compile time from the `.chips` file containing the statement (`fromFilePath`).
- At the start of each `init_*` / `then_*` call, one line is read per distinct (file, mode) of the section (`translateFromFileReads`), and every `fromfile` of the section uses it.
- One reading state per instance and section (`chips_fromfile_stream`), protected by a mutex only during lookup.
- The `ONCE`, `LOOP` and `TIMED` behaviours in `chips_fromfile_next_line`.
- Parsing a line into a `chips<T>` (`chips_fromfile_value`, nested quoted arrays).
- `src/CodeGenListener.cpp` has one `translate*` function per construct (loops, ifs, assignments, contextual assignments, expressions). A statement with no translation stops the generation with `unsupported statement in definition '<D>'` (`in collective definition` for collective operations).
- `probe <expr>` becomes `chips_probe(instance, ticks, "<function>_l<line>c<col>", "file:line:col", "<expr text>", value)`, which appends `tick,value` to `<probe dir>/<function>_l<line>c<col>_<instance>.csv`. Probes are only allowed in the `init` and `then` sections of a function.
