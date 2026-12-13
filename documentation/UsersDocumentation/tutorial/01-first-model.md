# 1. A first model

Chips is a synchronous language: its models process information much like an industrial production line.

Every function keeps processing as long as it receives new data. Unlike in general-purpose languages, a variable declared in Chips is a *dataflow*: Chips is all about manipulating dataflows. To combine several dataflows, or to turn one dataflow into another, you need to define a function.

In Chips, each function is therefore just like a machine that consumes elements to produce new ones. The input signature of a function declares what are the ingredients needed for it to produce its output elements. Since functions consume sequences of elements, they also feature an internal clock which ```ticks``` every time they produce a new set of outputs. More details to be found about this behavior in [Thinking in ticks](02-thinking-in-ticks.md).

To define a model, Chips requires to define :
- the set of type of functions (also called *functional blocks*) that one wants to build a model with, and
- the architecture of the model (the *system* section), which constists in the arrangement of functional blocks feeding each others with dataflows.


## Defining a logical function type

A logical function type definition has a name, input parameters, an `init` section, a `then` section and outputs:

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
-> anOutputDataflowName(/* expression defining an output dataflow */)
// any number of outputs can be defined
-> lastOutputDataflowName(/* expression defining an output dataflow */)
```

For instance, functions computing mathematical operations on signals can be defined as:

```c
logical square(float x) init {} then {} -> result(x*x)
// or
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

Write this program into a file which uses the ```.chips``` extension. You can then compile that program by running
```bash
chipsc <modelname>.chips
```
The compiler then produces a folder defaultly named ```CHIPS_GENERATED``` containing every artifact needed to produce an executable and runs that executable (```CHIPS_GENERATED/output/build/system```).
To stop the compilation of the model at a precise stage, define a precise number of simulation ticks, or get metrics about the models produced, see the output of ```chipsc -h```.
If your file defines functional blocks or collective operations that the system section never uses, add the ```--prune``` option: they are then removed from the BIP model before it is compiled, which shortens the compilation.

## Reading the results

When running a chips model that was compiled with ```chipsc```, what you are actually running is a simulation of the BIP model resulting of the interpretation of the Chips semantics. BIP models output their simulation results in the form of an execution trace that is written in the file ```CHIPS_GENERATED/SystemTrace.log```. However, these file are not very convenient to read. If you need to track the value of a specific dataflow in your model, you can use the ```probe(<chips expr>)``` statement. Doing so, you make the executable generate a csv file containing all the successive values of the expression passed as parameter. These csv files can then be found next to the ```system``` executable once it was run. If the program was compiled and run by ```chipsc``` with the ```--plot``` option, curves drawn by the tracked expression printed into a pdf file.

See also: [Functional blocks](../reference/functions.md), [System section](../reference/system.md), [Statements: probe](../reference/statements.md).
