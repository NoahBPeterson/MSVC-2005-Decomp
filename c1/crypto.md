# crypto.obj: status

`src/c1/crypto.cpp` holds all 2 functions of c1.dll's crypto.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/crypto.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a50260 | 86 | diff (53 diff  aligned 8) | ??0HashAPIWrapper@@QAE@E@Z |
| 10a502c0 | 93 | diff (4 diff  aligned 16) | ?GetHash@HashAPIWrapper@@QBEXPAEK@Z |

## Notes

None.
