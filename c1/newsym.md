# newsym.obj: status

`src/c1/newsym.cpp` holds all 2 functions of c1.dll's newsym.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**2 of 2 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/newsym.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a59240 | 477 | diff (336 diff  aligned 332) | ?GetNormalizedIdForFileName@Filename@@SIPAUId_t@@PAE@Z |
| 10a59420 | 93 | diff (79 diff  aligned 64) | ?GetPersistIdForFileName@Filename@@SIPAUId_t@@PAE@Z |

## Notes

The normalized-name cache is a DictionaryNoMoveToFront in the original; sketched as a plain chained table with FindBucket unresolved. UnicodeToUTF8Cch/FullPath declared locally.
