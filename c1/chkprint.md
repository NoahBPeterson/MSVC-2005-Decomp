# chkprint.obj: status

`src/c1/chkprint.cpp` holds all 2 functions of c1.dll's chkprint.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/chkprint.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a627e0 | 498 | diff (353 diff  aligned 224) | ?ParsePrintf@@YIXPADPAGPAUs_tree@@@Z |
| 10a629e0 | 647 | diff (266 diff  aligned 482) | ?CheckPrintf@@YIXPAUId_t@@PAUs_tree@@@Z |

## Notes

ParsePrintf's first parameter is typed `char*` by the PDB name but the code walks it as the argument-node list (eax); the third is passed Id_t+4. The format-table static of CheckPrintf is a function-local static (guard bit at 0x10abec28).
