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
- `probe(expr);` becomes `chips_probe(chips_instance, chips_ticks, chips_resets, "<function>_l<line>c<col>", "file:line:col", "<expr text>", value)`, which appends `tick,value` to `<probe dir>/<function>_l<line>c<col>_<instance>.csv`. When `chips_resets` is greater than `0`, the instance name becomes `<instance>_reset<chips_resets>`, in the file name and in `index.csv`. Probes are only allowed in the `init` and `then` sections of a function.
- `reset();` becomes `reset = true;`, where `reset` is the last parameter of every `then_<name>` function (`bool &reset`, see below). `translateReset` checks that the statement is inside a `then` section.

## Generated function interface

TODO: the contract between the generated C++ and the BIP atoms produced by the ATL rules:

- Function names: `init_<name>`, `then_<name>`, `defaults_<name>`, `<collective>`, `<collective>_root`.
- Parameter suffixes: `_in` (parameters), `_inner` (inner state), `_ctx` (contextuals), `_out` (outputs), `_acc` / `_up` (collective accumulators).
- Parameter order: parameters are sorted by name (`joinSortedByName`); the ATL rules must use the same order.
- Extra parameters `chips_instance`, `chips_ticks` and `chips_resets`, added when a function contains `probe` or `fromfile`. `chips_resets` is the number of times the instance has been reset.
- Extra parameter `bool &reset`, always the last parameter of `then_<name>` (not of `init_<name>`). The BIP core passes its `reset_flag` variable to it.
- Accumulator structs (`Aggr<Fields>_t`) for collective operations.

## Runtime header

TODO: what `cppHeaderAutoInclude.hpp` provides:

- `chips<T>` (`chips_int`, `chips_float`, `chips_bool`): shape, flat data, age, `stopFlag`, slicing.
- `chips_any` and when the generator falls back to it.
- `chips_diag`: source positions and error context (`chips_diag::at`, `function_scope`).
- Built-in functions (`ones`, `zeros`, `range`, `imin`, `fsqrt`, ...).
- Probe runtime and `fromfile` runtime.

## `fromfile`

TODO: how `fromfile` is translated:

- Relative paths are resolved at compile time from the `.chips` file containing the statement (`fromFilePath`).
- At the start of each `init_*` / `then_*` call, one line is read per distinct (file, mode) of the section (`translateFromFileReads`), and every `fromfile` of the section uses it.
- One reading state per instance and section (`chips_fromfile_stream`), protected by a mutex only during lookup.
- The `ONCE`, `LOOP` and `TIMED` behaviours in `chips_fromfile_next_line`.
- Parsing a line into a `chips<T>` (`chips_fromfile_value`, nested quoted arrays).
- `src/CodeGenListener.cpp` has one `translate*` function per construct (loops, ifs, assignments, contextual assignments, expressions). A statement with no translation stops the generation with `unsupported statement in definition '<D>'` (`in collective definition` for collective operations).
- `probe <expr>` becomes `chips_probe(instance, ticks, "<function>_l<line>c<col>", "file:line:col", "<expr text>", value)`, which appends `tick,value` to `<probe dir>/<function>_l<line>c<col>_<instance>.csv`. Probes are only allowed in the `init` and `then` sections of a function.
