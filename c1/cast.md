# cast.obj: status

`src/c1/cast.cpp`: c1.dll's cast.obj (0x10a599e0 to 0x10a5b6b8): conversion rating (GetMemFlags, GetCVFlags, GetIndirConvFlags, GetTypeConvFlags, GetTreeConvFlags), the C cast operator (ExplicitTypeConversion), tree conversion (Convert, ConvertIndir, ChangeTreesType, ConvertConstantTree, cast_const, AddCastNode), CheckLossOfData and BuildCorLDObj. 17 named rows plus one unnamed static (0x10a5a570, `CheckShiftWidening`). First draft.

**18 of 18 written and compiling; 1 MATCH.** All classes, globals and prototypes are in the "local declarations" block at the top of `src/c1/cast.cpp` (shared header untouched); the block is to be merged into c1.h.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/cast.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1cast
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a599e0 | 63 | diff (63 B) | ?GetMemFlags@@YIHHGGPBVType_t@@@Z |
| 10a59a20 | 63 | MATCH | ?GetCVFlags@@YIHW4e_cf_t@@HGG@Z |
| 10a59a60 | 821 | diff (753 B) | ?GetIndirConvFlags@@YIHPBVType_t@@0W4e_cf_t@@@Z |
| 10a59da0 | 451 | diff (413 B) | ?GetTypeConvFlags@@YIHPBVType_t@@0W4e_cf_t@@@Z |
| 10a59f70 | 174 | diff (165 B) | ?GetTreeConvFlags@@YIHPBVType_t@@PAUs_tree@@W4e_cf_t@@@Z |
| 10a5a020 | 48 | diff (18 B) | ?ExplicitConversion@@YIPAUs_tree@@W4e_token_t@@PAVSymbol_t@@PAU1@@Z |
| 10a5a050 | 1309 | diff (1152 B) | ?ExplicitTypeConversion@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@@Z |
| 10a5a5f0 | 1347 | diff (969 B) | ?CheckLossOfData@@YIXW4e_token_t@@PAUs_tree@@PBVType_t@@@Z |
| 10a5ab40 | 115 | diff (132 B) | ?ChangeTreesType@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@@Z |
| 10a5abc0 | 595 | diff (517 B) | ?ConvertConstantTree@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@@Z |
| 10a5ae20 | 155 | diff (131 B) | ?AddCastNode@@YIPAUs_tree@@PBVType_t@@PAU1@@Z |
| 10a5aec0 | 45 | diff (31 B) | ?warning_truncate@@YIXW4e_token_t@@@Z |
| 10a5aef0 | 907 | diff (780 B) | ?cast_const@@YI_JW4e_token_t@@_JPBVType_t@@2@Z |
| 10a5b280 | 379 | diff (336 B) | ?ConvertIndir@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@@Z |
| 10a5b400 | 200 | diff (198 B) | ?Convert@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@H@Z |
| 10a5b4d0 | 373 | diff (280 B) | ?BuildCorLDObj@@YIPAUs_tree@@PAU1@@Z |
| 10a5b650 | 105 | diff (47 B) | ?addUnsigned@Type_t@@QBEPBV1@XZ |
| 10a5a570 | 124 | diff (119 B) | ?CheckShiftWidening@@YIXPAUs_tree@@PBVType_t@@@Z |

## Notes

- Ghidra's parameter names are scrambled by the custom conventions; the semantics here were checked against the disassembly for GetIndirConvFlags, GetTypeConvFlags, GetTreeConvFlags, cast_const, ConvertConstantTree and BuildCorLDObj. The rest follow Ghidra's structure and are less certain.
- ConvertIndir: one `FSameBT` call is replaced by a `ConvertConstantTree` call in our branch structure (scorer: 'wrong callee'): the branch nesting needs another look.
- Unsure: which Type_t `this` the isSize_t calls in CheckLossOfData use; the unused-pointer `this` passed to MetaDataEmitter's two methods in BuildCorLDObj (the original passes the type).
- Unnamed globals are declared with our names (g_f64 0x10a8bc88, g_typeVoid 0x10a8a5c0, g_typeA4/A8/AC 0x10a8a5a4-ac, g_fRoundR4 0x10a8af9d, ...); PchC fields +4 (strict) and +8 (plain char unsigned) are used.

