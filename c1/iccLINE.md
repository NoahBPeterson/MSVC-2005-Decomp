# iccLINE.obj: status

`src/c1/iccLINE.cpp` holds all 2 functions of c1.dll's iccLINE.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/iccLINE.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a62630 | 191 | diff (89 diff  aligned 103) | ?szCanExpand__LINE__@@YIPADXZ |
| 10a626f0 | 227 | diff (125 diff  aligned 112) | ?emit__LINE__Var@@YIXXZ |

## Notes

Two more statics of this obj (0x10a62340, 436 bytes and 0x10a62500, 295 bytes) have no PDB names and are not in the function list; declared as externs, NOT written.
