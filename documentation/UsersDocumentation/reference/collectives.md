# Collective operations

Without collective operations, dataflows are one-to-one: an output feeds one input. Collective operations describe how a value moves across a network of nodes:

- a `spread` operation propagates the output of one block to the blocks deployed on the other nodes;
- a `collect` operation aggregates the outputs of blocks deployed on several nodes into one value, given to a single block.

The value follows a tree built on the network, starting from a **root** node and following the plugged channels. Each node appears once in the tree. Every node of the tree runs the operation, even when no block related to the dataflow is deployed on it.

See the tutorial chapter [Collective operations](../tutorial/07-collective-operations.md) for complete examples.

## Syntax

```
spread|collect  (<T1> a1 = e1, ..., <Tn> an = en) 
name among NodeType 
{ statements }
-> @(expr)
-> channel(expr1, ..., exprn)
-> default(expr1, ..., exprn)
```

- **Accumulator**: the variables between parentheses. Each one has a type, optional dimensions and a mandatory initial value.
- `NodeType` is an object or a physical. The operation can only use its channels and read its contextuals.
- **Body**: declarations, assignments, `if` and `for` statements, operating on the accumulator and on local variables. `probe`, `fromfile` and contextual assignments are not allowed. The body cannot write to the outputs: they are only given by the `->` clauses.
- `-> @(expr)`: the target output, mandatory. It is the value given to the block linked to the current node, if there is one. Its type is the result type of the operation.
- `-> channel(...)`: the value sent through the channel named `channel` of the node. The channel must be declared by `NodeType`.
- `-> default(...)`: the value sent through every channel that has no output of its own. It is an error to write it when every channel already has an output (`default output is unreachable`). Its expressions are evaluated once for each channel they are sent through, so a call to `random()` gives each channel a different value.
- At least one channeled or default output is required. Each channeled or default output gives one expression per accumulator variable, in order, or a single `stop`. Each expression gives the whole value of its accumulator variable: to send an array with one element changed, build it in the body first.

The body runs first. The channeled, default and `@` outputs are then computed from the final values of the accumulator and local variables.

## Applying an operation

In the system section, an operation is applied to the output of a block, with a cast-like syntax:

```
receiver.parameter((name) source.output);
```

The type of the result is the type of the `@` expression; it must match the parameter. An operation cannot be applied to a channel. One plug is needed per receiving block (spread) or per contributing block (collect), usually written in a `for` loop.

## Spread

- The root is the node of the block whose output is spread (`source` above).
- the `input` keyword refers to that output. It can only be used in the initial values of the accumulator: using it in the body or in the outputs is an error (`in a spread, 'input' can only be used in the initial values of the accumulator`).
- On the root, the accumulator starts with its initial values. On every other node, it starts with the value sent by the parent node through the channel leading to this node.
- Each receiving block linked to a node gets the `@` output computed on that node. Nodes without a receiving block still compute and send their outputs to the related channels.

## Collect

- The root is the node of the block that receives the result (`receiver` above).
- On every node, the accumulator starts with its initial values.
- `input` is the output of the contributing block linked to the current node. It can be used anywhere in the operation. All its uses must have the same type.
- On a node with no contributing block, `input` is the default value of its type (`0`, `0.0`, `false`, or an array of the same shape filled with it), and `isFresh(input)` is `false`.
- `channel.acc` reads the accumulator variable `acc` sent back by the node reached through `channel`. When that channel leads to no node, or to a node already in the tree, it holds the initial value of the accumulator. `acc` must be one of the accumulator variables.
- Every node except the root sends its output back through the channel by which its parent reached it. The `@` output of the root is given to the receiving block.

## Stop

`stop` means "nothing to send". It can only be used in collective operations, as a whole expression:

- `x = stop;` stops the accumulator variable `x`;
- `-> channel(stop)`, `-> default(stop)` or `-> @(stop)` stops the whole output.

If any expression of a channeled or default output is stopped, whether it is `stop` itself or a value that became stopped, every accumulator variable sent through that channel is stopped.

A stopped value propagates: an operation with a stopped operand gives a stopped result, so a node that receives a stopped accumulator also sends stopped values (unless it assigns new values). A stopped condition counts as `false`. A stopped value is never fresh, and `isFresh` is the only function whose result is never stopped.

A block input that receives a stopped value keeps its previous value and is no longer fresh (see [Execution model](execution-model.md)).

## Restrictions

- Contextuals are read-only in collective operations: `ctx.x = ...` is a compile-time error.
- `probe`, `fromfile` and `reset` cannot be used.
- `channel.acc` is meant for `collect` operations only (TO CHECK / REMOVE : in a `spread`, it reads the value being prepared for that channel).
- `stop` can only appear as a whole expression: `x + stop` is a syntax error. It can still be given as a function argument: `isFresh(stop)` is `false`.
- The `@` output has one expression. The grammar accepts several, to allow aggregated types in a future version, but only the first one is used.
