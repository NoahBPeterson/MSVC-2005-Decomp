# loadui.obj: status

`src/c1/loadui.cpp` is a first-draft decompilation of c1.dll's loadui.obj: loading the localized UI DLL (clui.dll) and its search path.

**3 of 3 functions written and compiling; 0 of 3 rows MATCH.** First draft: the control flow follows the Ghidra output and the disassembly, nothing was tuned for byte-matching. Calling conventions are LTCG custom ones; each function's comment names the registers that carry its arguments. Data tables the code reads are only declared `extern` with their addresses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/loadui.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a52e50 | 1315 | diff | aligned 1634 |
| 10a53380 | 217 | diff | aligned 73 |
| 10a53460 | 201 | diff | aligned 87 |
