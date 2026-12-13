# System section

The system section defines which components are part of the model and how they are connected. Its code *looks* imperative but is *synchronous*, which is why it contains kinds of statements that most general-purpose languages do not have.

A system section must be written at the end of each Chips file that is compiled. It allows you to:

- use the same kinds of statements as in functional block definitions to define and modify dataflow variables, except `probe` and `fromfile`, which only make sense when simulating component behaviour;
- use functional block names as first-class types to define instances of logical and physical components;
- specify which functional block output is plugged into which functional block input.

The whole section is evaluated once, at compile time: its variables, loops and conditions only describe the structure of the model and do not exist when it runs. Contextual assignments (`ctx.x = ...`) are not allowed in it.

Expressions in the system section can use every operator and cast, with the same precedence and associativity as everywhere else: `10 - 3 - 2` is `5` (see [Expressions](expressions.md)).

## Instances

```
Definition name;
Definition [d1]...[dn] name;
```

`Definition` is the name of a logical block, a physical block or an object, defined earlier in the file. The second form declares an array of instances, indexed like any array: `cells[2]`, `grid[i][j]`. Dimensions can use system variables.

Every definition of the file is compiled, even when the system section never instantiates it. Compile with `chipsc --prune` to remove the unused definitions (and the collective operations that are never applied) from the BIP model before it is compiled.

## Variables, loops and conditions

```
int n = 4;
Cell [n] cells;
for i in range(n - 1) { ... }
if (n > 2) { ... } else { ... }
```

- `int`, `float` and `bool` variables can be declared and assigned. They only exist at compile time.
- `for i in range(n)`, `zeros(n)` or `ones(n)`: `i` takes the values of the generated array, with exactly one `int` argument. `for x in array` iterates over a system array.
- The output of a block cannot be iterated over.
- An `if` condition must be a `bool` that can be computed at compile time.

## Feeding inputs

```
instance.in_param(expr);
```

The parameter `in_param` receives, at every tick, the value of `expr`. `expr` is evaluated once, at compile time, and can use system variables (for example a loop index). It must have the type of the parameter and must be a scalar: arrays cannot be used as constant inputs. (TO CORRECT SOMEDAY)

A `sensor` parameter cannot be fed this way: it can only be fed by an `actuator` output.

## Plugging dataflows

```
instance.in_param(other.output);
instance.in_param((collectiveOp) other.output);
```

- The output and the parameter must have the same type and the same shape. The shape is checked by the transformation to BIP when the shape of the output is known statically: when the output is a literal, a parameter, a contextual or a variable declared in `init` (possibly indexed), or a call to `ones`, `zeros` or `range` with constant arguments. Otherwise, a shape difference stops the simulation when the value is received.
- A `sensor` parameter must be fed by an `actuator` output, and an `actuator` output can only feed `sensor` parameters.
- An output can only be plugged into one input parameter: dataflows are one-to-one. To send a value to several blocks, use a collective operation (second form, see [Collective operations](collectives.md)).
- Every parameter must be plugged or fed exactly once, and every output must be plugged exactly once.

These two rules are checked by the transformation to BIP, once the loops of the system section are expanded (see [Diagnostics](diagnostics.md)).

## Plugging channels

```
nodeA.channelX(nodeB.channelY);
```

Plugs channel `channelY` of `nodeB` into channel `channelX` of `nodeA` (see [Nodes](nodes.md)). Both channels must have the same channel type. The plug is oriented: from `nodeB`, `channelY` reaches `nodeA`. A channel can be the source of one plug and the destination of one plug; for two nodes to reach each other, plug them in both directions. For instance, with an array of nodes called `cells` that feature a `left` and a `right` channel of same type:

```
cells[i].right(cells[i+1].left);
cells[i+1].left(cells[i].right);
```

A channel cannot be plugged into a parameter, nor a dataflow into a channel.

## `link .. to`

```
link block to node;
link blocks[i] to nodes[i];
```

Deploys `block` (a logical or physical instance) on `node` (an object or physical instance). A logical block cannot support another component.

Linking decides:

- which contextuals `ctx.x` refers to in `block` (see [Nodes](nodes.md));
- for collective operations, which node is the root and which blocks contribute to or receive the collected or spread value (see [Collective operations](collectives.md)).

A physical can be linked to an object; the contextual lookup and the collective operations then follow the chain of links.
