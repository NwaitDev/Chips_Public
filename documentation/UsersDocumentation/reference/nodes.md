# Nodes

Nodes are the Chips abstraction for the vertices of the graph that represents a network. They have two kinds of attributes:

- **Contextuals**, dataflow variables shared by the processes deployed on the node, and
- **Channels**, the input/output interfaces through which nodes are connected to each other.

Both are declared in the **with section** of the node definition. Procedural code can be written in this section, but only contextuals and channels outlive it.

There are two kinds of node types: **objects** and **physicals** (see [Functional blocks](functions.md)). A physical is both a functional block and a node.

## Objects

An object is a node whose only purpose is to represent a location in a network.

### Syntax

```c
object NAME with {
  // channels and contextuals
}
```

## Contextuals

### Syntax

```
ctx <T>[dims] id (= constant-expression)? ;
```

### Semantics

A contextual is read and written as `ctx.id` by any process deployed on the node. Its initial value is the initializer of its declaration, which must be a constant expression.

TODO: which processes are deployed on a node and how that is decided; what happens when several processes write the same contextual in one tick.

## Channels

### Syntax

```
<ChannelType> id ;
```

`<ChannelType>` is an alphanumeric identifier that is not a Chips keyword (see [Lexical structure](lexical.md)).

TODO: what a channel type means, and which channels can be connected together.
