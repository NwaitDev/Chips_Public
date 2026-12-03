# From Chips specifications to embedded code

TODO: in a few sentences, what a Chips specification can be turned into, and why that matters.

## The compilation chain

TODO: the steps from a `.chips` file to an executable:

1. Parsing and type checking (ANTLR4 parser, XMI model).
2. Model-to-model transformation (ATL, Chips model to BIP model).
3. C++ generation for the functional blocks.
4. BIP compilation and build.

TODO: a diagram of the chain, and a link to the developers' documentation.

## Logical and physical blocks

TODO: why the distinction matters for generation: logical blocks become deployable code; physical blocks model the environment and are only simulated.

## What is generated

TODO: what each logical block becomes (functions, data, ports), and what the system section becomes.

## Simulation-only features

Some statements only make sense when simulating component behaviour and are not part of embedded code:

- `probe`
- `fromfile`

TODO: what happens to them when generating embedded code.

## Deploying on a target

TODO: supported targets, runtime requirements, how blocks are assigned to devices (nodes).

## Limitations

TODO: what cannot be generated yet, and known restrictions.

See also: [Functional blocks](../reference/functions.md), [System section](../reference/system.md).
