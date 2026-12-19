# pragma.obj: status

`src/c1/pragma.cpp` holds all 2 functions of c1.dll's pragma.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/pragma.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a53600 | 167 | diff (185 diff  aligned 160) | ?PstatGetStatus@@YIKXZ |
| 10a536b0 | 114 | diff (104 diff  aligned 125) | ?PstatSetFlags@@YIXK@Z |

## Notes

The flag-pointer table PstatFlagPtrs (30 pointers at 0x10a89850) is data; the original unrolls the loops by 6.
