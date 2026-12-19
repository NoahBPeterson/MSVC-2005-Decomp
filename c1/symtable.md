# c1.dll symtable.obj

First-draft C++ in `src/c1/symtable.cpp` (51 functions). Build:

```
python3 tools/ltcg.py c1.dll src/c1/symtable.cpp --flags "/O2 /MD /Gy /Gr /TP /DC1_SKIP_LONG_NAMES" --all-internal --tag c1symtable
```

Result: 5 / 51 bound functions MATCH (FindPointerToBucket x1 for Block, GetSymbol and FindPointerToBucket for List, HasSymbols x2 ICF aliases).
`/DC1_SKIP_LONG_NAMES` is needed because tools/msvc.py crashes (Errno 36) on /EXPORT names over 255 characters. Five functions are
guarded out by it and were not link-verified (compile only in the unguarded build): `vector<MDWorkListItem*>::reserve` (0x10a57770),
`Dictionary<Symbol_t*,long,...>::ValueAtKey` (0x10a57830, also used by the work-list functions via a plain call),
`std::for_each` (0x10a57880), `std::_Uninit_copy` (0x10a578c0), and the thunk `??_9MDWorkListItem@@$BA@AE` (0x10a57940, generated from the
`&MDWorkListItem::UpdateForPchUse` member pointer). Note: with the guard on, DumpGlobalSymbols uses a plain loop instead of for_each.

Known guesses: the pool carve in the constructor goes through SAClass operator new (m_allocator is private); `vector::reserve` was
SEH-wrapped in the original (no /EH here); BlockScope::DumpSymbols's deferred-list structure and DumpSymbols for ListScope (vector element count)
are approximate; DumpGlobalSymbols's warning-level test is stubbed as `UnreferencedFuncWarningsOn()`; InSpecialScope's segment dictionary lookup is
collapsed into SetSegmentInfoForSym.

| VA | size | result | insns (ours vs orig) | function |
|---|---|---|---|---|
| 10a56130 | 96 | diff | 39 vs 43 insns | `?SearchScope@BlockScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a56190 | 89 | diff | 36 vs 37 insns | `?GetSymbol@BlockScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a561f0 | 50 | MATCH |  | `?FindPointerToBucket@BlockScope_t@SymbolTableManager_t@@UBEPAPAVSLSymbolBucket_t@@PAV3@@Z` |
| 10a56230 | 224 | diff | 81 vs 86 insns | `?AsmFindMember@BlockScope_t@SymbolTableManager_t@@UBEXPAUId_t@@AAPAVSymbol_t@@@Z` |
| 10a56310 | 147 | diff | 55 vs 74 insns | `?EnterSymbol@BlockScope_t@SymbolTableManager_t@@UAEXPAVSymbol_t@@@Z` |
| 10a563b0 | 739 | diff | 217 vs 147 insns | `?DumpSymbols@BlockScope_t@SymbolTableManager_t@@UBEXXZ` |
| 10a566a0 | 84 | diff | 36 vs 34 insns | `?SearchScope@ListScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a56700 | 76 | MATCH |  | `?GetSymbol@ListScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a56750 | 18 | MATCH |  | `?FindPointerToBucket@ListScope_t@SymbolTableManager_t@@UBEPAPAVSLSymbolBucket_t@@PAV3@@Z` |
| 10a56770 | 99 | diff | 38 vs 38 insns | `?EnterSymbol@ListScope_t@SymbolTableManager_t@@UAEXPAVSymbol_t@@@Z` |
| 10a567e0 | 214 | diff | 73 vs 72 insns | `?DumpSymbols@ListScope_t@SymbolTableManager_t@@UBEXXZ` |
| 10a568c0 | 162 | diff | 62 vs 62 insns | `?AsmFindMember@ListScope_t@SymbolTableManager_t@@UBEXPAUId_t@@AAPAVSymbol_t@@@Z` |
| 10a56970 | 330 | diff | 94 vs 99 insns | `??0SymbolTableManager_t@@QAE@XZ` |
| 10a56ac0 | 136 | diff | 41 vs 45 insns | `?AddLocalScope@SymbolTableManager_t@@QAEXXZ` |
| 10a56b50 | 135 | diff | 45 vs 46 insns | `?AddFormalsScope@SymbolTableManager_t@@QAEXPAVDLSymbolList_t@@@Z` |
| 10a56be0 | 83 | diff | 28 vs 28 insns | `?RemoveFormalsScope@SymbolTableManager_t@@QAEPAVDLSymbolList_t@@XZ` |
| 10a56c40 | 480 | diff | 170 vs 171 insns | `?InSpecialScope@SymbolTableManager_t@@QBEPAVFoundSymbol_t@1@PAVDeclarator_t@@@Z` |
| 10a56e20 | 37 | diff | 16 vs 27 insns | `?GetSymbol@SymbolTableManager_t@@QBEPAVFoundSymbol_t@1@PAUId_t@@@Z` |
| 10a56e50 | 139 | diff | 43 vs 48 insns | `?PutNewFileNameSymbolWithNormalizedId@SymbolTableManager_t@@QAEPAVFilename@@PAEPAUId_t@@@Z` |
| 10a56ee0 | 31 | diff | 11 vs 12 insns | `?GetFileNameSymbolByNormalizedId@SymbolTableManager_t@@QAEPAVFilename@@PAUId_t@@@Z` |
| 10a56f00 | 144 | diff | 53 vs 57 insns | `?GetFileNameSymbol@SymbolTableManager_t@@QAEPAVFilename@@PAE@Z` |
| 10a56f90 | 97 | diff | 36 vs 35 insns | `?GetSegment@SymbolTableManager_t@@QBEPAVSymbol_t@@PAUId_t@@@Z` |
| 10a57000 | 43 | diff | 17 vs 17 insns | `?AsmLookMember@SymbolTableManager_t@@SIPAVSymbol_t@@PAV2@PAUId_t@@@Z` |
| 10a57030 | 52 | diff | 20 vs 34 insns | `?AsmFindMember@SymbolTableManager_t@@QBEPAVSymbol_t@@PAUId_t@@@Z` |
| 10a57070 | 78 | diff | 31 vs 35 insns | `?GetTag@SymbolTableManager_t@@QAEPAVFoundSymbol_t@1@PAUId_t@@@Z` |
| 10a570c0 | 68 | diff | 21 vs 21 insns | `?UnlinkTable@SymbolTableManager_t@@QAEXXZ` |
| 10a57110 | 91 | diff | 31 vs 43 insns | `?AddTableToDeadSymTables@SymbolTableManager_t@@QAEXPAVScope_t@1@@Z` |
| 10a57170 | 98 | diff | 31 vs 31 insns | `?DumpDeadTables@SymbolTableManager_t@@QBEXXZ` |
| 10a571e0 | 615 | diff | 182 vs 141 insns | `?DumpGlobalSymbols@SymbolTableManager_t@@QBEXXZ` |
| 10a57450 | 118 | diff | 46 vs 45 insns | `?DoTheWork@WorkListSymbol@@UAEXXZ` |
| 10a574d0 | 72 | diff | 23 vs 23 insns | `?AddToWorkList@WorkListSymbol@@UAEXXZ` |
| 10a57520 | 45 | diff | 19 vs 21 insns | `?DoTheWork@WorkListCBString@@UAEXXZ` |
| 10a57550 | 10 | diff | 4 vs 4 insns | `?DoTheWork@WorkListFilename@@UAEXXZ` |
| 10a57560 | 98 | diff | 33 vs 35 insns | `?AddToWorkList@WorkListFilename@@UAEXXZ` |
| 10a575d0 | 104 | diff | 39 vs 40 insns | `?MightAddToWorkList_helper@WorkList_t@@SI_NPAVSymbol_t@@@Z` |
| 10a57640 | 29 | diff | 14 vs 16 insns | `?addSymsToWorkList@@YIXAAV?$stack_T@PAVWorkListItem@@$0A@@@@Z` |
| 10a57660 | 49 | diff | 18 vs 17 insns | `?DoTheWork@MDLocalFuncDeclWorkItem@@UAEXXZ` |
| 10a576a0 | 193 | diff | 72 vs 72 insns | `?GetCRC32ForCurrentFileWorker@SymbolTableManager_t@@AAEXXZ` |
| 10a57950 | 67 | diff | 22 vs 23 insns | `?AddCBStringToWorkList@WorkList_t@@SIXPAVSymbol_t@@@Z` |
| 10a579a0 | 55 | diff | 17 vs 20 insns | `??0Filename@@QAE@PAUId_t@@@Z` |
| 10a579e0 | 9 | MATCH |  | `?HasSymbols@BlockScope_t@SymbolTableManager_t@@UBE_NXZ` |
| 10a579e0 | 9 | MATCH |  | `?HasSymbols@ListScope_t@SymbolTableManager_t@@UBE_NXZ` |
| 10a579f0 | 84 | diff | 36 vs 34 insns | `?SearchScopeForTag@ListScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a57a50 | 147 | diff | 53 vs 62 insns | `?AddSymbol@ListScope_t@SymbolTableManager_t@@EAEXPAVSymbol_t@@@Z` |
| 10a57af0 | 118 | diff | 48 vs 46 insns | `?SearchScopeForTag@BlockScope_t@SymbolTableManager_t@@UBEPAVFoundSymbol_t@2@PAUId_t@@@Z` |
| 10a57b70 | 41 | diff | 14 vs 16 insns | `?AddSymbol@BlockScope_t@SymbolTableManager_t@@UAEXPAVSymbol_t@@@Z` |
