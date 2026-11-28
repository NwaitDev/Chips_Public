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

TODO: explain that a physical is both a function and a node.

## Using contextuals from a logical function

TODO: how a logical function deployed on a node reads `ctx.x`, and how deployment is decided.

## Connecting nodes

TODO: plugging channels together in the system section, with an example.

See also: [Nodes](../reference/nodes.md), [Functional blocks](../reference/functions.md).
