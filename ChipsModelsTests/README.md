# Deploying tests for a chips model

To test a chips component's / set of component's behavior, one needs to know what are the output dataflows expected when using a given set of input dataflows.

## The naive way

One fastidious way to proceed such tests is to:

- design a component that produces the exact input sequence for the component under test to be fed with,
- and design a component that consume the exact output sequence that the component under test should produce.

Though, this requires to write a chips model for each test to run. And you would still not be sure that these files contain no bugs.

## The smarter way

If the input test sequences and the expected output test sequences are the only things you need to toy with, this folder contains a python script that allows you to use such input files as a replacement for a component input, and automatically compare its outputs with those expected.

Let's describe here the test method on an example. 
Assume you want to test a system of components made up of a Sender function broadcasting its data to 4 Receivers functions, all instantiated on different computers in a network. Your system input is a sequence of boolean corresponding to the input parameter of the sender, and the output sequences are the output parameters of all the instances of receivers.

```chips
logical Sender(bool has_message) 
init {
    int message;
    int ticks = 0;
} then {
    if(ticks==3){
        message = 42;
    }else{
        message = 0;
    }
    ticks = ticks +1;
} -> communication(message)

logical Receivers(int data)
init{
    bool has_message = false;
} then {

    if (is_fresh(data)){
        if (data != 0){
            has_message = true;
        }
    } else {
        has_message = false;
    }
} -> thedata(data) -> thehas_message(has_message)

object Computers with {
    USB port1;
    USB port2;
    USB port3;
}

spread (int to_be_broadcasted = input) broadcast 
among Computers {
    int comm;
    if(to_be_broadcasted == 0){
        comm = stop;
    } else {
        comm = to_be_broadcasted;
    }
} 
->@(comm)
->default(comm)

system {
    int nb_computers = 5;
    int nb_receivers = nb_computers - 1;
    Computers [nb_computers] cpt;
    Sender sender;
    Receivers[nb_receivers] receivers;
    
    cpt[0].port1(cpt[1].port1); // warning, connections are oriented
    cpt[3].port2(cpt[1].port2);
    cpt[1].port3(cpt[2].port3);
    cpt[2].port2(cpt[4].port2);


    for i in range(nb_receivers){
        link receivers[i] to cpt[i];
        receivers[i].data((broadcast) sender.communication);
    }
    link sender to cpt[nb_computers - 1];
}
```
(this set of component is not compilable in this state because nothing is producing the system's input, and nothing is consuming the system's outputs)

For each parameter that has a specified input sequence to test, remove that parameter declaration, and instead, declare it at the beginning of the `then` section of the component. Finally, assign to it the `.csv` input using the `fromfile` statement with the "TIMED" mode.

```chips
logical Sender(bool has_message) 
init {
    int message;
    int ticks = 0;
} then {
    if(ticks==3){
        message = 42;
    }else{
        message = 0;
    }
    ticks = ticks +1;
} -> communication(message)

// now becomes:

logical Sender() 
init {
    int message;
    int ticks = 0;
} then {
    bool has_message;
    has_message = fromfile("testfile","TIMED");
    if(ticks==3){
        message = 42;
    }else{
        message = 0;
    }
    ticks = ticks +1;
} -> communication(message)
```

Symmetrically, we use the probe statement instead of the output declarations for the Receivers components:

```chips
logical Receivers(int data)
init{
    bool has_message = false;
} then {

    if (is_fresh(data)){
        if (data != 0){
            has_message = true;
        }
    } else {
        has_message = false;
    }
} -> thedata(data) -> thehas_message(has_message)

// now becomes

logical Receivers(int data)
init{
    bool has_message = false;
} then {

    if (is_fresh(data)){
        if (data != 0){
            has_message = true;
        }
    } else {
        has_message = false;
    }
    probe(data);
    probe(has_message);
}
```

Test files should be formatted with the chips "TIMED" format of .csv files (i.e. first column being the tick and the second column being the value).
The path written in the `fromfile` statement does not matter: for each test, the script makes a temporary copy of the model in which every `fromfile` path is replaced by the matching input file of that test, relative to the `.chips` file.

## File architecture

Files should be stored in the following file architecture, next to the `.chips` file under test:

```
broadcast.chips
INPUT/
    test1/
        L7C5.csv
    test2/
        L7C5.csv
OUTPUT/
    test1/
        receivers_0/
            L28C5.csv
            L29C5.csv
        receivers_1/
            L28C5.csv
            L29C5.csv
        receivers_2/
            ...
        receivers_3/
            ...
    test2/
        ...
```

- Each sub-folder of `INPUT/` is one test, and its name is the test name. The same name is used in `OUTPUT/`.
- Input files: one file per `fromfile` statement, named `LnCm.csv`, where `n` is the line number and `m` the column number of the statement containing the `fromfile`. Lines and columns start at 1, and the column is the one of the first character of the statement (in `broadcast.chips`, `has_message = fromfile(...)` starts at line 7, column 5, hence `L7C5.csv`).
- Expected output files: one file per `probe` statement and per component instance, named `LnCm.csv` with the line and column of the `probe` statement, and stored in `OUTPUT/<test>/<component>/`.
- Component folder names are the instance names from the `system` section. For an element of an array, the index is appended with an underscore: `receivers[2]` becomes `receivers_2`. For several dimensions, each index is appended in turn: `grid[1][3]` becomes `grid_1_3`.

The line and column numbers used in this example refer to the `broadcast.chips` file provided in this folder, not to the code snippets above.

If you edit the `.chips` file, the line and column numbers of the `fromfile` and `probe` statements may change: rename the test files accordingly.

## Running the tests

Lastly, run the `run_chips_tests.py` script on the file you need to test:

```
python3 run_chips_tests.py broadcast.chips
```

This runs every test found in `INPUT/`. To run only some of them, give their names:

```
python3 run_chips_tests.py broadcast.chips test1 test2
```

Options:

| Option | Default | Description |
|---|---|---|
| `--chipsc PATH` | `chipsc` | Compiler to use |
| `--recap PATH` | `<model>_test_recap.txt` | Where to write the recap file |

For each test, the script:

1. writes a temporary copy of the model (`broadcast__chipstest.chips`) pointing to the test's input files,
2. runs `chipsc broadcast__chipstest.chips --max-ticks <n>`, where `n` is the number of lines in the input files (the longest one if they differ, with a warning),
3. compares the generated probe files with the expected ones,
4. deletes the temporary copy.

The output of `chipsc` is printed as it runs. The probe files of the last test run are kept in `CHIPS_GENERATED/broadcast.probes/`.

## Reading the results

A test passes only if every expected file matches its generated probe exactly: same number of rows, same values on every row (spaces around values and trailing blank lines are ignored). A test fails if:

- an input file or the `OUTPUT/<test>` folder is missing,
- `chipsc` returns an error, or no probe folder is produced,
- an expected file has no matching probe,
- a probe has no matching expected file,
- a file differs (the first differing row is reported) or has a different number of rows.

Each test prints `[PASS]` or `[FAIL]`, followed by its errors. At the end, a recap of all the results is written to `broadcast_test_recap.txt`, and the script exits with code 1 if any test failed, 0 otherwise.

## On testing time

The current version of the test script modifies the `.chips` sources. Therefore, the whole compilation pipeline has to run again for each test, including the BIP->C++ code generation, which induces a loooong compile time. This can be reduced in two ways :

- with some compiler optimization (e.g. not compiling irrelevant buffer components and datatypes)
- with some analyze of the cpp code produced to modify the cpp sources instead of the Chips ones.