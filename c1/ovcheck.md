# ovcheck.obj: status

`src/c1/ovcheck.cpp` is a first-draft decompilation of c1.dll's ovcheck.obj: constant-folding overflow checks and literal-to-real conversion warnings; Type_t::isUnsigned.

**7 of 7 functions written and compiling; 0 of 7 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/ovcheck.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a1d0c0 | 388 | diff | aligned 582 |
| 10a1d250 | 325 | diff | aligned 480 |
| 10a1d3a0 | 100 | diff | aligned 10 |
| 10a1d410 | 261 | diff | aligned 268 |
| 10a1d520 | 346 | diff | aligned 240 |
| 10a1d680 | 243 | diff | aligned 133 |
| 10a1d780 | 57 | diff | aligned 19 |
