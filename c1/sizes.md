# sizes.obj: status

`src/c1/sizes.cpp` holds all 5 functions of c1.dll's sizes.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**5 of 5 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/sizes.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a318e0 | 146 | diff (122 diff  aligned 58) | ?GiveSizeIsZeroError@@YIXPBVType_t@@@Z |
| 10a31980 | 25 | diff (1 diff  aligned 2) | ?NonZeroSizeOfType@@YIKPBVType_t@@@Z |
| 10a319a0 | 284 | diff (226 diff  aligned 156) | ?getSizeof@Type_t@@QBEKXZ |
| 10a31ac0 | 141 | diff (125 diff  aligned 61) | ?getSizeofAllocation@Type_t@@QBEKXZ |
| 10a31b50 | 79 | diff (75 diff  aligned 113) | ?IsArrayOverflow@@YI_NKI_N@Z |

## Notes

getSizeof's switch table (0x10a31aa4) has a hole at 0x104; written with __assume(0) defaults.
