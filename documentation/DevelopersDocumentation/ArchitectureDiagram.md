# Chips compiler architecture diagram

The toolchain is six programs chained by one bash runner:

- **chipsparser** (C++, ANTLR4): parses and type-checks Chips, writes an XMI model that conforms to `chips1.1.ecore`.
- **chips2bip.atl** (ATL on EMFTVM): transforms the Chips model into a BIP model that conforms to `BIP.ecore`.
- **BipPrune** (Java, EMF), optional: removes from the BIP model the types that the root compound does not use, when `chipsc` is called with `--prune`.
- **Chips2Cpp** (C++, ANTLR4): generates the C++ bodies of the components' functions, including `probe` statements.
- **bipc** (BIP compiler): prints the BIP model as `.bip` text, then generates a C++/CMake project from it.
- **chipsc** (bash): runs every step, keeps a log per step, runs the system and post-processes its probes.

```mermaid
flowchart TD
    chips[".chips source"]:::input -->|chipsparser| cxmi[".chips.xmi"]:::input
    cxmi -->|chips2bip.atl on EMFTVM| bxmi[".bip.xmi"]:::input
    bxmi -->|bipc --genbip| bip[".bip"]:::input
    bxmi -.->|bipprune.sh, with --prune| pxmi[".pruned.bip.xmi"]
    pxmi -.->|bipc --genbip| bip
    bip -->|bipc C++ project, CMake build| sys["system executable"]
    sys -->|run, stdout to SystemTrace.log| probe[".probes/ folder"]:::input
    probe -->|probe2table.py, probe2plot.py with --plot| res[".table.csv, probes.pdf"]
    chips -->|Chips2Cpp| cpp["bip_importable.cpp / .hpp"]
    cpp -->|compiled into the system| sys
    classDef input fill:#eee,stroke:#999
```

A `.chips` file runs the whole chain: the main column builds the BIP model, and Chips2Cpp generates the function bodies that bipc compiles into the same system. Any shaded file can be passed to `chipsc` to start from that point. With `--prune`, the dotted path replaces the direct one: `out.pruned.bip.xmi` is written next to `out.bip.xmi`, and the following stages use it.

| Stop flag | Last file produced |
| --- | --- |
| `--chips-xmi` | `.chips.xmi` |
| `--bip-xmi` | `.bip.xmi` (and `.pruned.bip.xmi` with `--prune`) |
| `--bip` | `.bip` |
| `--cpp-only` | `bip_importable.cpp / .hpp` |
| `--no-run` | system executable |

IMPORTANT: Note that the BIP compiler used is a forked version of the original BIP compiler. Its frontend package was modified so that bipc accepts XMI-serialized BIP models. The original compiler can produce such files, but cannot read and interpret them.