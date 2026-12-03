# System section

The system section defines which components are part of the model and how they are connected. Its code *looks* imperative but is *synchronous*, which is why it contains kinds of statements that most general-purpose languages do not have.

A system section must be written at the end of each Chips file that is compiled. It allows you to:

- use the same kinds of statements as in functional block definitions to define and modify dataflow variables, except `probe` and `fromfile`, which only make sense when simulating component behaviour;
- use functional block names as first-class types to define instances of logical and physical components;
- specify which functional block output is plugged into which functional block input.

## Instances

TODO: syntax `BlockName instanceName;`, instances of objects and physicals.

## Feeding inputs

TODO: `instance.input(expr);`. An expression feeding an input is evaluated only once, at compile time.

## Plugging dataflows

TODO: `instance.input(other.output);`, type and shape rules.

## Plugging channels

TODO: connecting channels between nodes.

## `link .. to`

TODO: syntax and meaning.
