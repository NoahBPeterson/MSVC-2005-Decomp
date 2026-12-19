# fmath.obj: status

`src/c1/fmath.cpp` holds all 11 functions of c1.dll's fmath.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**11 of 11 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/fmath.cpp src/c1/probe_fmath.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a62c70 | 89 | diff (72 diff  aligned 68) | ?_FMcheck@@YAHPANFH@Z |
| 10a62cd0 | 54 | diff (89 diff  aligned 84) | __FMrt_trunc |
| 10a62d10 | 73 | diff (59 diff  aligned 62) | __FMrt_r4 |
| 10a62d60 | 7 | diff (14 diff  aligned 12) | __FMrt_r8 |
| 10a62d70 | 76 | diff (109 diff  aligned 115) | __FMneg |
| 10a62dc0 | 99 | diff (125 diff  aligned 142) | __FMadd |
| 10a62e30 | 99 | diff (125 diff  aligned 142) | __FMsub |
| 10a62ea0 | 99 | diff (125 diff  aligned 142) | __FMmul |
| 10a62f10 | 126 | diff (150 diff  aligned 180) | __FMdiv |
| 10a62f90 | 92 | diff (89 diff  aligned 106) | __FMcompare |
| 10a62ff0 | 168 | diff (129 diff  aligned 133) | __FMs_rt |

## Notes

The C-named functions (__FMadd ...) get no generated root from ltcg.py (plain names, not mangled); probe_fmath.cpp takes their addresses. Signatures are ours (const.cpp/cast.cpp declare them differently).
