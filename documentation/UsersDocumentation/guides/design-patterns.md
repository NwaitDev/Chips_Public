# Design patterns

This page lists recurring ways to structure Chips models. Each pattern follows the same outline: problem, structure, example, variants.

TODO: when to read this page, and how patterns relate to each other.

## Sensor – controller – actuator loop

TODO:
- Problem: closing a control loop around a physical process.
- Structure: a physical block models the plant (sensor inputs, actuator outputs); a logical block computes the command.
- Example: compilable model using a block of the [control library](../library/README.md).
- Variants: cascaded loops, disturbance models.

## Plant model and controller separation

TODO:
- Problem: keeping what is programmable apart from what is not.
- Structure: non-programmable behaviour (noise, delays, dynamics) in physicals; deployable code in logicals.
- Example.
- Variants.

## Network-wide aggregation and broadcast

TODO:
- Problem: computing a value over all nodes, or propagating one to all nodes.
- Structure: `collect` for aggregation, `spread` for broadcast.
- Example.
- Variants.

## Control Motifs

TODO:
- Problem: Designing control loop for a system built out of many controlable subsystems.
- Structure: Different hierarchical abstraction levels for the sub-systems to control and the nature of the system-wide command
- Example. 

## Reconfigurable models

TODO:
- Problem: Modeling systems which have attributes changing over the course of the system execution.
- Structure: Behavioral reconfiguration vs Architectural reconfiguration
- Examples

## Test bench

TODO:
- Problem: testing a block in isolation.
- Structure: feed inputs with `fromfile`, observe outputs with `probe`.
- Example with a CSV file.
- Variants: `ONCE`, `LOOP`, `TIMED` scenarios.


## Reusable libraries

TODO:
- Problem: sharing blocks across models.
- Structure: library files, naming, parameters with defaults.
- Example.

TODO: add the patterns that recur in `ChipsExamples`.