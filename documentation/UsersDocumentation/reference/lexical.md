# Lexical structure

## Keywords

TODO: the list of keywords, taken from [Chips.g4](../../../ChipsCompiler/FullCompileChain/Chips.g4).

## Identifiers

TODO: `[a-zA-Z][a-zA-Z0-9_]*`, and names reserved by the compiler (`_in`, `_inner`, `_ctx` suffixes).

## Comments

TODO: `//` line comments.

## Literals

TODO:
- `int`: digits only (`42`).
- `float`: dotted numbers only (`.5`, `1.`, `1.5`); no exponent.
- `bool`: `true`, `false`.
- Negative numbers are written with unary minus.
- There is no implicit conversion: `0` is not a valid `float`.
