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
| Reserved, currently unused | `as`, `by`, `using` |

Function names (`min`, `range`, `isFresh`, ...) are not keywords: they are ordinary identifiers that the compiler recognizes in function calls.

## Identifiers

An identifier starts with a letter and continues with letters, digits and underscores: `[a-zA-Z][a-zA-Z0-9_]*`. Identifiers are case-sensitive. An identifier cannot start with an underscore.

The C++ generator adds suffixes to the names it emits: `_in` for parameters, `_inner` for variables declared in `init`, `_ctx` for contextuals, `_out` for outputs, and `_acc` / `_up` for the channels of collective operations. It also uses names starting with `chips_`. To avoid clashes in the generated code:

- do not give a variable a name that ends with one of these suffixes (for example `x_in` when `x` is a parameter);
- do not start names with `chips_`;
- do not name a variable declared in a `then` section, a loop or an `if` body after a C++ keyword (`class`, `new`, `delete`, ...): these variables are emitted without suffix, so `int class = 1;` passes the Chips checks and fails when the C++ code is compiled.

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
