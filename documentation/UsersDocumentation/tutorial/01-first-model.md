# 1. A first model

Chips is a synchronous language: its models process information much like an industrial production line.

Every function keeps processing as long as it receives new data. Unlike in general-purpose languages, a variable declared in Chips is a *dataflow*: Chips is all about manipulating dataflows. To combine several dataflows, or to turn one dataflow into another, you define a function.

TODO: link this metaphor to the precise definition of a tick in [Thinking in ticks](02-thinking-in-ticks.md).

## Defining a logical function

A logical function has a name, input parameters, an `init` section, a `then` section and outputs:

```c
logical myFunctionName( /* input parameter declarations, comma separated */ )
init {
  // initialization statements
  // every dataflow declared in this scope
  // is part of the function's inner state
}
then {
  // update statements for the inner
  // state variables of the function
}
-> anOutputDataflowName(/* expression defining the output dataflow (can use the inner state) */)
// any number of outputs can be defined
-> lastOutputDataflowName(/* expression defining the output dataflow */)
```

For instance, functions computing mathematical operations on signals can be defined as:

```c
logical square(float x) init {} then {} -> result(x*x)

logical integral(float x, float dt)
init {
  float sum = 0.0;
}
then {
  sum = sum + x*dt;
}
-> result(sum)
```

## Writing a system

A system section must be written at the end of every Chips file you want to compile. The following system computes the integral of a quantity that grows with the square of the elapsed time, assuming the `integral` and `square` definitions above:

```c
// ... previous definitions ...

// component that consumes a float and writes the received dataflow to a CSV file
logical printer(float data) init {} then {probe(data);}

system {

  // a dataflow variable
  float dt = 0.001;

  // the components that will run the processes
  integral time;
  square quantity;
  integral integrator;
  printer p;

  // dataflow expressions can feed functional block inputs
  time.x(1.0);

  // an expression feeding an input is evaluated only once, at compile time
  time.dt(dt);
  integrator.dt(dt);

  // functional block outputs can also feed functional block inputs
  quantity.x(time.result);
  integrator.x(quantity.result);
  p.data(integrator.result);
}
```

## Compiling and running

TODO: the `chipsc` command for this example, where the generated files go, how to run the executable.

## Reading the results

TODO: where the probe CSV is written, its columns (`instance,ticks,location,expression,value`), and how to use `probe2table.py` / `probe2plot.py`.

See also: [Functional blocks](../reference/functions.md), [System section](../reference/system.md), [Statements: probe](../reference/statements.md).
