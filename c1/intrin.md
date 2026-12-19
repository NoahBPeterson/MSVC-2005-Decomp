# intrin.obj: status

`src/c1/intrin.cpp` is a first-draft decompilation of c1.dll's intrin.obj: intrinsic function recognition and the intrinsic tables.

**9 of 9 functions written and compiling; 0 of 9 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/intrin.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a2bb10 | 217 | diff | aligned 325 |
| 10a2bbf0 | 724 | diff | aligned 561 |
| 10a2bed0 | 135 | diff | aligned 99 |
| 10a2bf60 | 94 | diff | aligned 111 |
| 10a2bfc0 | 294 | diff | aligned 424 |
| 10a2c0f0 | 166 | diff | aligned 63 |
| 10a2c1a0 | 248 | diff | aligned 133 |
| 10a2c2a0 | 49 | diff | aligned 8 |
| 10a2c2e0 | 91 | diff | aligned 31 |
