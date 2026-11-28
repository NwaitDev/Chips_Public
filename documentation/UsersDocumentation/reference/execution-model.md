# Execution model

## Ticks

TODO: the definition of a tick, and when a component's `then` section runs.

## Initialization

TODO: when `init` runs; its declarations form the inner state; evaluation order of default parameters.

## Update

TODO: declarations in `then` are local to one tick; order between inner-state updates and output computation.

## Freshness

TODO: what makes a value fresh, the age of a dataflow, `isFresh`.

## Stop

TODO: what `stop` is, how it propagates through operators, and what a component receiving `stop` does.
