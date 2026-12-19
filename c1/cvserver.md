# cvserver.obj

First-draft C++ of cvserver.obj (66 rows, c1.dll 0x10a1a2c0-0x10a1c7a4), in `src/c1/cvserver.cpp`.
Status is the quick-check result of:

`python3 tools/ltcg.py c1.dll src/c1/cvserver.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal`

| VA | size | status | function |
|---|---|---|---|
| 0x10a1a2c0 | 179 | diff (176 aligned insn diffs) | ?PushTypeBuffer@CVTypeBufferStack_t@@QAE_NG@Z |
| 0x10a1a380 | 101 | diff (47 aligned insn diffs) | ?PopTypeBuffer@CVTypeBufferStack_t@@QAEXXZ |
| 0x10a1a3f0 | 187 | diff (56 aligned insn diffs) | ?CVTSInit@@YIX_N0@Z |
| 0x10a1a4b0 | 62 | MATCH | ?WriteCVProlog@@YIX_N0@Z |
| 0x10a1a4f0 | 228 | diff (197 aligned insn diffs) | ?WriteTypeServerRecord@@YIXXZ |
| 0x10a1a5e0 | 61 | diff (9 aligned insn diffs) | ?CVTSEnd@@YIXXZ |
| 0x10a1a620 | 58 | MATCH | ?CVSetSymContext@@YIXPAVSymbol_t@@@Z |
| 0x10a1a660 | 505 | diff (498 aligned insn diffs) | ?TiForBuf@@YIKG@Z |
| 0x10a1a860 | 84 | diff (5 aligned insn diffs) | ?TiForType@@YIKPBVType_t@@@Z |
| 0x10a1a8c0 | 98 | diff (65 aligned insn diffs) | ?TiForIndirType@@YIKPBVType_t@@@Z |
| 0x10a1a930 | 120 | diff (99 aligned insn diffs) | ?TiForPrimitiveIndir@@YIKPBVType_t@@@Z |
| 0x10a1a9b0 | 144 | diff (64 aligned insn diffs) | ?TiForPartialPrimitiveBtype@@YIKG@Z |
| 0x10a1aa40 | 332 | diff (438 aligned insn diffs) | ?TiForPtrType@@YIKPBVType_t@@K@Z |
| 0x10a1ab90 | 115 | diff (191 aligned insn diffs) | ?TiForArrayType@@YIKPBVType_t@@K@Z |
| 0x10a1ac10 | 168 | diff (97 aligned insn diffs) | ?TiForFuncType@@YIKPBVType_t@@K@Z |
| 0x10a1acc0 | 197 | diff (77 aligned insn diffs) | ?TiForFuncArgs@@YIKPAUs_flist@@@Z |
| 0x10a1ad90 | 183 | diff (167 aligned insn diffs) | ?TiForConstVolType@@YIKPBVType_t@@@Z |
| 0x10a1ae50 | 110 | diff (34 aligned insn diffs) | ?TiForPrimitiveType@@YIKPBVType_t@@@Z |
| 0x10a1aec0 | 175 | diff (82 aligned insn diffs) | ?TiForEnumDecl@@YIKPAVSymbol_t@@@Z |
| 0x10a1af70 | 205 | diff (97 aligned insn diffs) | ?TiForEnumDefn@@YIKPAVSymbol_t@@@Z |
| 0x10a1b040 | 176 | diff (106 aligned insn diffs) | ?SortedEnumFlist@@YIPAPAVSymbol_t@@PAV1@AAIW4lifetime_e@@@Z |
| 0x10a1b0f0 | 192 | diff (163 aligned insn diffs) | ?FinishFieldList@@YIKG@Z |
| 0x10a1b1b0 | 521 | diff (516 aligned insn diffs) | ?TiForEnumFlist@@YIKPAVSymbol_t@@@Z |
| 0x10a1b3c0 | 32 | MATCH | ?CmpMoe@@YAHPAPAVSymbol_t@@0@Z |
| 0x10a1b3e0 | 371 | diff (307 aligned insn diffs) | ?TiForTagDecl@@YIKPAVSymbol_t@@@Z |
| 0x10a1b560 | 543 | diff (670 aligned insn diffs) | ?TiForTagDefn@@YIKPAVSymbol_t@@@Z |
| 0x10a1b780 | 449 | diff (298 aligned insn diffs) | ?TiForMemberListPass@@YIKW4PASS@@PAVSymbol_t@@PAIPAUCV_prop_t@@@Z |
| 0x10a1b950 | 300 | diff (187 aligned insn diffs) | ?CbInsertDataMember@@YIGW4PASS@@PAVSymbol_t@@PAUlfMember@@@Z |
| 0x10a1ba80 | 92 | diff (91 aligned insn diffs) | ?CbInsertTagName@@YIGPADPAVSymbol_t@@@Z |
| 0x10a1bae0 | 85 | diff (93 aligned insn diffs) | ?CbInsertNumeric@@YIGPAD_J@Z |
| 0x10a1bb40 | 160 | diff (201 aligned insn diffs) | ?CbInsertSigned@@YIGPAD_J@Z |
| 0x10a1bbe0 | 87 | diff (115 aligned insn diffs) | ?CbInsertUnsigned@@YIGPAD_K@Z |
| 0x10a1bc40 | 74 | diff (51 aligned insn diffs) | ?CbInsertString@@YIGPAD0@Z |
| 0x10a1bc90 | 211 | diff (204 aligned insn diffs) | ?CbInsertSymbol@@YIGPADPAVSymbol_t@@@Z |
| 0x10a1bd70 | 27 | diff (20 aligned insn diffs) | ?CVAssignTagTi@@YIKPAVSymbol_t@@@Z |
| 0x10a1bd90 | 107 | diff (131 aligned insn diffs) | ?CVEmitUsePch@@YIXPAD@Z |
| 0x10a1be00 | 67 | diff (16 aligned insn diffs) | ?CVEmitEndPch@@YIXXZ |
| 0x10a1be50 | 86 | diff (99 aligned insn diffs) | ?EmitTypeRecord@@YIXG@Z |
| 0x10a1beb0 | 104 | diff (114 aligned insn diffs) | ?CvPdbName@@YIGPADPBD@Z |
| 0x10a1bf20 | 669 | diff (637 aligned insn diffs) | ?WriteTypesToInil@@YAXW4INIT_TYPE@@ZZ |
| 0x10a1c2e0 | 27 | MATCH | ??1length_error@std@@UAE@XZ |
| 0x10a1c300 | 14 | MATCH | ?what@logic_error@std@@UBEPBDXZ |
| 0x10a1c360 | 47 | MATCH | ??0length_error@std@@QAE@ABV01@@Z |
| 0x10a1c390 | 41 | MATCH | ??0logic_error@std@@QAE@ABV01@@Z |
| 0x10a1c3c0 | 49 | diff (6 aligned insn diffs) | ??_Elength_error@std@@UAEPAXI@Z |
| 0x10a1c440 | 102 | diff (28 aligned insn diffs) | ?loshwrite@ILSink@@QAEXJ@Z |
| 0x10a1c4b0 | 59 | diff (28 aligned insn diffs) | ?chwrite@ILSink@@QAEXE@Z |
| 0x10a1c4f0 | 125 | diff (73 aligned insn diffs) | ?lswrite@ILSink@@QAEXGPAE@Z |
| 0x10a1c570 | 82 | diff (24 aligned insn diffs) | ?lowrite@ILSink@@QAEXJ@Z |
| 0x10a1c5d0 | 4 | MATCH | ?MemberList@TagSLSymbolBucket_t@@QBEPAUSLSymbolList_t@@XZ |
| 0x10a1c5e0 | 107 | diff (53 aligned insn diffs) | ?AddToWorkList@WorkList_t@@SIXPAVSymbol_t@@@Z |
| 0x10a1c650 | 4 | MATCH | ?GetSymbol@WorkListSymbol@@UAEPAVSymbol_t@@XZ |
| 0x10a1c660 | 22 | diff (20 aligned insn diffs) | ?MightAddToWorkList@WorkList_t@@SI_NPAVSymbol_t@@@Z |
| 0x10a1c680 | 19 | diff (21 aligned insn diffs) | ?IsUnnamedTag@@YI_NPAVSymbol_t@@@Z |
| 0x10a1c6a0 | 50 | diff (18 aligned insn diffs) | ?isWchar_t@Type_t@@QBE_NXZ |
| 0x10a1c6e0 | 40 | MATCH | ?isHRESULT@Type_t@@QBE_NXZ |
| 0x10a1c710 | 34 | diff (21 aligned insn diffs) | ?isSinglePointerToData@Type_t@@QBE_NXZ |
| 0x10a1c740 | 101 | MATCH | ?QueryPDBName@PDBManager_t@@QBEPADQAD@Z |
| 0x10a61970 | 684 | diff (680 aligned insn diffs) | ?erase@?$list@PAVCVTypeBuffer_t@@V?$STLAlloc_t@PAVCVTypeBuffer_t@@$00@stl@@@std@@QAE?AV?$_Iterator@$00@12@V312@@Z |
| 0x10a61dc0 | 515 | diff (521 aligned insn diffs) | ?_Insert@?$list@PAVCVTypeBuffer_t@@V?$STLAlloc_t@PAVCVTypeBuffer_t@@$00@stl@@@std@@QAEXV?$_Iterator@$00@12@ABQAVCVTypeBuffer_t@@@Z |
| 0x10a1c1c0, 0x10a1c240 | | written inline (std::list::_Buynode, two overloads, inside the local `std::list` mimic); no separate row | |
| 0x10a1c310, 0x10a1c400 | 69, 61 | marked in cvserver.cpp; the std `_Doraise` inlines come from the stdexcept header, no hand-written body | length_error / logic_error::_Doraise |
| 0x10a6e010, 0x10a6e030 | 27 | marked only (compiler `__ehhandler` stubs: mov eax, xdata; jmp __CxxFrameHandler3) | |
| 0x10a1c3c0 | 49 | diff: ICF of six deleting destructors; only some bound | |

Notes: the real `<list>` is not used, because the stand-in callers cast `erase()`'s iterator to a pointer; `cvserver.cpp` has a minimal
`std::list` with the same names and layout (including `_Iterator<1>` and `operator void*`). The `_Insert` / `erase` rows (0x10a61dc0 / 0x10a61970)
are diffs only because the mimic is simpler than Dinkumware's. The `Symbol_t`, `Type_t` and `Id_t` field layouts are guesses from usage.
`WriteTypesToInil` format letters are decoded from the jump table. Static helpers FinishFieldList, EmitTypeRecord and CvPdbName have names of our own.
