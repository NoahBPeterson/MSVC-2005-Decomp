# chksum.obj: status

`src/c1/chksum.cpp` holds all 1 functions of c1.dll's chksum.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**1 of 1 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/chksum.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a1cf70 | 326 | diff (122 diff  aligned 161) | ?InitCrc@@YIXXZ |

## Notes

The tap table crcTaps at 0x10a7cbb0 is data; crcTea/Th/Tl are the tables at 0x10aa4600/4700/4800.
