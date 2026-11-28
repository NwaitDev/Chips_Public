# Functional blocks

A functional block definition specifies how a process modifies dataflows. It has 5 key elements:

- a **name**, used to refer to it,
- **input parameters**, the dataflows that must be provided to the block,
- **outputs**, the dataflows the block exposes to the rest of the system,
- an **init section**, defining the initial state of the process, and
- a **then section**, defining how the inner state and the outputs evolve with the input dataflows.

There are two kinds of functional blocks:

- **physical** blocks model procedures that are, by default, embodied in physical devices. They describe the part of the system that is *not* programmable but still exists in the systems being modelled (noise on signals, transmission delays, etc.). A physical is also a node: see [Nodes](nodes.md).
- **logical** blocks model procedures that can be instantiated on any device of the system.

The distinction enables automatic generation of code for real-world implementations (see [From Chips specifications to embedded code](../guides/embedded-code-generation.md)).

If you only want to describe programs synchronously, or simulate the systems you design, logical blocks are enough.

## Logical blocks

### Syntax

```c
logical myFunctionName( /* input parameter declarations, comma separated */ )
init {
  // initialization statements
}
then {
  // update statements
}
-> anOutputDataflowName(/* expression */)
-> lastOutputDataflowName(/* expression */)
```

### Parameters

TODO: parameter syntax, default values (`int x = 3`), parameters are writable inside the block and what that implies.

### Name resolution

TODO: how a name is resolved among parameters, inner variables and contextuals; the `_in`, `_inner` and `_ctx` suffixes used to disambiguate.

### Outputs

TODO: output syntax, shape of an output, when outputs are computed.

## Physical blocks

A physical block has everything a logical block has. It also:

- has a with section,
- can label its input parameters with the **sensor** supertype, and
- can label its outputs with the **actuator** supertype.

An input declared as `sensor` can only receive data from an `actuator` output, and an `actuator` output can only provide data to `sensor` inputs.

TODO: syntax of `sensor` parameters and `actuator` outputs; what is allowed in the with section of a physical.
