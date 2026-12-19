# based.obj: status

`src/c1/based.cpp` holds all 8 functions of c1.dll's based.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**8 of 8 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/based.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a21560 | 144 | diff (131 diff  aligned 91) | ?GetBasedSymbol@@YIPAVSymbol_t@@PAUId_t@@@Z |
| 10a215f0 | 74 | diff (64 diff  aligned 46) | ?BaseOf@@YIPAUs_tree@@PBVType_t@@@Z |
| 10a21640 | 268 | diff (246 diff  aligned 276) | ?ConvertToBased@@YIPAUs_tree@@PBVType_t@@PAU1@@Z |
| 10a21750 | 133 | diff (130 diff  aligned 144) | ?DeBase@@YIPAUs_tree@@PAU1@@Z |
| 10a217e0 | 99 | diff (25 diff  aligned 7) | ?IdenticalSegTrees@@YI_NPAUs_tree@@0@Z |
| 10a21850 | 37 | diff (36 diff  aligned 26) | ?TypeIsAddress@s_tree@@QBE_NXZ |
| 10a21880 | 34 | diff (34 diff  aligned 23) | ?isAddress@Type_t@@QBE_NXZ |
| 10a218b0 | 29 | diff (26 diff  aligned 19) | ?isBased@Type_t@@QBE_NXZ |

## Notes

Types are sketched locally (Type_t, s_tree); BinaryTreeLeft's tree argument is a guess.
