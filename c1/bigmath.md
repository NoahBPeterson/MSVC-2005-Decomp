# bigmath.obj: status

`src/c1/bigmath.cpp` holds all 3 functions of c1.dll's bigmath.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**3 of 3 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/bigmath.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a1d840 | 124 | diff (175 diff  aligned 154) | ?_IMatoi@@YI_JPAD@Z |
| 10a1d8c0 | 60 | diff (158 diff  aligned 132) | ?_IMltoa@@YIPADAB_JPADHH@Z |
| 10a1d900 | 260 | diff (376 diff  aligned 358) | ?_IMrt_bigint@@YIHAAUs_realt@@AA_J@Z |

## Notes

Also holds the static helper IMformat at 0x10a1d7c0 (no PDB symbol; 123 bytes), written but not counted in the 3 functions.
