# loops.obj: status

`src/c1/loops.cpp` holds all 2 functions of c1.dll's loops.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/loops.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a2e030 | 322 | diff (141 diff  aligned 156) | ?loop_start@@YIXPAUs_tree@@00_N@Z |
| 10a2e180 | 140 | diff (44 diff  aligned 117) | ?loop_end@@YIXXZ |

## Notes

Fourth parameter of loop_start is dead (LTCG removed it); the second is the for-loop step tree.
