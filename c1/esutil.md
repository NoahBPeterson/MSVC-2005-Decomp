# esutil.obj: status

`src/c1/esutil.cpp` is a first-draft decompilation of c1.dll's esutil.obj: the in-memory file (memfile_t) used for IL/PCH output, and struct member layout (alignment, bit fields, member_insert).

**13 of 13 functions written and compiling; 1 of 13 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/esutil.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a269f0 | 146 | diff | aligned 113 |
| 10a26a90 | 56 | MATCH | ?mffree@@YIXPAPAUmemfile_t@@@Z |
| 10a26ad0 | 159 | diff | aligned 23 |
| 10a26b70 | 175 | diff | aligned 326 |
| 10a26c20 | 255 | diff | aligned 234 |
| 10a26d20 | 121 | diff | aligned 52 |
| 10a26da0 | 239 | diff | aligned 67 |
| 10a26e90 | 102 | diff | aligned 72 |
| 10a26f00 | 76 | diff | aligned 74 |
| 10a26f50 | 343 | diff | aligned 250 |
| 10a270b0 | 153 | diff | aligned 125 |
| 10a27150 | 96 | diff | aligned 70 |
| 10a271b0 | 64 | diff | aligned 59 |
