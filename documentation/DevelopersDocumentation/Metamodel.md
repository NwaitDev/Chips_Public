# The Chips metamodel

`metamodels/chips1.1.ecore` is the contract between chipsparser, which writes models that conform to it, and `chips2bip.atl`, which reads them.

TODO: why the metamodel exists, and how it relates to the grammar and the AST.

## Packages

TODO: the main packages and what each contains:

| Package | Contents |
| --- | --- |
| TODO (definitions) | TODO |
| `rvalues::dataflow` | TODO |
| `rvalues::collective` | TODO |
| TODO (system) | TODO |

## Main classes

TODO: for each important class, its role, its attributes and references, and the Chips construct it represents.

## Typing

TODO: how types are encoded in the metamodel (one class per type, e.g. `system_int_rvalue`, `direct_float`, `eq_int`).

## Changing the metamodel

TODO: the steps to follow when adding or changing a class (edit in Eclipse, update `ChipsToXmiWriter`, update the ATL rules, validate with `xmi_validator.py`).

See also: [Chips Parser](./ParserDoc.md), [Chips2Bip Transformations](./Chips2BipTransfoDoc.md).
