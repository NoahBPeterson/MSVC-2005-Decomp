# getflags.obj: status

`src/c1/getflags.cpp` is a first-draft decompilation of c1.dll's getflags.obj: command-line cracking (crack_cmd/substr), number parsing, and unconcat (splitting a command string into argv).

**9 of 9 functions written and compiling; 0 of 9 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/getflags.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a1c7b0 | 490 | diff | aligned 773 |
| 10a1c9a0 | 345 | diff | aligned 322 |
| 10a1cb00 | 97 | diff | aligned 81 |
| 10a1cb70 | 146 | diff | aligned 90 |
| 10a1cc10 | 98 | diff | aligned 87 |
| 10a1cd10 | 308 | diff | aligned 223 |
| 10a1ce50 | 40 | diff | aligned 8 |
| 10a1ce80 | 107 | diff | aligned 54 |
| 10a1cc80 | 139 | diff | aligned 73 |
