# Execution model

## Ticks

Each functional block instance has its own clock. A **tick** is one execution of its `then` section. A block goes through the same cycle at every tick:

1. **receive**: it waits until it has received one value on each of its parameters;
2. **read contextuals**: it reads the contextuals of the node it is linked to, if it uses any;
3. **then**: it runs its `then` section and computes its outputs;
4. **write contextuals**: it writes the contextuals back to the node;
5. **send**: it sends all its outputs at once.

A block with no parameter never waits for inputs. Blocks are synchronized only through their dataflows: sending an output and receiving it happen together, so a block cannot run its tick `n + 1` before the blocks feeding it have sent their outputs of tick `n`, and it cannot send its outputs of tick `n` before the blocks it feeds are ready to receive them.

The first `then` section runs at tick `1`. Each block stops after the number of ticks given by `chipsc --max-ticks` (1000 by default). The model also stops when no block can progress (a deadlock), for example when blocks wait for each other's outputs.

## Initialization

At the start, before its first tick, each block:

1. gives its parameters their default values, in declaration order, or `0`, `0.0`, `false` when they have none;
2. runs its `init` section once, at tick `0`. Contextuals cannot be used in it, and no output is sent.

The variables declared directly in the `init` section form the **inner state** of the block. Then:

- if every parameter has a default value, the block runs its first `then` section directly, with these values;
- otherwise, it first waits for a value on each of its parameters.

A loop of blocks feeding each other therefore needs at least one block whose parameters all have default values; otherwise every block waits for the others.

## Update

- The statements of the `then` section run in order. They can read and update the inner state, the parameters and the contextuals (`ctx.x`).
- Variables declared in the `then` section only exist for the current tick.
- The outputs are computed after the last statement of the `then` section, from the values at that point. They are then sent together.
- The inner state keeps its values until the next tick.

## Freshness

A value is **fresh** when it was received or assigned during the current tick.

- Every parameter that receives a value that is not stopped is fresh for that tick.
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
