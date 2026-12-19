# alloc.obj: status

`src/c1/alloc.cpp` holds all 1 functions of c1.dll's alloc.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**1 of 1 written and compiling; 1 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/alloc.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a50320 | 77 | MATCH | ?pstrdup@@YIPADPADW4lifetime_e@@@Z |

## Notes

None.
