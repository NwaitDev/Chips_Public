# 2. Thinking in ticks

The synchronous paradigma exists thank to something called the *synchronous hypothesis*. It implies that for a given system, we assume its computation time is equal to zero. It is, of course, a very strong hypothesis that doesn't hold when modeling systems which overall dynamics are as fast as their inner dynamics. But for simulating electronic circuits, for example, it is good enough, and simplifies a lot the design of the systems.

Though, not everything can be simplified like this, even within this framework. For example, see the following Chips model:
```c
logical Incrementer(int x = 0)
init {} then {}
->out(x+1)

logical Buffer(int x)
init {} then {}
->out(x)

system{
    Incrementer incr;
    Buffer buff;
    incr.x(buff.out);
    buff.x(incr.out);
    // cannot directly plug 
    // incr.x(incr.out);
    // it is not forbidden by the Chips semantics,
    // it is simply not compatible with the current compiler version.
    // feasible with some ATL transformation optimization.
}
```

In this example, it is clear that the input value of the `incr` block increases over the course of the system execution. But if the time taken by each component to compute its output is zero, then the value of the `incr.x` is the same *all the time*, *i.e.* at t=0. So, we introduce the concept of **tick**. It represents the sequentiality of the operations. Then, at t=0,  `incr.x` = 0, at t=1,  `incr.x` = 1, at t=2,  `incr.x` = 2, and so on.  

## `init` and `then`

Each Chips functional block has its own inner clock, counting ticks for itself. When declaring a functional block, the `init` section of the block is ran, and each variable declared in that section (excluding variables declared inside the body of *if/if else/loop* statements) is considered being a *state variable* of the functional block. These variables also exist in the scope of the `then` section and the output expressions of the block so they can be used/updated there too.
Variables declared in any other scope are restrained to that scope. This holds for variables declared inside the body of *if/if else/loop* statements and `then` sections. **Input parameters and output expressions** are considered being part of the `then` section. Be careful, each variable declared in a `then` section therefore exists only for 1 tick duration.

```c
logical ManyVarFct(int a)
init {
    int input_accu = 0;
    float state_var = 0.75;
} then {
    input_accu = input_accu + a;
    float tick_scoped = 0.75;
    tick_scoped = tick_scoped - 0.25;
    state_var = state_var + tick_scoped;
} 
-> inputaccu(input_accu) // depends on the `a` dataflow
-> tickscoped(tick_scoped) // always equal to 0.5 
-> statevar(state_var) // equals 0.75 + 0.5 * number of ticks
```

## `system'

In the system section, time *doesn't exist*. Think of it as an architectural plan of the functional blocks. The fact you have access to procedural-like syntax only serves to ease the description of a large number of components. Therefore, int, float and bool variables declared in the system section do not exist anymore in the model once it is compiled. When an expression is used as input for a functional block, Chips semantics interprets this as a dataflow constantly equal to the valuation of the expression.

## deadlocks and initial values

There exist two conditions under which a Chips model execution can stop:
- the execution is externally terminated (SIGTERM signal sent to the running executable) or
- the system reaches a deadlock.

The first condition is met when you use the ctrl+c command in your terminal. The second, however, is a parameter of how the system is designed and what the `--max-ticks` option specified when compiling.
When this option is left unspecified, each functional block will simulate at most a thousand ticks.
By default, each functional block is configured to wait for all of its inputs before doing any computation. So a system comprising a single functional block will never compute anything *unless* all of its input parameters are initialized by its definition. In such case, the component will run its process *once*, then wait for new inputs.

The following model shows an example of 2 similar subsystem. One running with an initial value for one of its components, and one running without any initial value.

```c
logical Uninitialized(int data)
init{}then{
    probe(data);
}->out(data)

logical Initialized(int data = 0)
init{}then{
    probe(data);
}->out(data)

system{
    Uninitialized u;
    Initialized i;

    i.data(u.out);
    u.data(i.out);

    Uninitialized u2;
    Uninitialized u3;

    u2.data(u3.out);
    u3.data(u2.out);

}
```

When simulating the execution of such model, only the sub-system composed of `u` and `i` should act because the presence of an initial value starts the whole chain reaction between the two components. Components `u2` and `u3` stand still as they both wait for an input before computing anything.
This is why, when compiling and running this system, only `u` and `i` have a column generated in the `.table.csv` file produced by the execution.


## Restarting a block with `reset()`

A block can bring itself back to its initial state by calling `reset();` in its `then` section. At the end of that tick, it sends its outputs as usual, then starts over as if the model had just been launched: tick `0`, default parameter values, and a new run of its `init` section.

```c
logical Counter()
init {
    int count = 0;
} then {
    count = count + 1;
    probe(count);
    if (count == 3) {
        reset();
    }
} -> value(count)
```

`Counter` counts `1, 2, 3`, then resets and counts `1, 2, 3` again, forever: its tick never gets past `3`, so `--max-ticks` never stops it. Since the `init` section runs again, `count` is set back to `0` by it; the same would happen to a variable used to remember that the block has already been reset.

The probes of `Counter` write to a new file after each reset, with the suffix `_reset1`, `_reset2`, ... added to the instance name.

See also: [Execution model](../reference/execution-model.md).
