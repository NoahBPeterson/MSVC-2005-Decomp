# esubit.obj: status

`src/c1/esubit.cpp` holds all 3 functions of c1.dll's esubit.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**3 of 3 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/esubit.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a25300 | 56 | diff (60 diff  aligned 26) | ?CheckSizeofBitfield@@YIEPAVDeclarator_t@@_J@Z |
| 10a25340 | 680 | diff (467 diff  aligned 335) | ?def_bit_field@@YIXPAVSymbol_t@@G@Z |
| 10a255f0 | 18 | diff (18 diff  aligned 4) | ?MakeErrorSymbol@Declarator_t@@QBEPAVSymbol_t@@XZ |

## Notes

Stun_array/def_bit_field layout inferred from offsets; warning() declared with int numbers locally.
