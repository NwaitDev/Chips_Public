# Control library

The control library provides ready-made functional blocks for designing systems based on control theory.

TODO: what the library covers, and who it is for.

## Using the library

TODO: where the library files are (`libs/ctrl/`), how to include them in a model, and how `chipsc` finds them.

## Blocks

| Block | Purpose | Page |
| --- | --- | --- |
| PID controller | TODO | [pid.md](pid.md) |
| LQR controller | TODO | [lqr.md](lqr.md) |
| LQG controller | TODO | [lqg.md](lqg.md) |
| MPC controller | TODO | [mpc.md](mpc.md) |
| Kalman filter | TODO | [kalman-filter.md](kalman-filter.md) |

TODO: add or remove rows to match the blocks the library actually provides.

## Conventions

TODO: naming, units, sampling period, sign conventions, how blocks expect to be connected (measurement, reference, command).

See also: [Control loop pattern](../guides/design-patterns.md#sensor--controller--actuator-loop).
