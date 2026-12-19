# p0id.obj: status

`src/c1/p0id.cpp` is a first-draft decompilation of c1.dll's p0id.obj: the identifier table: hashing, lookup and creation of Id_t records.

**8 of 8 functions written and compiling; 1 of 8 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0id.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a069e0 | 219 | diff | aligned 150 |
| 10a06ac0 | 670 | diff | aligned 818 |
| 10a06d60 | 125 | diff | aligned 116 |
| 10a06de0 | 137 | diff | aligned 107 |
| 10a06e70 | 132 | diff | aligned 109 |
| 10a06f00 | 440 | diff | aligned 215 |
| 10a070c0 | 465 | diff | aligned 325 |
| 10a704e0 | 10 | MATCH | ?ReleaseIdBuf@@YAXXZ |
