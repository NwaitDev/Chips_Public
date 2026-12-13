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

A block must be defined before it is used in the system section. Two definitions (logical, physical, object or collective operation) cannot have the same name: the second one is rejected with `'<name>' is already defined`.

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

Both sections are mandatory, even when empty (`init {} then {}`). A block can have no parameter and no output.

### Parameters

```
<T>[d1]...[dn] name
<T>[d1]...[dn] name = default-expression
```

- A parameter is an input dataflow. It is fed in the system section, either by the output of another block or by a constant expression (see [System section](system.md)).
- A default value gives the parameter its value before the block has received anything. Default values are evaluated in declaration order and can use the parameters declared before them: `logical f(int a = 2, int b = a + 1)`. (SIDE EFFECT, DO NOT RELY ON IT)
- If **every** parameter has a default value, the block runs its first `then` section without waiting for inputs. Otherwise, it waits until every parameter has received a value. This is what starts a loop of blocks feeding each other (see [Execution model](execution-model.md)).
- Before any value is received, a parameter without default value is `0`, `0.0` or `false`. You may have to do with these default uninitialized values when components update their parameters with collective operations or within the `init` section. 
- Parameters can be read and assigned anywhere in the block. An assigned value is overwritten when the next input arrives on that parameter, unless that input is stopped (see [collective operations](./collectives.md)).
- Two parameters cannot have the same name.

### Name resolution

A name refers, in this order of search, to:

1. a variable declared in the current `then` section, loop or `if` body;
2. a variable declared in the `init` section (inner state);
3. a parameter of the block.

Contextuals are only reached with `ctx.name`, never with a bare name.

A variable cannot have the same name as a parameter. The parser accepts it, but the C++ generator stops with `'<name>' in '<block>' is ambiguous: it is a parameter and an internal variable; write '<name>_in' and '<name>_inner' to say which one is meant`. The suffixed names it suggests are rejected by the parser (`undeclared variable`), so the only fix is to rename one of them.

### Outputs

```
-> name(expr)
```

- Outputs are written after the `then` section and can use its variables, the inner state and the parameters.
- The output is computed at the end of every `then` section, after all its statements, and sent with the other outputs of the block.
- Its type is the type of its expression; its shape is the shape of the expression at each tick.
- An output has exactly one expression, and two outputs cannot have the same name.
- Outputs are not computed in the `init` section: they are first sent after the first `then` section.

## Physical blocks

A physical block has everything a logical block has. It also:

- has a with section,
- can label its input parameters with the **sensor** supertype, and
- can label its outputs with the **actuator** supertype.

An input declared as `sensor` can only receive data from an `actuator` output, and an `actuator` output can only provide data to `sensor` inputs.

### Syntax

```c
physical myPhysical(sensor float temperature, int setpoint = 20)
with {
  ctx float position = 0.0;
  Wire port;
}
init { }
then { }
-> actuator heat(temperature + 1.0)
-> level(setpoint)
```

- `sensor` is written before the type of the parameter: `sensor int [3] samples`.
- `actuator` is written after the arrow: `-> actuator name(expr)`.
- The with section comes between the parameters and the `init` section. It declares the contextuals and channels of the physical, as for an object (see [Nodes](nodes.md)). It can also contain ordinary statements, but the variables they declare cannot be used in contextual declarations (whose dimensions and initial values must be constants) and do not exist outside the with section. (TO FIX, BECAUSE STATEMENTS SHOULD ALLOW TO SET CONTEXTUAL VALUES NICELY)
- A physical reads and writes its own contextuals with `ctx.name`.
- `fromfile` is not allowed in a with section; nor is `probe`.
