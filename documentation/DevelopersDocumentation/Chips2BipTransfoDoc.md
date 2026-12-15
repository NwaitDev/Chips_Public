# Chips to BIP transformations

Chips to BIP transformations are developed with ATL (ATL Transformation Language), based on the metamodels of Chips and BIP.

`chips2bip.atl` maps the Chips model onto a BIP model whose root compound is named `SYSTEM_COMPOUND`.

- Run the transformation using the command ```emftvm.sh <chips1.1.ecore> <BIP.ecore> <in.chips.xmi> <chips2bip.atl> <out.bip.xmi>```.
  
- Arrays of instances are flattened by helpers such as `range` (all index tuples of a shape) and `linearize` (a tuple to a flat index). Their commented-out self-tests sit at the top of the file.
  
- `bipc --xmi <out.bip.xmi> -d SYSTEM_COMPOUND --genbip-output-dir <folder>` writes the `.bip` file. `chipsc` then strips the `@0` suffixes bipc adds to identifiers.
  
- The two metamodels are the contract between the stages. A change in `chips1.1.ecore` must be matched in `ChipsToXmiWriter` and in the ATL rules that read it.

- All the tools required to use ATL independently from Eclipse are provided within the folder ```ChipsCompiler/FullCompileChain/ChipsModel2BipModel```. Take a look at the makefile inside that folder to have an example on how to run the transformations on models.
  
- The Chips metamodel was designed during this project. If the Chips language is to evolve to the point the metamodel has to be modified, it is recommended to modify the metamodel using the Eclipse Toolchain because it provides (how fortunate) a robust interface to handle EMF related file formats (```.ecore``` and ```.xmi```).
  
- The BIP metamodel comes from the [GitLab repository of the Verimag Laboratory](https://gricad-gitlab.univ-grenoble-alpes.fr/verimag/bip).

## Pruning the BIP model

`chips2bip.atl` builds the atom, compound and buffer types of every function definition, the connector types of every collective definition, and every port type, data type and function prototype they need, whether the system section uses them or not. `BipPrune` (`ChipsModel2BipModel/BipPrune.java`) is an optional pass on the generated XMI that removes what the root compound does not use. It is independent from Chips: it only follows the references of the BIP metamodel.

- **Run it** with `chipsc --prune`, which writes `out.pruned.bip.xmi` (log in `BipPruneDebug.log`), or alone with `bipprune.sh [-r <root>] [-p] [-v] <BIP.ecore> <in.bip.xmi> <out.bip.xmi>`, or with `make prune IN=<model>.bip.xmi [OUT=...] [PRUNE_FLAGS="..."]` in `ChipsModel2BipModel`. `make` builds `BipPrune.class` along with the transformation.
- **Algorithm**: starting from the root compound (`-r`, `SYSTEM_COMPOUND` by default), every top-level element of the package (atom, compound, connector, port and data types, constant data, prototypes) referenced by a kept element is kept, until nothing new is reached. The other top-level elements are removed.
- **Prototypes**: function calls reference their prototype by `functionName` only, not by an EMF reference. Without `-p`, every prototype is kept. With `-p` (always passed by `chipsc`), a prototype is kept when a kept element calls a function of that name. Chips2Cpp still generates every function body, since it works from the `.chips` source.
- **Name-based identifiers**: the BIP metamodel uses the `name` attribute as XMI identifier, and names such as `core`, `INIT` or `one_cepd` appear in every type. When EMF loads the XMI, a reference to such a name resolves to its first occurrence in the file, which may lie in another type. For this reason, only references whose target is itself a top-level element count as dependencies, and a reference that resolves into a removed element is pointed to a kept element of the same name before saving, so that its serialization does not change.
- `-v` lists the removed elements. The pass exits with an error when the root compound does not exist or when a kept element still references a removed one.

## Mapping of Chips concepts to BIP

TODO: what each Chips concept becomes in the BIP model:

| Chips concept | BIP element |
| --- | --- |
| Logical / physical instance | TODO (`*_core` atom?) |
| Dataflow between two instances | TODO (`*_buffer_t` atom?) |
| Constant feeding an input | TODO (`*_constant_t` atom?) |
| Channel | TODO |
| Contextual | TODO |
| Collective operation | TODO |

## Ticks in BIP

A Chips tick is one turn of the cycle of a core atom (see [Core automaton and reset](#core-automaton-and-reset)): receive the parameters, read the contextuals, run `then_<f>`, write the contextuals, send the outputs.

- Each core has its own `int ticks` variable. It is set to `0` by the initial actions and by every `starts` transition, and incremented on the `THEN` transition, right after the call to `then_<f>`. The `then_<f>` call of tick `n` therefore sees `ticks == n`, and the generated C++ receives it as `chips_ticks` when the function uses `probe` or `fromfile`.
- There is no global clock: cores only synchronize through the interactions of their `recv` and `send` ports with their input and output buffers, and of `readctx` / `writectx` with the contextuals of their node. A core can be several ticks ahead of a core it does not exchange data with. However, the ticks difference between two directly interacting components can never be greater than one.
- `chipsc --max-ticks <n>` (1000 by default) is passed to Chips2Cpp as `-max-ticks`, which writes `constexpr int CHIPS_MAX_TICKS = <n>;` and `inline int chips_max_ticks()` in the generated header. The guards of the last state compare `ticks` with `chips_max_ticks()`: once `ticks >= chips_max_ticks()`, the last state goes to `DONE` instead of starting a new cycle. `DONE` can only be left by a reset, so a core that reaches it stops, and the run ends when the BIP engine finds no enabled interaction left.
- Since the `THEN` transition has no guard and the test is made at the end of the cycle, a core runs `then_<f>` exactly `max(n, 1)` times, and the outputs and contextuals of its last tick are still sent and written.
- A reset sets `ticks` back to `0` through the `starts` transition, so `--max-ticks` limits each run between two resets, not the whole simulation. This is the only way a Chips simulation can be an infinite loop. Be careful when using resets.

## Core automaton and reset

The behaviour of a core atom (`*_core`) is built by `MakeCoreTransitions`. Its states are `INIT`, then the cycle `RECEIVE`, `READCTX`, `THEN`, `WRITECTX`, `SEND`, and `RESETTING` and `DONE`. `RECEIVE`, `READCTX`, `WRITECTX` and `SEND` only exist when the function has parameters, contextuals or outputs; `RESETTING` only exists when the function has contextuals or outputs. In what follows, the *last state* is the last state of the cycle: `SEND`, or `WRITECTX` without outputs, or `THEN` with neither.

- `INIT` leaves on `starts`, towards `RECEIVE`, or towards `READCTX` / `THEN` when the function has no parameter or when all its parameters have default values. The `starts` transitions run `reset_flag = false; ticks = 0;`, then `defaults_<f>` and `init_<f>`, so a reset core is initialized again. The initial actions of the atom only give default values to its variables and set `ticks` and `resets` to `0`.
- `THEN` runs `then_<f>(..., reset_flag)` and `ticks = ticks + 1`, with no guard.
- The last state goes back to the first state of the cycle when `ticks < chips_max_ticks() && !reset_flag`, and to `DONE` when `ticks >= chips_max_ticks()`. Both transitions are on the port the last state normally leaves on, so the last outputs are sent and the contextuals written before `DONE`.
- When `reset_flag` is true, the last state goes to `RESETTING` on the port it normally leaves on, so the contextuals are written back and the outputs sent. `RESETTING` and `DONE` then go to `INIT` on the `reset` port. When the last state is `THEN`, there is nothing to write or send, and it goes to `INIT` on `reset` directly. The transitions to `INIT` run `resets = resets + 1`.

The ports of the cycle are named after the function `f` in the generated BIP:

| Step | Port in this document | Port in the generated BIP |
|---|---|---|
| start | `starts` | `starts_<f>_portdecl` |
| receive | `recv` | `<f>_recv_portdecl` |
| read contextuals | `readctx` | `<f>_read_ctx_portdecl` |
| run the then section | `then` | `then_<f>_portdecl` |
| write contextuals | `writectx` | `<f>_write_ctx_portdecl` |
| send | `send` | `<f>_send_portdecl` |
| reset | `reset` | `reset` |

`starts` is also a constant parameter of the atom type (`const bool starts_<f>`). Every instance declaration gives it the value of `allParametersHaveDefaults`: it is true when every parameter of the function has a default value, so that the first cycle does not wait for inputs.

All the transitions of a core, where *first* and *last* are the first and last states of its cycle:

| Transition | Port | Guard | Actions |
|---|---|---|---|
| `INIT` → `RECEIVE` (with parameters only) | `starts` | `!starts_<f>` | `reset_flag = false; ticks = 0; defaults_<f>(...); init_<f>(...)` |
| `INIT` → `READCTX`, or `THEN` without contextuals | `starts` | `starts_<f>`, or `true` without parameters | same as above |
| `RECEIVE` → next state | `recv` | `true` | `chips_receive(<param>, <incoming>)` for each parameter (a stopped value keeps the previous one) |
| `READCTX` → `THEN` | `readctx` | `true` | |
| `THEN` → next state | `then` | `true` | `then_<f>(..., reset_flag); ticks = ticks + 1` |
| `WRITECTX` → `SEND` (with outputs only) | `writectx` | `true` | |
| *last* → *first* | port of *last* | `ticks < chips_max_ticks() && !reset_flag` | |
| *last* → `DONE` | port of *last* | `ticks >= chips_max_ticks()` | |
| *last* → `RESETTING` (with contextuals or outputs) | port of *last* | `reset_flag` | |
| `RESETTING` → `INIT` (with contextuals or outputs) | `reset` | `reset_flag` | `resets = resets + 1` |
| `THEN` → `INIT` (without contextuals nor outputs) | `reset` | `reset_flag` | `resets = resets + 1` |
| `DONE` → `INIT` | `reset` | `reset_flag` | `resets = resets + 1` |

`defaults_<f>` is only called when some parameters have default values. When the cycle is `THEN` alone, *first* and *last* are both `THEN`, and *last* → *first* is the `THEN` transition itself, with the `ticks < chips_max_ticks() && !reset_flag` guard.

The eight possible cores, depending on whether the function has parameters (I), contextuals (C) and outputs (O). Sensors count as parameters, actuators as outputs.

| I | C | O | Cycle | Last state | `RESETTING` |
|---|---|---|---|---|---|
| – | – | – | `THEN` | `THEN` | no |
| ✓ | – | – | `RECEIVE` → `THEN` | `THEN` | no |
| – | – | ✓ | `THEN` → `SEND` | `SEND` | yes |
| ✓ | – | ✓ | `RECEIVE` → `THEN` → `SEND` | `SEND` | yes |
| – | ✓ | – | `READCTX` → `THEN` → `WRITECTX` | `WRITECTX` | yes |
| ✓ | ✓ | – | `RECEIVE` → `READCTX` → `THEN` → `WRITECTX` | `WRITECTX` | yes |
| – | ✓ | ✓ | `READCTX` → `THEN` → `WRITECTX` → `SEND` | `SEND` | yes |
| ✓ | ✓ | ✓ | `RECEIVE` → `READCTX` → `THEN` → `WRITECTX` → `SEND` | `SEND` | yes |

The core declares the variables `ticks`, `reset_flag` (`bool`) and `resets` (`int`, passed to the generated C++ as `chips_resets` when the function uses `probe` or `fromfile`), and an internal port `reset` with no data, exported as `reset@0`.

Each monotype buffer (`<type>_buffer_t`) has the same `reset` port, exported as `reset@0`. It triggers `DATA_RECEIVING -> DATA_RECEIVING` and `DATA_SENDING -> DATA_RECEIVING`, which both assign to the buffer data the default value of its type (`MakeChipsInitialValue`). Constant atoms have no `reset` port.

In the input and output buffer compounds, a connector of type `reset_exported_<n>_t` synchronizes the `reset` ports of their `n` buffers and exports them as `reset@0`. In the compound of a function instance, an internal connector `reset` of type `reset_<n>_t` synchronizes the `reset@0` ports of the input buffer compound, the core and the output buffer compound (those that exist). These connector types have `n` ports with no data and a single interaction made of all of them (`MakeResetConnectorType`).

## Calls to the generated C++

TODO: how the BIP atoms call the functions generated by Chips2Cpp (see [Chips to C++ translations](./Chips2C++.md#generated-function-interface)), and which data they pass.

## ATL rules

TODO: document each ATL rule. For the moment, the Chips2BIP transformations are quite cryptic.

- Type of `input` in a collect (`inputType()`): deduced from the operators around each use of `input`, in the body and in the outputs. In a `default` or channeled output, a bare `input` takes the type of the accumulator variable at the same position. When no use gives a type (a bare `input` in `@(...)` only), the type is `any`. In a spread, the type of `input` is the type of the output plugged into it.