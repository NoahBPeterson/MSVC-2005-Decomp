# funcs.obj: status

`src/c1/funcs.cpp` holds all 24 functions of c1.dll's funcs.obj (0x10a271f0 to 0x10a28390): function definitions: StartFunction/InternalStartFunction, the body open/close, K&R formals helpers.

**24 of 24 written and compiling; 2 of 24 rows MATCH.** First draft: written from Ghidra's C and the disassembly, field
names are ours; nothing is tuned. The class/struct/global/prototype declarations the module needs are in the "local
declarations" block at the top of the .cpp (to merge into c1.h; the shared headers were not touched).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/funcs.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1funcs
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a271f0 | 181 | diff (181 of 181 bytes) | ?EmitFunctionStartBrowserInfo@@YIXXZ |
| 10a272b0 | 595 | diff (576 of 595 bytes) | ?StartFunction@Declarator_t@@QAEXPAUdeclspec_t@@@Z |
| 10a27510 | 157 | diff (157 of 157 bytes) | ?InternalStartFunction@@YIPAVSymbol_t@@PAV1@@Z |
| 10a275b0 | 106 | diff (106 of 106 bytes) | ?cbFormalsOldStyle@@YIKPAVDLSymbolList_t@@@Z |
| 10a27620 | 499 | diff (501 of 499 bytes) | ?CheckFunctionParameters@@YIXPBVType_t@@PAVDLSymbolList_t@@@Z |
| 10a27820 | 414 | diff (469 of 414 bytes) | ?chk_func_body@@YIXXZ |
| 10a279c0 | 380 | diff (380 of 380 bytes) | ?InternalFunctionOpenCurly@@YIXXZ |
| 10a27b40 | 342 | diff (349 of 342 bytes) | ?InternalEndFunction@@YIXH@Z |
| 10a27ca0 | 302 | diff (308 of 302 bytes) | ?end_function@@YIXXZ |
| 10a27dd0 | 106 | diff (106 of 106 bytes) | ?TransformSymbolToFunction@Declarator_t@@QAEXXZ |
| 10a27e40 | 268 | diff (272 of 268 bytes) | ?CheckFListType@@YI?AW4FormalListKind_e@GTBFormalList@@PAVDLSymbolList_t@@@Z |
| 10a27f50 | 213 | diff (220 of 213 bytes) | ?fm_check@@YIHPBVType_t@@0@Z |
| 10a28030 | 170 | diff (174 of 170 bytes) | ?OldStyleFormal@Declarator_t@@QAEPAVSymbol_t@@PAUdeclspec_t@@@Z |
| 10a280e0 | 166 | diff (144 of 166 bytes) | ?DefaultFunction@@YIPAVSymbol_t@@VspId_t@@EEPBVType_t@@@Z |
| 10a28190 | 136 | diff (136 of 136 bytes) | ?dflt_formal@@YIPAVSymbol_t@@VspId_t@@@Z |
| 10a28220 | 31 | diff (39 of 31 bytes) | ??0?$ForwardListIterator_t@VDLSymbolBucket_t@@@@QAE@PBVDLSymbolList_t@@@Z |
| 10a28240 | 22 | diff (26 of 22 bytes) | ?Iterate@?$ForwardListIterator_t@VDLSymbolBucket_t@@@@QAE_NXZ |
| 10a28260 | 9 | diff (9 of 9 bytes) | ?EnterSymbolInGlobalScope@SymbolTableManager_t@@QBEXPAVSymbol_t@@@Z |
| 10a28270 | 41 | diff (41 of 41 bytes) | ?getModifiers@Type_t@@QBEGXZ |
| 10a282a0 | 55 | diff (55 of 55 bytes) | ?isFastcall@Type_t@@QBE_NXZ |
| 10a282e0 | 58 | diff (85 of 58 bytes) | ?updateNext@Type_t@@QBEPBV1@PBV1@@Z |
| 10a28320 | 37 | diff (37 of 37 bytes) | ?IsRealMain@Symbol_t@@QBE_NXZ |
| 10a28350 | 25 | MATCH | ?IsProcedure@Symbol_t@@QBE_NXZ |
| 10a28370 | 25 | MATCH | ?IsAnyFunction@Symbol_t@@QBE_NXZ |

## Notes

- `IsRealMain`, `chk_func_body`, `end_function`: the position-map lookup is the inline `TranslatedPos` helper.
- Declarator_t's +0x0c (GrammarTypeBuilder) and the code_seg stacks (0x10a8a530/0x10a8a540) are only partly understood.
