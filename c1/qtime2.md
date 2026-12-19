# qtime2.obj: status

`src/c1/qtime2.cpp` holds all 1 functions of c1.dll's qtime2.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**1 of 1 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/qtime2.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a1cef0 | 126 | diff (47 diff  aligned 37) | @AscFtime@8 |

## Notes

AscFtime is extern "C" __fastcall with a 64-bit time argument (@AscFtime@8); the static date buffer at 0x10a8ca04 is a function-local static here.
