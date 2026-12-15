# Execution model

## Ticks

Each functional block instance has its own clock. A **tick** is one execution of its `then` section. A block goes through the same cycle at every tick:

1. **receive**: it waits until it has received one value on each of its parameters;
2. **read contextuals**: it reads the contextuals of the node it is linked to, if it uses any;
3. **then**: it runs its `then` section and computes its outputs;
4. **write contextuals**: it writes the contextuals back to the node;
5. **send**: it sends all its outputs at once.

A block with no parameter never waits for inputs. Blocks are synchronized only through their dataflows: sending an output from a component A and receiving it with a component B happen together, so a block cannot run its tick `n + 1` before the blocks feeding it have sent their outputs of tick `n`, and it cannot send its outputs of tick `n` before the blocks it feeds are ready to receive them.

Each component's tick is updated right after the execution of its then section. So the first `then` section runs at tick `0`. At the end of each tick, after writing its contextuals and sending its outputs, a block stops if its tick value is greater or equal to the number of ticks given by `chipsc --max-ticks` (1000 by default). A block therefore runs its `then` section `--max-ticks` times (at least once), and the outputs and contextuals of its last tick are still sent and written. The model also stops when no block can progress (a deadlock), for example when two blocks wait for each other's outputs.
Therefore, a block which has inputs AND outputs, when no deadlock happens, receives its inputs on `tick=n`, achieves its `then` section on `tick=n`, increments its tick, and finally sends its outputs on `tick=n+1`. If `n+1` is greater or equal to the `--max-ticks` parameter, the block stops right after sending these outputs, and does not wait for new inputs.

Since the tick of a block goes back to `0` when it is reset (see [Reset](#reset)), `--max-ticks` limits each run of the block between two resets, not the whole simulation: a block that resets itself before reaching `--max-ticks` ticks never stops.

## Initialization

At the start, before its first run of the `then` section, each block:

1. gives its parameters their default values, in declaration order, or `0`, `0.0`, `false` when they have none;
2. runs its `init` section once. Contextuals cannot be used in it, and no output is sent.

The variables declared directly in the `init` section form the **inner state** of the block. Then:

- if every parameter has a default value, the block runs its first `then` section directly, with these values;
- otherwise, it first waits for a value on each of its parameters.

A loop of blocks feeding each other therefore needs at least one block whose parameters all have default values; otherwise every block waits for the others.

## Reset

A block calling `reset();` in its `then` section (see [Statements](statements.md#reset)) finishes the current tick, then goes back to its initial state instead of starting a new tick:

1. it writes its contextuals back and sends its outputs, as at the end of any tick;
2. its input and output buffers are emptied, at the same time as the block resets, so the values they still hold are lost. This includes the outputs just sent if the blocks they feed have not received them yet;
3. it starts over as described in [Initialization](#initialization): its tick goes back to `0`, its parameters take their default values, and its `init` section runs again. The variables of its inner state are therefore set again by the `init` section; a value meant to survive a reset has to be kept elsewhere, for example in a contextual.

Contextuals are not reset. The other blocks are not reset either: a block that was waiting for an output of the reset block keeps waiting until the reset block sends again.

## Update

- The statements of the `then` section run in order. They can read and update the inner state, the parameters and the contextuals (`ctx.x`).
- Variables declared in the `then` section only exist in the scope of the `then` section and the output expressions.
- The outputs are computed after the last statement of the `then` section, from the values at that point. They are then sent together.
- The inner state keeps its values until the next execution of the then section.

## Freshness

A value is **fresh** when it was received or assigned during the current tick.

- Every parameter that receives a value that is not stopped is fresh for that tick (see [Collective operations](./collectives.md) for information about "stop").
- A parameter that receives a stopped value keeps its previous value and is not fresh. Its age, the number of ticks since its last fresh value, grows by one.
- A stopped value is never fresh.
- In a `collect`, `input` on a node with no contributing block is never fresh.
- A local variable is fresh as soon as it is assigned a value that is not stopped.

`isFresh(x)` returns `true` if `x` is fresh. It is meant for parameters and for `input` in collective operations. Its result is never stopped.

Since every received value that is not stopped is fresh, a parameter is only ever not fresh when it receives a stopped value, which only collective operations produce.

## Stop

`stop` is a value meaning "nothing to send". It can only be written in collective operations (see [Collective operations](collectives.md)).

- Operators and functions applied to a stopped value give a stopped value; `isFresh` is the exception.
- A stopped `if` condition counts as `false`.
- A block receiving a stopped value on a parameter still runs its tick: the parameter keeps its previous value, and `isFresh` on it is `false`.
