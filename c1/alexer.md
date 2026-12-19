# alexer.obj: status

`src/c1/alexer.cpp` is a first-draft decompilation of c1.dll's alexer.obj: the inline-assembler lexer: tokens, register/opcode lookup, comments and end of line.

**6 of 6 functions written and compiling; 0 of 6 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/alexer.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a68fa0 | 351 | diff | aligned 231 |
| 10a69100 | 443 | diff | aligned 533 |
| 10a692c0 | 135 | diff | aligned 56 |
| 10a69350 | 135 | diff | aligned 56 |
| 10a693e0 | 154 | diff | aligned 145 |
| 10a69480 | 113 | diff | aligned 42 |
