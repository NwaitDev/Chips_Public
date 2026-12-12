# 7. Collective operations

Without collective operations, Chips only allows one-to-one dataflows: the output of a functional block feeds the input of one other functional block. A value produced by one block cannot be spread to several blocks, and values produced by several blocks cannot be gathered into one.
Collective operations fill this gap, according to the shape of the network the functional blocks are deployed on:

- a `spread` operation specifies how a value produced by one functional block is propagated to the functional blocks deployed on the other nodes of the network;
- a `collect` operation does the symmetrical operation: it specifies how the values produced by functional blocks deployed on different nodes are aggregated into one value, delivered to a single functional block.

The data follows a tree structure built on the network:

- the **root** of the tree is the node where the accumulator of a `spread` is first built, or where the final accumulator of a `collect` ends up once every branch of the tree has sent its data;
- the branches are built by following the channels of the nodes from the root, and each node appears only once in the tree.

Every node of the tree applies the operation, even when no functional block related to the dataflow is deployed on it, either one that reads the spread value or one that contributes to the collected value. The data still goes through that node and is transformed by it, so that the nodes around it can use it if they host such a functional block.

A collective operation is declared among a node type, with an accumulator: one or more variables with an initial value.

```chips
spread (int d = input) name among NodeType { ... }
-> @(...)
-> channel(...)
-> default(...)
```

- The body can read and write the accumulator variables. It can also use `ctx.x` to reach the contextuals of the current node.
- `-> @(...)` is the value given to the functional block linked to the current node, if there is one.
- `-> channel(...)` is the value sent through the channel named `channel` of the node.
- `-> default(...)` is the value sent through every channel that has no output of its own.
- Every output, except `@`, gives one expression per accumulator variable, or a single `stop`.

A collective operation is applied in the `system` section to the output of a functional block, with a cast-like syntax: `f.p((name) g.out);`.
When a channel leads to no node, or to a node already in the tree, nothing is sent through it.

## Spread

In a `spread`, the root is the node of the functional block whose output is spread. `input` is that output, and it can only be used in the initial values of the accumulator.
On every other node, the accumulator starts with the value sent by the parent node through the channel that leads to this node.
Each functional block linked to a node gets the `@` output computed on that node.

```chips
object Cell with {
    Chan left;
    Chan right;
}

logical source() init {} then {} -> out(0)

logical show(int dist) init {} then {
    probe(dist);
}

spread (int d = input) distance among Cell {}
-> @(d)
-> default(d + 1)

system {
    Cell [5] cells;
    source src;
    show [4] shows;
    for i in range(4) {
        cells[i].right(cells[i+1].left);
        cells[i+1].left(cells[i].right);
    }
    link src to cells[2];
    link shows[0] to cells[0];
    link shows[1] to cells[2];
    link shows[2] to cells[3];
    link shows[3] to cells[4];
    for i in range(4) {
        shows[i].dist((distance) src.out);
    }
}
```

The root is `cells[2]`, where `src` is linked, and `d` starts at `0` there. Each node sends `d + 1` through its channels.
No functional block is linked to `cells[1]`, but `cells[1]` still receives `1` and sends `2` to `cells[0]`. The four `show` blocks therefore get `2`, `0`, `1` and `2`.

## Collect

In a `collect`, the root is the node of the functional block that receives the result. Every node starts with the initial values of the accumulator.

- `input` is the output of the functional block linked to the current node. It can be used anywhere in the operation.
- On a node with no contributing functional block, `input` is the default value of its type: `0`, `0.0` or `false`. If the contributing blocks output arrays, it behaves as an array of the same shape filled with that value. This default value is never fresh, so `isFresh(input)` tells an actual contribution from a defaulted one.
- `channel.acc` is the accumulator variable `acc` sent back by the node reached through `channel`. When the channel leads to no node, or to a node already in the tree, it holds the initial value of the accumulator.
- The `@` output of the root is given to the receiving functional block.
- The other nodes send their output back through the channel by which their parent reached them.

```chips
logical reading(int v) init {} then {} -> out(v)

logical total(int s) init {} then {
    probe(s);
}

collect (int sum = 0) sumall among Cell {
    sum = input + left.sum + right.sum;
}
-> @(sum)
-> default(sum)

system {
    Cell [5] cells;
    reading [4] readings;
    total t;
    for i in range(4) {
        cells[i].right(cells[i+1].left);
        cells[i+1].left(cells[i].right);
    }
    link t to cells[0];
    for i in range(4) {
        link readings[i] to cells[i+1];
        readings[i].v((i + 1) * 10);
        t.s((sumall) readings[i].out);
    }
}
```

The root is `cells[0]`, where `t` is linked. No `reading` is linked to `cells[0]`, so its `input` is the default value `0`, but it still adds the sums sent back by `cells[1]`. Each of the other nodes adds its own reading to the sums sent back by its neighbours, so `t` gets `10 + 20 + 30 + 40 = 100`.
The collect needs one plug per contributing functional block (`t.s((sumall) readings[i].out);`). The same holds for a spread: one plug per receiving functional block.

`isFresh(input)` can be used to ignore the nodes that host no contributing functional block. This collect counts the contributing blocks of the tree:

```chips
collect (int count = 0) contributors among Cell {
    count = left.count + right.count;
    if (isFresh(input)) {
        count = count + 1;
    }
}
-> @(count)
-> default(count)
```

Applied as `t.s((contributors) readings[i].out);` in the system above, it gives `4`: `cells[0]` is part of the tree but is not counted.

## Freshness

Every function runs at every tick. At each tick, each input either receives a new value or keeps its previous one. A value is **fresh** when it was received during the current tick.
`isFresh(x)` returns `true` if `x` is fresh. An input stops being fresh when it receives a stopped value (see below), which only a collective operation can produce.
In a `collect`, the default `input` of a node with no contributing functional block is never fresh either.

```chips
logical ticker() init {
    int t = 0;
} then {
    t = t + 1;
} -> out(t)

spread (int v = input) everyThird among Cell {
    if (v % 3 != 0) {
        v = stop;
    }
}
-> @(v)
-> default(v)

logical listener(int v) init {
    int last = 0;
} then {
    if (isFresh(v)) {
        last = v;
    }
    probe(isFresh(v));
}
```

With `listener` blocks fed by `(everyThird) ticker.out`, `v` is only fresh every three ticks. In between, `v` keeps its last value and `isFresh(v)` is `false`.
`isFresh` is meant for inputs and for `input`: a local variable is fresh as soon as it is assigned a value that is not stopped.

## Stopping a dataflow

`stop` is a value meaning "nothing to send". It can only be used in collective operations, as a whole expression:

- `x = stop;` stops the accumulator variable `x`;
- `-> channel(stop)`, `-> default(stop)` or `-> @(stop)` stops every variable of that output;
- if any expression of a channeled or default output is stopped, every variable of that output is stopped too.

A stopped value is never fresh: `isFresh(x)` returns `false` when `x` is stopped.
A stopped value propagates through expressions: an operation or a function call with a stopped operand gives a stopped result. `isFresh` is the only exception: its result is never stopped. In the spread above, `default(v)` is stopped whenever `v` is, so the nodes further down the tree also receive a stopped value.
A stopped condition counts as `false` in an `if`.
When a stopped value is given to a function input, the input is not updated: it keeps its previous value and is no longer fresh.

See also: [Collective operations](../reference/collectives.md).