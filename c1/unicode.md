# unicode.obj: status

`src/c1/unicode.cpp` is a first-draft decompilation of c1.dll's unicode.obj: UCN (\\uXXXX) and UTF-8 identifier handling: validation, conversion, multibyte id buffers.

**11 of 11 functions written and compiling; 0 of 11 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/unicode.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a06080 | 414 | diff | aligned 314 |
| 10a06220 | 212 | diff | aligned 31 |
| 10a06300 | 145 | diff | aligned 66 |
| 10a063a0 | 121 | diff | aligned 54 |
| 10a06420 | 150 | diff | aligned 102 |
| 10a064c0 | 134 | diff | aligned 121 |
| 10a06550 | 826 | diff | aligned 771 |
| 10a06890 | 174 | diff | aligned 129 |
| 10a06940 | 80 | diff | aligned 17 |
| 10a06990 | 70 | diff | aligned 63 |
| 10a70490 | 10 | diff | aligned 85 |
