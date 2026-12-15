# Walkthrough: adding a new language construct

To give an overview of how to make the language evolve, this document presents all the steps to go through to add a new statement part of the chips language.

A new statement touches up to six places, in the following order. Skip a step only when the construct has no effect there.

1. **Grammar** — add the rule (with a `# Label` alternative) to `Chips.g4` and regenerate the ANTLR sources for both chipsparser and Chips2Cpp.
2. **Type checking** — add `visit<Label>` to `type_checker_visitor.hpp` (and to `input_inference_visitor.hpp` for a collective form) using `expect` / `resolve_variable`.
3. **AST** — add the node class in `ast_node_definitions.*`, its alias in `meta_type_conversions.hpp` if it is typed, and `visit<Label>` in `chips_ast_builder` (call `checker.visit(ctx)` first, build with `make_node`).
4. **Metamodel + XMI** — add the EClass to `chips1.1.ecore` if the concept is new, and its serialisation to `ChipsToXmiWriter`.
5. **ATL** — add or extend the rule in `chips2bip.atl` that maps it to BIP.
6. **C++ generation** — add a `translate<Label>` branch in `CodeGenListener::translateStatementBody`; until then the generation stops with `unsupported statement in definition '<D>'`.

## Constructs handled only by Chips2Cpp

`reset` is an example of a statement that goes through every step: a grammar alternative (`StatementReset`), an AST node and a semantic check in the parser, a metamodel class (`statements.primitive.reset`), a `translateReset` branch in Chips2Cpp, and new ports, transitions and connectors in the ATL rules (see [Core automaton and reset](./Chips2BipTransfoDoc.md#core-automaton-and-reset)).

TODO: some statements, such as `fromfile`, only exist in `Chips.g4` and Chips2Cpp, and have no counterpart in the parser's AST, the metamodel or the ATL rules. Explain what chipsparser does with such a statement (ignored, rejected, type-checked?), whether this is intended, and when a new construct may skip steps 2 to 5.

## Checking the result

Check it end to end with `chipsc test.chips --chips-xmi`, then `--bip`, then a full run. Little reminder, you can use the ```probe``` statement inside function definitions of a Chips model to print the value of expressions in CSV files (one per probe statement and instance).