# function.obj: status

function.obj (0x10a28390 to 0x10a29544): call checking in the expression builder: callee lookup (funct, FindFuncSym, term_funct), the call stack s_fcstack (get_functypelist, build_arg, check_actual, call_check, cbActuals), /clr call-site tokens (callsite_token_intrinsic), and small Symbol_t/Type_t/s_tree accessors.

All 17 rows of the obj are written in `src/c1/function.cpp` (every function in address order, with `// @ 0x<va>` markers); new classes, globals and prototypes are in its "local declarations" block, to merge into the shared headers.

**6 of 17 rows MATCH** (first draft: written faithfully from the Ghidra C and the disassembly, untuned).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/function.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1function
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a28390 | 482 | diff | ?funct@@YIPAUs_tree@@VspId_t@@@Z |
| 10a28580 | 427 | diff | ?FindFuncSym@@YIPAVSymbol_t@@PAUs_tree@@@Z |
| 10a28730 | 1002 | diff | ?term_funct@@YIPAUs_tree@@PAU1@@Z |
| 10a28b20 | 104 | diff | ?get_functypelist@@YIXPBVType_t@@@Z |
| 10a28b90 | 50 | diff | ?build_arg@@YIPAUs_tree@@PAU1@0H@Z |
| 10a28bd0 | 945 | diff | ?check_actual@@YIPAUs_tree@@PAU1@H@Z |
| 10a28f90 | 135 | diff | ?cbActuals@@YIKPAUs_tree@@@Z |
| 10a29020 | 555 | diff | ?call_check@@YIPAUs_tree@@PAU1@@Z |
| 10a29250 | 490 | diff | ?callsite_token_intrinsic@@YIXPAUs_tree@@@Z |
| 10a29440 | 6 | MATCH | ?GetSymbol@WorkListUnknownFunction@@UAEPAVSymbol_t@@XZ |
| 10a29450 | 23 | MATCH | ?GetIntrinsicFlags@Symbol_t@@QBEHXZ |
| 10a29470 | 23 | MATCH | ?GetIntrinsicInfo@Symbol_t@@QBEABUsymIntrin_t@@XZ |
| 10a29490 | 32 | diff | ?TypeIsBased@s_tree@@QBE_NXZ |
| 10a294b0 | 30 | diff | ?isGenericOrUDT@Type_t@@QBE_NXZ |
| 10a294d0 | 41 | MATCH | ?isSize_t@Type_t@@QBE_NXZ |
| 10a29500 | 23 | MATCH | ?GetIntrinsicNumber@Symbol_t@@QBEHXZ |
| 10a29520 | 36 | MATCH | ?pushRefdSym@Symbol_t@@QAEXPAVWorkListItem@@W4sk_t@@@Z |

## Notes

- WorkListUnknownFunction's AddToWorkList/DoTheWork are the empty ICF alias at 0x10a22390 (written in nbrowser.cpp); here they are only declared.
- DefaultFunction (funcs.obj) is called with its two byte arguments as (cplusplus ? 0 : 2, 0); the second is a guess.
- FindFuncSym's switch is on the tree's operator (4 symbol, 0x11 comma/conditional, 0xfe call, 0x14 / 0xf2 / 0xf9 transparent); the jump table was read from the Ghidra C, not from the image.
- pIPM / pSbr virtual calls go through raw vtable slots (0x5c, 0x1c, 0x20) because those classes are not drafted here.
