# yyaction.obj: status

`src/c1/yyaction.cpp` holds all 3 functions of c1.dll's yyaction.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**3 of 3 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/yyaction.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a218d0 | 51 | diff (35 diff  aligned 8) | ?yyDoPchXLine@@YIXXZ |
| 10a21910 | 205 | diff (111 diff  aligned 29) | ?yyDoAtEndOfAllParsing@@YIXXZ |
| 10a219e0 | 106 | diff (50 diff  aligned 46) | ?yyDoHdrstop@@YIXXZ |

## Notes

SBR/SBRDisabled sketched (slots 1 and 5 used); the stub virtuals show as unbound rows.
