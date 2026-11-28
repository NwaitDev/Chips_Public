# Development setup

This page explains how to build each part of the compiler from source and rebuild it after a change. For a user installation, see the [root README](../../README.md).

## Requirements

TODO: tools and minimum versions needed to develop (g++ with C++17, CMake, make, ANT, Java version for EMFTVM, Python 3 and its packages for the post-processing tools, ANTLR4 version).

## Environment

TODO: what `setenv.sh` defines (`CHIPS_PATH`, `BIPC_PATH`, `PATH`) and when it must be sourced.

## Building each stage

TODO: the command to build each program, and where its binary lands:

| Program | Folder | Build command | Output |
| --- | --- | --- | --- |
| chipsparser | `FullCompileChain/Chips2XmiParser` | TODO | TODO |
| Chips2Cpp | `FullCompileChain/Chips2Cpp` | TODO | TODO |
| ATL transformation | `FullCompileChain/ChipsModel2BipModel` | TODO | TODO |
| bipc | `FullCompileChain/BipCompiler` | TODO | TODO |

## Regenerating the ANTLR sources

TODO: how to regenerate `ChipsParser`, `ChipsLexer` and `ChipsBaseVisitor` for both chipsparser and Chips2Cpp after a change to `Chips.g4`.

## Editing the metamodels

TODO: setting up Eclipse to edit `chips1.1.ecore`, and which plugins are needed.

## Rebuilding after a change

TODO: which programs to rebuild for each kind of change (grammar, type checker, ATL, Chips2Cpp, runtime header).
