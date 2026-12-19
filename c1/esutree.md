# esutree.obj: status

`src/c1/esutree.cpp` holds all 4 functions of c1.dll's esutree.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**4 of 4 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/esutree.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a265d0 | 79 | diff (13 diff  aligned 13) | ?StropStripExtract@@YIPAUs_tree@@PAU1@@Z |
| 10a26620 | 806 | diff (749 diff  aligned 788) | ?strop@@YIPAUs_tree@@W4e_token_t@@PAU1@VspId_t@@@Z |
| 10a26950 | 93 | diff (86 diff  aligned 59) | ?getTypeQualifierOfUnderlyingType@Type_t@@QBEGXZ |
| 10a269b0 | 52 | diff (50 diff  aligned 52) | ?isSingleAddress@Type_t@@QBE_NXZ |

## Notes

strop: exact tree shapes for bit-field members (BinaryTreeLeft 0xf, 0xdb) are read from the asm; argument order of BinaryTreeLeft is a guess.
