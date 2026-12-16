# Function map for N2O: Nitrous Oxide (PS1, SLUS-00637)

Every function we know of in the game's code, with its address range, broken out by executable section.

The code comes in three sections:

| Section | Loaded at | What it is |
|---|---|---|
| `boot` | `0x80010880` | the boot executable `SLUS_006.37` (SHA-256 `8291584bf5bce97fefd3ce858150ead2ce05f7fe8f8d17f4ef49ab23dc33bb4c`) |
| `ovl_n2o` | `0x80020800` | the first overlay |
| `ovl_new` | `0x80020800` | the second overlay; it shares the load address with `ovl_n2o`, so the same address can mean different code depending on which overlay is resident |

| File | What it is |
|---|---|
| `functions.csv` | One row per function: `section`, `address` and `end` (exclusive), `size` in bytes, `file_offset`, `name`, `in_decomp` |
| `ghidra_<section>.txt` | The same names for Ghidra's `ImportSymbolsScript.py` (`<name> <address> f`), one file per section so overlay addresses don't collide |

- `file_offset` is the offset in `SLUS_006.37` for `boot` (header included), and the offset from the section's load address for the overlays.
- `name` is the name the function has in our matched C in [`decomp/`](../); functions not matched yet, or without a proven name, are `func_<address>`.
- `in_decomp` says whether that function's matched C is in `decomp/`.

Names follow the matched C and improve as it does. Provided for interoperability and preservation only (see [`../LICENSE`](../LICENSE)); no game code or data is included.
