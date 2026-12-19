# utf8.obj: status

`src/c1/utf8.cpp` is a first-draft decompilation of c1.dll's utf8.obj: UTF-8 <-> UTF-16 conversion helpers (C, extern "C" fastcall).

**4 of 4 functions written and compiling; 0 of 4 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/utf8.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a19c70 | 399 | diff | aligned 384 |
| 10a19e00 | 932 | diff | aligned 948 |
| 10a1a1b0 | 123 | diff | aligned 133 |
| 10a1a230 | 129 | diff | aligned 92 |
