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

An object has no parameters, no `init` or `then` section and no outputs. It does nothing by itself: functional blocks are deployed on it with `link` (see [System section](system.md)), and collective operations run on it.

## Contextuals

### Syntax

```
ctx <T>[dims] id (= constant-expression)? ;
```

### Semantics

A contextual is read and written as `ctx.id` by any process deployed on the node. Its initial value is the initializer of its declaration, which must be a constant expression; without initializer, it is filled with `0`, `0.0` or `false`. For an array contextual, the initializer is either a single value, copied into every element, or an array of the same size. Dimensions must also be constant expressions.

A node definition cannot declare the same contextual twice.

### Which processes use a contextual

- A physical uses its own contextuals.
- A logical block uses the contextuals of the node it is linked to with `link block to node;` in the system section. A logical block cannot have its own contextuals.
- To resolve `ctx.x`, the compiler first looks at the block's own contextuals (for a physical). It then follows the links: the node the block is linked to, then the node that node is linked to, and so on (a physical can itself be linked to an object). The first node that declares `x` is used.
- In a logical block, the type of `ctx.x` comes from the node definition that declares `x`. If several node definitions declare a contextual named `x`, `ctx.x` is ambiguous and compilation fails, even if their types are the same.
- A block that uses `ctx.x` without being linked to a node that declares `x` is reported by the transformation to BIP (`no node linked to <block> holds a contextual variable named x`), but the compilation does not stop.
- Collective operations can read the contextuals of the node they run on, but not write them.
- Contextuals cannot be used in `init` sections.

### Several writers

A block reads the contextuals of its node just before its `then` section, and writes them back just after. All the blocks linked to the same node share its contextuals. When several blocks write the same contextual during the same tick, the last write is kept; the order between blocks is not specified.

## Channels

### Syntax

```
<ChannelType> id ;
```

`<ChannelType>` is an alphanumeric identifier that is not a Chips keyword (see [Lexical structure](lexical.md)).

### Semantics

A channel type is only a label: it carries no data type and needs no declaration. It restricts which channels can be connected: two channels can only be plugged together if they have the same channel type.

Channels are plugged in the system section with `a.x(b.y);` (see [System section](system.md)). The plug is oriented: it goes out of channel `y` of `b` and into channel `x` of `a`. Each channel can be the source of one plug and the destination of one plug, so a two-way link between two nodes takes two plugs.

Channels carry no dataflow of their own: they are only used by collective operations (see [Collective operations](collectives.md)) to propagate values from node to node.

A node cannot declare two channels with the same name (the second one is ignored with a warning).
