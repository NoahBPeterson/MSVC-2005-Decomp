# ipm.obj: status

`src/c1/ipm.cpp` holds all 141 rows (140 functions plus the ciNil dynamic initializer; 0x10a53f10 to 0x10a560d0 and
0x10a70380, 8,691 bytes) of c1.dll's ipm.obj: the incremental parse manager for minimal rebuild. `IncrParseMgr::open`
makes an IPM (reads the PDB's /ipm stream, tracks per-file regions and compares their signatures through the
IPMSigMgr) or a StubIPM (all no-ops). The obj also instantiates the containers IPM uses (Array, Stack, Map, EnumMap,
ISet) and defines three trivial virtuals of other classes (FileTokenStream/TokenStream::Kind, WorkListItem::GetSymbol),
which are declared `__declspec(novtable)` here so no second vtable is emitted.

**141 of 141 written and compiling; 94 of 141 rows MATCH** (first draft: only quick fixes were tried).

All classes and prototypes are in the "local declarations" block at the top of ipm.cpp (to be merged into c1.h).
The IncrParseMgr vtable order was worked out from the two vtables (0x10a82ccc IPM, 0x10a82bec StubIPM); the names of
slots that only exist as ICF'd no-ops (0x68, 0x84, 0x90) are guesses.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/ipm.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1ipm
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a53f10 | 20 | MATCH | ?release@StubIPM@@UAEHXZ |
| 10a53f30 | 18 | MATCH | ?noteEndPchCreate@StubIPM@@UAEHPAW4FPM@@@Z |
| 10a53f30 | 18 | MATCH | ?noteEndPchUse@StubIPM@@UAEHPAW4FPM@@@Z |
| 10a53f30 | 18 | MATCH | ?noteStartMod@StubIPM@@UAEHPAW4FPM@@@Z |
| 10a53f30 | 18 | MATCH | ?noteStartPchUse@StubIPM@@UAEHPAW4FPM@@@Z |
| 10a53f50 | 18 | MATCH | ?noteStartFn@StubIPM@@UAEHKGHPAW4FPM@@@Z |
| 10a53f70 | 28 | MATCH | ?noteEndFn@StubIPM@@UAEHKGHPAW4FPM@@PAH@Z |
| 10a53f90 | 6 | MATCH | ?Kind@FileTokenStream@@UBE?AW4StreamKind@TokenStream@@XZ |
| 10a53f90 | 6 | MATCH | ?clearBrowsePatches@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteAccessDeclaration@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteAttributeBlock@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteBscmakeUpdate@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteDefeatsMR@IPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteDefeatsMR@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteDefine@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteEndCondCompTrue@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteEndMod@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteError@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteGlobalEdit@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteHasGlobalEffect@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteMROnly@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteNeedsRegen@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?notePragma@IPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?notePragma@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteQuasiTypeMod@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteSizeof@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteStartCondCompTrue@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteTemplateSpecialization@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteUnprotoFn@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?noteWarning@StubIPM@@UAEHXZ |
| 10a53f90 | 6 | MATCH | ?save@StubIPM@@UAEHXZ |
| 10a53fa0 | 18 | MATCH | ?fCLChanged@StubIPM@@UAEHKPAW4CLChanged@@@Z |
| 10a53fc0 | 8 | MATCH | ?noteCurrentMREFile@IPM@@UAEHPAUMREFile@@@Z |
| 10a53fc0 | 8 | MATCH | ?noteCurrentMREFile@StubIPM@@UAEHPAUMREFile@@@Z |
| 10a53fc0 | 8 | MATCH | ?noteEndInclude@StubIPM@@UAEHG@Z |
| 10a53fc0 | 8 | MATCH | ?noteNameUse@StubIPM@@UAEHPAD@Z |
| 10a53fc0 | 8 | MATCH | ?notePragmaHasGlobalEffect@StubIPM@@UAEHH@Z |
| 10a53fc0 | 8 | MATCH | ?notePragmaNeedsRegen@StubIPM@@UAEHH@Z |
| 10a53fc0 | 8 | MATCH | ?wasNameEverUsed@StubIPM@@UBEHPAD@Z |
| 10a53fd0 | 8 | MATCH | ?noteBrowsePatch@StubIPM@@UAEHGG@Z |
| 10a53fd0 | 8 | MATCH | ?noteEndDefaultArg@IPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteEndDefaultArg@StubIPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteEndFriendDeclaration@IPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteEndFriendDeclaration@StubIPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartClassDefn@IPM@@UAEHGK@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartClassDefn@StubIPM@@UAEHGK@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartDefaultArg@IPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartDefaultArg@StubIPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartFriendDeclaration@IPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartFriendDeclaration@StubIPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartInlineMemberFn@IPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteStartInlineMemberFn@StubIPM@@UAEHGH@Z |
| 10a53fd0 | 8 | MATCH | ?noteTPISigAge@StubIPM@@UAEHAAUPDBSIG@@K@Z |
| 10a53fe0 | 8 | MATCH | ?noteBrowsePatch@StubIPM@@UAEHGGJ@Z |
| 10a53fe0 | 8 | MATCH | ?noteEndInlineMemberFn@IPM@@UAEHGHPAH@Z |
| 10a53fe0 | 8 | MATCH | ?noteInlineMemberFnChange@IPM@@UAEHKPAUId_t@@PAVSymbol_t@@@Z |
| 10a53fe0 | 8 | MATCH | ?noteInlineMemberFnChange@StubIPM@@UAEHKPAUId_t@@PAVSymbol_t@@@Z |
| 10a53fe0 | 8 | MATCH | ?noteStartInclude@StubIPM@@UAEHPAD_NH@Z |
| 10a53ff0 | 3 | MATCH | ?GetSymbol@WorkListItem@@UAEPAVSymbol_t@@XZ |
| 10a53ff0 | 3 | MATCH | ?Kind@TokenStream@@UBE?AW4StreamKind@1@XZ |
| 10a53ff0 | 3 | MATCH | ?cbBrowsePatches@StubIPM@@UAEJXZ |
| 10a53ff0 | 3 | MATCH | ?cbSbrFileSize@StubIPM@@UAEJXZ |
| 10a54000 | 15 | MATCH | ?queryBrowsePatch@StubIPM@@UAEHIPAPAUSbrPatch@@@Z |
| 10a54010 | 146 | diff (120 diff aligned 109 (ours 170 bytes, 39 vs 52 insns)) | ??0FI@@QAE@_NH@Z |
| 10a540b0 | 13 | MATCH | ?noteSbrFileSize@IPM@@UAEXJ@Z |
| 10a540c0 | 7 | MATCH | ?cbSbrFileSize@IPM@@UAEJXZ |
| 10a540d0 | 8 | MATCH | ?forceParseAll@IPM@@UAEXXZ |
| 10a540e0 | 23 | MATCH | ?noteMROnly@IPM@@UAEHXZ |
| 10a54100 | 162 | diff (123 diff aligned 168 (ours 160 bytes, 57 vs 59 insns)) | ?open@IncrParseMgr@@SIHPAUPDB@@0PAUNameMap@@PAD2PAUIPMSigMgr@@HHHPAPAU1@@Z |
| 10a541b0 | 24 | diff (23 diff aligned 18 (ours 30 bytes, 9 vs 11 insns)) | ??_GIPM@@QAEPAXI@Z |
| 10a541d0 | 263 | diff (243 diff aligned 292 (ours 160 bytes, 108 vs 67 insns)) | ??1IPM@@QAE@XZ |
| 10a542e0 | 240 | diff (180 diff aligned 257 (ours 252 bytes, 57 vs 63 insns)) | ??0IPM@@AAE@PAUPDB@@0PAUNameMap@@PAUIPMSigMgr@@HHH@Z |
| 10a543d0 | 7 | MATCH | ?save@IPM@@UAEHXZ |
| 10a543e0 | 581 | diff (503 diff aligned 437 (ours 528 bytes, 204 vs 188 insns)) | ?saveIPM@IPM@@AAEHXZ |
| 10a54630 | 438 | diff (381 diff aligned 344 (ours 384 bytes, 151 vs 133 insns)) | ?reloadIPM@IPM@@AAEHXZ |
| 10a547f0 | 31 | diff (17 diff aligned 4 (ours 31 bytes, 12 vs 13 insns)) | ?release@IPM@@UAEHXZ |
| 10a54810 | 23 | diff (57 diff aligned 39 (ours 62 bytes, 9 vs 19 insns)) | ?noteStartMod@IPM@@UAEHPAW4FPM@@@Z |
| 10a54830 | 25 | MATCH | ?noteStartPchUse@IPM@@UAEHPAW4FPM@@@Z |
| 10a54850 | 45 | MATCH | ?noteEndMod@IPM@@UAEHXZ |
| 10a54880 | 174 | diff (161 diff aligned 98 (ours 160 bytes, 57 vs 62 insns)) | ?noteStartGlobalRegn@IPM@@AAEHHW4Type@Regn@@@Z |
| 10a54930 | 210 | diff (104 diff aligned 20 (ours 211 bytes, 66 vs 67 insns)) | ?noteEndGlobalRegn@IPM@@AAEHW4Type@Regn@@@Z |
| 10a54a10 | 180 | diff (176 diff aligned 112 (ours 160 bytes, 57 vs 45 insns)) | ?noteStartFn@IPM@@UAEHKGHPAW4FPM@@@Z |
| 10a54ad0 | 306 | diff (300 diff aligned 247 (ours 342 bytes, 88 vs 97 insns)) | ?noteEndFn@IPM@@UAEHKGHPAW4FPM@@PAH@Z |
| 10a54c10 | 17 | MATCH | ?noteDefine@IPM@@UAEHXZ |
| 10a54c30 | 15 | MATCH | ?notePragmaHasGlobalEffect@IPM@@UAEHH@Z |
| 10a54c40 | 36 | MATCH | ?notePragmaNeedsRegen@IPM@@UAEHH@Z |
| 10a54c70 | 28 | MATCH | ?noteStartCondCompTrue@IPM@@UAEHXZ |
| 10a54c90 | 29 | MATCH | ?noteEndCondCompTrue@IPM@@UAEHXZ |
| 10a54cb0 | 501 | diff (449 diff aligned 443 (ours 524 bytes, 151 vs 153 insns)) | ?noteStartInclude@IPM@@UAEHPAD_NH@Z |
| 10a54eb0 | 121 | diff (128 diff aligned 13 (ours 129 bytes, 43 vs 46 insns)) | ??4FI@@QAEAAV0@ABV0@@Z |
| 10a54f30 | 70 | diff (58 diff aligned 32 (ours 70 bytes, 22 vs 23 insns)) | ?noteEndInclude@IPM@@UAEHG@Z |
| 10a54f80 | 18 | MATCH | ?noteEndClassDefn@IPM@@UAEHGKPAH@Z |
| 10a54f80 | 18 | MATCH | ?noteEndClassDefn@StubIPM@@UAEHGKPAH@Z |
| 10a54f80 | 18 | MATCH | ?noteEndInlineMemberFn@StubIPM@@UAEHGHPAH@Z |
| 10a54fa0 | 10 | MATCH | ?noteAccessDeclaration@IPM@@UAEHXZ |
| 10a54fa0 | 10 | MATCH | ?noteAttributeBlock@IPM@@UAEHXZ |
| 10a54fa0 | 10 | MATCH | ?noteQuasiTypeMod@IPM@@UAEHXZ |
| 10a54fa0 | 10 | MATCH | ?noteSizeof@IPM@@UAEHXZ |
| 10a54fb0 | 32 | MATCH | ?noteError@IPM@@UAEHXZ |
| 10a54fb0 | 32 | MATCH | ?noteNeedsRegen@IPM@@UAEHXZ |
| 10a54fb0 | 32 | MATCH | ?noteWarning@IPM@@UAEHXZ |
| 10a54fd0 | 133 | diff (114 diff aligned 127 (ours 128 bytes, 40 vs 43 insns)) | ?fCLChanged@IPM@@UAEHKPAW4CLChanged@@@Z |
| 10a55060 | 245 | diff (2 diff aligned 8 (ours 245 bytes, 93 vs 93 insns)) | ?noteTPISigAge@IPM@@UAEHAAUPDBSIG@@K@Z |
| 10a55160 | 89 | diff (126 diff aligned 89 (ours 131 bytes, 35 vs 50 insns)) | ?noteEndPchCreate@IPM@@UAEHPAW4FPM@@@Z |
| 10a551c0 | 116 | diff (134 diff aligned 79 (ours 146 bytes, 46 vs 56 insns)) | ?noteEndPchUse@IPM@@UAEHPAW4FPM@@@Z |
| 10a55240 | 32 | MATCH | ?noteHasGlobalEffect@IPM@@UAEHXZ |
| 10a55240 | 32 | MATCH | ?noteTemplateSpecialization@IPM@@UAEHXZ |
| 10a55240 | 32 | MATCH | ?noteUnprotoFn@IPM@@UAEHXZ |
| 10a55260 | 106 | diff (2 diff aligned 4 (ours 106 bytes, 41 vs 41 insns)) | ?noteNameUse@IPM@@UAEHPAD@Z |
| 10a552d0 | 101 | diff (42 diff aligned 27 (ours 103 bytes, 38 vs 39 insns)) | ?wasNameEverUsed@IPM@@UBEHPAD@Z |
| 10a55340 | 159 | diff (125 diff aligned 48 (ours 159 bytes, 46 vs 48 insns)) | ?noteBrowsePatch@IPM@@UAEHGG@Z |
| 10a553e0 | 57 | MATCH | ?noteBrowsePatch@IPM@@UAEHGGJ@Z |
| 10a55420 | 7 | MATCH | ?cbBrowsePatches@IPM@@UAEJXZ |
| 10a55430 | 53 | diff (2 diff aligned 8 (ours 53 bytes, 14 vs 14 insns)) | ?queryBrowsePatch@IPM@@UAEHIPAPAUSbrPatch@@@Z |
| 10a55470 | 26 | MATCH | ?clearBrowsePatches@IPM@@UAEHXZ |
| 10a55490 | 71 | diff (46 diff aligned 32 (ours 71 bytes, 24 vs 24 insns)) | ?noteBscmakeUpdate@IPM@@UAEHXZ |
| 10a554e0 | 41 | MATCH | ?noteGlobalEdit@IPM@@UAEHXZ |
| 10a55510 | 179 | diff (149 diff aligned 80 (ours 176 bytes, 67 vs 75 insns)) | ??4?$Array@URegn@@@@QAEAAV0@ABV0@@Z |
| 10a555d0 | 64 | diff (18 diff aligned 34 (ours 64 bytes, 26 vs 26 insns)) | ?append@?$Array@URegn@@@@QAEHABURegn@@@Z |
| 10a55610 | 99 | diff (82 diff aligned 108 (ours 96 bytes, 42 vs 37 insns)) | ?pop@?$Stack@VFI@@@@QAEHXZ |
| 10a55680 | 130 | diff (119 diff aligned 158 (ours 128 bytes, 52 vs 56 insns)) | ??0?$Map@K_JV?$LHashClass@K$0A@@@@@QAE@I@Z |
| 10a55710 | 64 | diff (47 diff aligned 57 (ours 48 bytes, 31 vs 29 insns)) | ??1?$Map@K_JV?$LHashClass@K$0A@@@@@QAE@XZ |
| 10a55750 | 130 | diff (119 diff aligned 158 (ours 128 bytes, 52 vs 56 insns)) | ??0?$Map@KKV?$LHashClass@K$0A@@@@@QAE@I@Z |
| 10a557e0 | 30 | MATCH | ??_FRegn@@QAEXXZ |
| 10a55800 | 48 | diff (46 diff aligned 46 (ours 50 bytes, 23 vs 23 insns)) | ??_I@YGXPAXIHP6EX0@Z@Z |
| 10a55830 | 230 | diff (106 diff aligned 99 (ours 230 bytes, 83 vs 86 insns)) | ?setSize@?$Array@URegn@@@@QAEHI@Z |
| 10a55920 | 286 | diff (261 diff aligned 257 (ours 224 bytes, 105 vs 91 insns)) | ?setSize@?$Array@VFI@@@@QAEHI@Z |
| 10a55a40 | 194 | diff (183 diff aligned 60 (ours 194 bytes, 75 vs 75 insns)) | ?add@?$Map@K_JV?$LHashClass@K$0A@@@@@QAEHK_J@Z |
| 10a55b10 | 208 | diff (155 diff aligned 56 (ours 208 bytes, 77 vs 79 insns)) | ?setSize@?$Array@UBRI@@@@QAEHI@Z |
| 10a55be0 | 12 | diff (10 diff aligned 4 (ours 12 bytes, 5 vs 6 insns)) | ??_FFI@@QAEXXZ |
| 10a55bf0 | 185 | diff (42 diff aligned 4 (ours 192 bytes, 69 vs 71 insns)) | ?find@?$Map@K_JV?$LHashClass@K$0A@@@@@IBEHKPAI@Z |
| 10a55cb0 | 222 | diff (211 diff aligned 123 (ours 269 bytes, 70 vs 89 insns)) | ?grow@?$Map@K_JV?$LHashClass@K$0A@@@@@IAEHXZ |
| 10a55d90 | 8 | MATCH | ?reset@?$EnumMap@K_JV?$LHashClass@K$0A@@@@@UAEXXZ |
| 10a55da0 | 90 | diff (86 diff aligned 118 (ours 90 bytes, 37 vs 41 insns)) | ?next@?$EnumMap@K_JV?$LHashClass@K$0A@@@@@UAEHXZ |
| 10a55e00 | 155 | diff (70 diff aligned 70 (ours 155 bytes, 55 vs 55 insns)) | ?swap@?$Map@K_JV?$LHashClass@K$0A@@@@@QAEXAAV1@@Z |
| 10a55ea0 | 156 | diff (2 diff aligned 4 (ours 156 bytes, 62 vs 62 insns)) | ?transfer@?$Map@K_JV?$LHashClass@K$0A@@@@@QAEHKPA_J@Z |
| 10a55f40 | 155 | diff (115 diff aligned 30 (ours 155 bytes, 59 vs 62 insns)) | ?setSize@?$Array@_J@@QAEHI@Z |
| 10a55fe0 | 147 | diff (139 diff aligned 95 (ours 159 bytes, 57 vs 59 insns)) | ?setSize@?$Array@K@@QAEHI@Z |
| 10a56080 | 67 | diff (37 diff aligned 44 (ours 67 bytes, 30 vs 30 insns)) | ?ensureRoomFor@ISet@@AAEHI@Z |
| 10a560d0 | 84 | diff (56 diff aligned 50 (ours 87 bytes, 26 vs 26 insns)) | ??0ISet@@QAE@I@Z |
| 10a70380 | 28 | written (no scored row: compiler-generated or folded) | (dynamic initializer) |

## Notes

- Compiler-generated rows (no source): `??_GIPM` (scalar deleting dtor, from `delete p` in open), `Regn::default ctor
  closure`, `FI::default ctor closure`, `vector dtor iterator` (Array<FI>'s delete[]), Array<T>::setSize for the five
  element types (one template), Map<unsigned long, unsigned long>::Map and ~Map.
- Diffs are mostly register/ordering choices in the larger methods (saveIPM, reloadIPM, noteStartInclude, grow) and
  the container templates; IPM::~IPM frees its members through the inline Array/Map destructors and the original
  expands more of them inline.
- IPM::IPM's `b`, `c` and the second PDB are constants in the original (folded); `open`'s `sm`/`pp` fold to the
  globals pIPMSigMgr/pIPM. No probe was written.
- Buffer (another module's) is declared locally with the slots IPM touches; `Buffer::GetDefaultAllocator`'s static
  was inlined into saveIPM/reloadIPM in the original (guard at 0x10abc780); we keep our own static.
