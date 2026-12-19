# scratchbuf.obj: status

`src/c1/scratchbuf.cpp` holds all 3 functions of c1.dll's scratchbuf.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**3 of 3 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/scratchbuf.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a0e800 | 143 | diff (104 diff  aligned 144) | ?Create@CScratchBuffer@@QAEXII@Z |
| 10a0e890 | 89 | diff (56 diff  aligned 154) | ?CheckException@CScratchBuffer@@SI_NPAU_EXCEPTION_POINTERS@@@Z |
| 10a0e8f0 | 98 | diff (103 diff  aligned 91) | ?RecoverFromException@CScratchBuffer@@AAE_NPAE@Z |

## Notes

None.
