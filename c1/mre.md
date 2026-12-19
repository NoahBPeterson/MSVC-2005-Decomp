# mre.obj: status

`src/c1/mre.cpp` is a first-draft decompilation of c1.dll's mre.obj: MRMgr_t, the minimal-rebuild engine glue (IDB/type-server open, file enter/leave, dependency blob).

**7 of 7 functions written and compiling; 0 of 7 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/mre.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a59480 | 394 | diff | aligned 232 |
| 10a59610 | 75 | diff | aligned 53 |
| 10a59660 | 431 | diff | aligned 307 |
| 10a59810 | 69 | diff | aligned 1 |
| 10a59860 | 28 | diff | aligned 13 |
| 10a59880 | 275 | diff | aligned 235 |
| 10a599a0 | 52 | diff | aligned 6 |
