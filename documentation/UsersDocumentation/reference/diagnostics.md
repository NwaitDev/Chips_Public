# Diagnostics

`chipsc` runs several tools in sequence, and each reports errors in its own format (TO UNIFORMIZE):

| Stage | Format |
| --- | --- |
| Parser (syntax) | `Syntax error line L:C – <ANTLR message>` |
| Parser (types) | `type error at line L, column C in '<definition>': <message> (expression: <text>)` |
| Parser (other checks) | `error at line L, column C: <message>` |
| C++ generator | `<file>:L:C: error: <message>` |
| Transformation to BIP | `<message>`, printed after `PIPELINE FAILED`; also in `BipXmiGeneratorDebug.log` |
| Pruning of the BIP model (`--prune`) | `error, <message>...` in `BipPruneDebug.log` |
| Simulation | `<message>` followed by `at <file>:L:C: <statement>` |

The logs of every stage are written in the output folder (`CHIPS_GENERATED` by default).

## Compile-time errors

| Message | Cause | Fix |
| --- | --- | --- |
| `operands must have the same type, got int and bool` | Operands of different types. | Cast `int`/`float` operands. |
| `operands must have the same type, got float and int` | Mixing `int` and `float` (`x + 1` with `x` a `float`). | Write `1.0`, or cast: `(float) n`. |
| `numeric operands expected, got bool` | Arithmetic or ordering on `bool` values. | Use `&&`, `\|\|`, `!`. |
| `numeric operand expected, got bool` | Unary `-` on a `bool` value. | Use `!`. |
| `modulo needs int operands` | `%` on `float` values. | Cast to `int`. |
| `cannot cast to bool` / `cast needs a numeric operand` | Cast to or from `bool`. | Use a comparison: `x != 0`. |
| `undeclared variable '<x>'` | Unknown name, a contextual used without `ctx.`, or a name suffixed with `_in`, `_inner` or `_ctx`. | Declare it, or write `ctx.x`. |
| `duplicate variable '<x>' in '<block>'` | Same name declared twice in one scope, including an `init` variable redeclared in `then`. | Rename, or assign instead of declaring. |
| `variable '<x>' has the name of a parameter of '<block>'` | A variable, including a loop variable, has the name of a parameter or a sensor of its block. | Rename the variable. |
| `'ctx.<x>' cannot be used in the init section of a function` | Contextual in `init`. | Move it to `then`. |
| `contextual variable '<x>' is ambiguous, it is declared in nodes ...` | `ctx.x` in a logical block, with `x` declared by several node definitions. | Give the contextuals different names. |
| `contextual variable '<x>' is assigned in collective definition ...` | `ctx.x = ...` in a collective operation. | Write contextuals from a block. |
| `the dimensions / the initial value of contextual variable '<x>' must be a constant expression` | A contextual declaration uses a variable. | Use literals. |
| `unknown function '<f>'` | Not a built-in function. | See [Expressions](expressions.md). |
| `'<f>' takes exactly one int parameter` | `range`, `zeros` or `ones` with several arguments as a loop iterable. | Loop over one dimension at a time. |
| `cannot iterate over the result of '<f>'` | `for ... in f(...)` with `f` other than `range`, `zeros`, `ones`. | Store the result in a variable and loop over it. |
| `probe can only be used in the init and then sections of a function` | `probe` in a with section, a collective or the system section. | — |
| `fromfile can only be used in the init and then sections of a function` | Same for `fromfile`. | — |
| `output '<o>' has several expressions, Chips 1.1 allows one` | `-> out(a, b)` in a block. | One expression per output. |
| `duplicate output / parameter / sensor / actuator '<n>'` | Two outputs or parameters with the same name. | Rename. |
| `missing system section` | The file has no `system` section (an empty file, or a library compiled on its own). | Add a `system` section, or include the file from one that has it. |
| `'<name>' is already defined` | Two definitions (logical, physical, object or collective operation) with the same name. | Rename one of them. |
| `definition '<D>' is not defined` | Instance of an unknown or later-defined block. | Define it before the system section. |
| `block '<b>' is not declared` | Unknown instance in the system section. | Declare the instance first. |
| `'<p>' is neither a parameter nor a channel of '<D>'` | Feeding a name the block does not have. | — |
| `parameter '<p>' expects <T>, got <U>` | Plugged output or fed value of the wrong type. | — |
| `sensors must be fed by actuators, and other parameters by outputs or values` | Sensor / actuator rule broken. | — |
| `channel '<c>' must be plugged to a channel` / `parameter '<p>' cannot be fed by a channel` | Mixing channels and dataflows. | — |
| `incompatible channel types: '<A>' and '<B>'` | Plugging channels of different types. | — |
| `a logical block cannot support another component` | `link x to aLogical`. | Link to an object or a physical. |
| `collective function '<c>' is not defined` | Unknown operation in `(c) block.out`. | — |
| `a collective operation cannot be applied to a channel` | `(c) node.channel`. | — |
| `channel '<c>' is not declared in node '<N>'` | Channeled output on an unknown channel. | — |
| `default output is unreachable: every channel of node '<N>' already has an output` | `-> default` with every channel already covered. | Remove it. |
| `output for '<x>' provides n expression(s), expected m (or a single stop) ...` | Output with the wrong number of expressions. | One per accumulator variable. |
| `conflicting types inferred for 'input' ...` | `input` used with different types in one operation. | — |
| `in a spread, 'input' can only be used in the initial values of the accumulator` | `input` in the body or the outputs of a `spread`. | Copy it into an accumulator variable: `spread (int d = input) ...`, then use `d`. |
| `this statement is not allowed in the system section` | `ctx.x = ...`, `probe` or `fromfile` in the system section. | — |
| `'<name>' cannot name a collective operation: it is reserved in the generated C++` | A collective operation named after a C++ keyword or a runtime function (`delete`, `log`). | Rename it. |
| `unsupported statement in definition '<D>'` / `unsupported statement in collective definition '<D>'` | A statement the C++ generator does not translate yet. | Report it to the Chips developers. |

Errors of the transformation to BIP, reported once the loops of the system section are expanded:

| Message | Cause |
| --- | --- |
| `<b>.<p> (input of <D>) is never fed` | A parameter neither fed nor plugged. |
| `<b>.<o> (output of <D>) is never consumed` | An output plugged nowhere. |
| `<b>.<p> (input of <D>) is fed n times` | A parameter fed or plugged several times. |
| `<b>.<o> (output of <D>) is plugged into n inputs` | An output plugged into several parameters. |
| `<b>.<p> is fed twice by <c>.<o>` | The same output plugged twice into the same parameter. |
| `<b>.<p> (input of <D>) has shape <s>, but <c>.<o> (output of <E>) has shape <t>` | An output plugged into a parameter of another shape. |

Every error found by the transformation to BIP stops the compilation, for example `a dimension of <x> cannot be computed statically`, `no node linked to <block> holds a contextual variable named <x>`, `Cannot plug (feeding) ... already connected` or `Duplicate channel / contextual with name "<x>" ignored`.

## Runtime errors

A runtime error points at the statement that raised it. In a collective operation, an error raised by an output points at the faulty expression, not at the whole `->` clause.

| Message | Cause | Fix |
| --- | --- | --- |
| `<op> : shape mismatch between lhs {..} and rhs {..}` | Operator, assignment, `min`/`max` or received value with shapes that differ. Scalars are not broadcast. | Make the shapes equal (`ones(n) * k`), or index. |
| `slice assignment : shape mismatch, n element(s) expected, m given` | `x[i] = v` with `v` of the wrong size. | — |
| `Index out of bounds` / `Incorrect number of indices` | Index outside the array, or too many indices. | — |
| `<f> only accepts singletons` | `sqrt`, trigonometric functions, `exp` or `log` on an array. | Loop over the elements. |
| `division by zero in chips operator/` / `modulo by zero in chips operator%` | Zero divisor. | — |
| `ones(): each dimension argument must be a chips<int> of shape (1)` | Array passed as a dimension (same for `zeros`, `range`). | — |
| `chips_fromfile: ...: no more lines to read` | `ONCE` read past the last line. | Use `LOOP`, or add lines. |
| `chips_fromfile: ...` (other) | See [Statements](statements.md#fromfile). | — |
| `chips_probe: cannot open '<path>'` | Probe folder not writable. | — |
| `chips_any <operator> : unsupported underlying type(s)` | An operator applied at runtime to values whose type the generator could not infer (`chips_any`), and which the operator does not support for that type. | Report it: the type checker should have rejected the expression. |
| The simulation stops early, nothing is probed | Deadlock: a block waits for an input that never comes (unfed parameter, loop of blocks without default values). | Feed every parameter; give default values to the parameters of one block in each loop. |
