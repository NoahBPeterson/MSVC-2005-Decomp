# io.obj: status

`src/c1/io.cpp` holds all 2 functions of c1.dll's io.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 1 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/io.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a53530 | 57 | diff (43 diff  aligned 52) | ?fzswrite@@YIXPADPAU_iobuf@@@Z |
| 10a53570 | 143 | MATCH | ?werr@@YIXPAU_iobuf@@@Z |

## Notes

None.
