# 6. Nodes: objects and physicals

To describe networks of devices, Chips adds the concept of **nodes**: the vertices of the graph that represents a network. A node has two kinds of attributes:

- **Contextuals**, dataflow variables shared by the processes deployed on the node.
- **Channels**, the input/output interfaces through which nodes are connected to each other.

Both are declared in the **with section** of the node definition. Procedural code can be written in this section, but only contextuals and channels outlive it.

There are two kinds of node types: **objects** and **physicals**.

## Objects

An object is a node whose only purpose is to represent a location in a network. For instance, an object type for a coloured square tile in a pavement can be written:

```c
object SQUARE with {
  SIDE A;  SIDE B;
  SIDE C;  SIDE D;
  // initial colour: black
  ctx int r = 0;
  ctx int g = 0;
  ctx int b = 0;
}
```

## Physicals

A physical function has everything a logical function has. It also represents an entity in space (a node) that interacts with its environment. It therefore also:

- has a with section,
- can label its input parameters with the **sensor** supertype, and
- can label its outputs with the **actuator** supertype.

A physical function modelling a router can be written:

```c
physical fourPortsRouter(int user_defined_config, sensor float temperature)
with {
  // channels
  RJ45 A;
  RJ45 B;
  RJ45 C;
  RJ45 D;
  // contextual data
  ctx int serial_num = 12345678;
  ctx bool led = false;
  ctx bool lock = false;
}
init {
  bool[10] config_flags;
  for index in range(10) {
    config_flags[index] = false;
  }
}
then {
  if (!ctx.lock) {
    int remaining = user_defined_config;
    for i in range(10) {
      config_flags[i] = (remaining % 2 == 0);
      remaining = remaining / 2;
    }
  }
}
-> actuator turnOnAirRefrigeration(temperature > 40.0)
-> actuator LED(ctx.led)
```

From the syntax, one can see that physicals both have a `with` section, which makes them Nodes, and an `init/then` section, which make them both nodes and functions. The functional aspect of physicals is meant to represent behaviors of the components that is only simulated by the models, but have no embedded code equivalent. Keep this feature to represent the physics of the systems, not the code.

## Using contextuals from a logical function

A logical function has no `with` section, so it cannot declare contextuals. It can still use them in its `then` section with `ctx.x`, provided they are declared by the node it is deployed on. A node is an object or a physical function.

```chips
object Storer with {
    ctx int id = 0;
    ctx float last = 0.0;
}

logical recorder(float value) init {
    int count = 0;
} then {
    count = count + 1;
    ctx.last = value;
} -> tagged(ctx.id)
```

`ctx.x` can be read or written. It cannot be used in the `init` section.
The compiler finds the type of `ctx.x` from the node definition that declares a contextual named `x`. That name must be declared by exactly one node definition, otherwise `ctx.x` is ambiguous and compilation fails.

The node a function is deployed on is decided in the `system` section with `link ... to ...`:

```chips
system {
    Storer [3] storers;
    recorder [3] recorders;
    for i in range(3) {
        link recorders[i] to storers[i];
    }
}
```

Here `recorders[i]` reads and writes the contextuals of `storers[i]`.

- A function can only be linked to an object or to a physical function, not to a logical function.
- To resolve `ctx.x`, the compiler first looks at the function's own contextuals (for a physical function). It then follows the links: the node the function is linked to, then the node that node is linked to, and so on. The first node that declares `x` is used.
- All the functions linked to the same node share its contextuals: a value written by one of them can be read by the others.
- A function that uses `ctx.x` without being linked to a node that declares `x` is reported as an error by the compiler.
- `link` also decides on which node a collective operation applied to a function's output starts.

## Connecting nodes

To specify that nodes can transmit information to each other, one has to define their channels, thus turning a set of nodes into an oriented graph. In the current version of the compiler, such graph is only used for the distribution and aggregation of data through collective operations `spread` and `collect`.

A channel is declared in the `with` section of a node with its type and its name. In `USB port1;`, `USB` is the channel type and `port1` is the channel name.
In the `system` section, channels are plugged together with the same syntax as a dataflow feeding a parameter:

```chips
a.x(b.y);
```

This plug is oriented: it goes out of channel `y` of `b` and into channel `x` of `a`. Through `y`, `b` reaches `a`.

Both channels must have the same type. A channel can be plugged once as a source and once as a destination. To make two nodes reach each other, plug them in both directions:

```chips
object NodeType0 with {
    Chan left;
    Chan right;
    ctx int id;
}

system {
    NodeType0 [10] nodes;
    for i in range(9) {
        nodes[i].right(nodes[i+1].left);
        nodes[i+1].left(nodes[i].right);
    }
}
```

Here, `nodes` is then a chain: from each node, `left` reaches the previous node and `right` reaches the next one. A channel that is not plugged leads nowhere, so collective operations stop there.
A channel can only be plugged to another channel: plugging a dataflow into a channel, or a channel into a parameter, fails to compile.

See also: [Nodes](../reference/nodes.md), [Functional blocks](../reference/functions.md), [Collective operations](../reference/collectives.md).
