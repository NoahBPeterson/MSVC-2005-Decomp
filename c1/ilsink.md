# ilsink.obj: status

`src/c1/ilsink.cpp` holds all 4 functions of c1.dll's ilsink.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**4 of 4 written and compiling; 2 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/ilsink.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a53730 | 241 | diff (152 diff  aligned 89) | ?fopen@ILSink@@QAEXPAD00@Z |
| 10a53830 | 62 | MATCH | ?fclose@ILSink@@QAEHXZ |
| 10a53870 | 137 | diff (49 diff  aligned 24) | ?flushFile@ILSink@@QAEXXZ |
| 10a53900 | 116 | MATCH | ?closeFile@ILSink@@QAEXXZ |

## Notes

ILSink here has its own layout (buffer start +0, cur +4); cvserver.cpp's draft of ILSink differs. fopen's UTF8ToUnicodeCch argument registers are a guess. The share mode 0x40 is _SH_DENYNO.
