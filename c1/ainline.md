# ainline.obj: status

`src/c1/ainline.cpp` is a first-draft decompilation of c1.dll's ainline.obj: the inline assembler driver: operand/instruction state, PTR/LENGTH/TYPE operators, symbol search, diagnostics.

**14 of 14 functions written and compiling; 3 of 14 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/ainline.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a69500 | 135 | diff | aligned 24 |
| 10a69590 | 78 | diff | aligned 22 |
| 10a695e0 | 43 | MATCH | ?SetOpcodes@@YIXF@Z |
| 10a69610 | 126 | diff | aligned 31 |
| 10a69690 | 81 | diff | aligned 5 |
| 10a696f0 | 61 | diff | aligned 42 |
| 10a69730 | 46 | diff | aligned 21 |
| 10a69760 | 100 | MATCH | ?AsmSetSize@@YIEJ@Z |
| 10a697d0 | 552 | diff | aligned 520 |
| 10a69a00 | 210 | diff | aligned 130 |
| 10a69ae0 | 26 | MATCH | ?AsmContext@@YIHXZ |
| 10a69b00 | 184 | diff | aligned 36 |
| 10a69bc0 | 64 | diff | aligned 50 |
| 10a69c00 | 54 | diff | aligned 66 |
