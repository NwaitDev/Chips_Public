# Lexical structure

## Keywords

The following words are reserved by [Chips.g4](../../../ChipsCompiler/FullCompileChain/Chips.g4) and cannot be used as identifiers:

| Category | Keywords |
| --- | --- |
| Definitions | `logical`, `physical`, `object`, `spread`, `collect`, `among` |
| Sections | `init`, `then`, `with`, `system` (also written `SYSTEM`) |
| Types | `int`, `float`, `bool` |
| Statements | `for`, `in`, `if`, `else`, `link`, `to`, `probe`, `fromfile` |
| Nodes and physicals | `ctx`, `sensor`, `actuator` |
| Collective operations | `input`, `stop`, `default`, `@` |
| Literals | `true`, `false` |

Function names (`min`, `range`, `isFresh`, ...) are not keywords: they are ordinary identifiers that the compiler recognizes in function calls.

## Identifiers

An identifier starts with a letter and continues with letters, digits and underscores: `[a-zA-Z][a-zA-Z0-9_]*`. Identifiers are case-sensitive. An identifier cannot start with an underscore.

Any identifier that is not a keyword can be used, including names of C++ keywords (`class`, `new`), of runtime functions (`log`, `range`) and names containing underscores (`x_in`, `chips_x`). The only exception is the name of a collective operation, which cannot be a C++ keyword or a runtime function name: `'<name>' cannot name a collective operation: it is reserved in the generated C++`.

## Comments

Only line comments exist: `//` starts a comment that runs to the end of the line. There are no block comments.

## Literals

- `int`: one or more digits (`0`, `42`). There are no hexadecimal, octal or binary literals.
- `float`: a number containing a dot, with digits on at least one side: `.5`, `1.`, `1.5`. There is no exponent notation (`1e3` is invalid).
- `bool`: `true` and `false`.
- Strings (`"..."`) only exist as the two arguments of `fromfile`.

Negative numbers are written with the unary minus operator (`-3`, `-0.5`). Where it can appear is restricted by the grammar (see [Expressions](expressions.md)).

There is no implicit conversion between types: `0` is an `int` and is not a valid `float` value; write `0.0`, or use a cast.

## Whitespace

Spaces, tabs and line breaks only separate tokens. Statements end with `;`.
