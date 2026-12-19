# toil.obj: status

`src/c1/toil.cpp` holds all 76 function rows of c1.dll's toil.obj (0x10a36420 to 0x10a3cb8f, 26,007 bytes): the
tree-to-IL writer. CurrentTreeWalker (WalkTree, DoTheWalk) and the pointer-extension checks, the alignment helpers,
ToilPrimType (the type word of an IL record), the intrinsic pre-pass, stoil / stoil_1 (symbol records: stoil_1
interprets the symdope[ssr] field-code string), ttoil / ttoil_1 / op_toil (expression records: op_toil walks
expdope[op]), labels (LabelToil, VerifyJump, cbranch and the warning/error helpers), and the templates this object
instantiated (`std::vector` of MDWorkListItem* and Symbol_t*, `FastMap<Symbol_t*,unsigned>`, two `Dictionary`
instances) plus the Type_t / Symbol_t / ILSink / CorSigEncode members emitted here.

First draft (2026-12-13). **76 of 76 written; 76 of 76 compile; 3 of 71 scored rows MATCH** (ttoil_specific,
Symbol_t::IsTypeTokSymbol, Symbol_t::IsSigTokSymbol); every other scored row is a "diff", most within about 15% of the
original's size. stoil_1 case 2 (attribute bits), several lowrite/shwrite argument values (the register was not
recoverable), stoil_calltree's initial count and the dictionary lookup in ToilPrimType are approximations.

All new classes, globals and prototypes are in the "local declarations" block at the top of the .cpp (nothing was added
to c1.h). About 40 globals the PDB has no names for are `g_*` with their addresses in comments.

## Build

```sh
# full file, compile only (this is the check that all 76 functions compile)
python3 tools/ltcg.py c1.dll src/c1/toil.cpp --flags "/O2 /MD /Gy /Gr /TP" --tag c1toil_plain
```

`--all-internal` does not work on the full file: tools/ltcgcpp.py writes the stand-in callers from the demangled
names, and for the Dictionary template families (`ValueAtKey`, `dict_new<...>`, `FindBucket`) it emits text that does
not parse (`&bool __fastcall BucketEq<...>`). The per-function scores below come from `src/c1/toil_t.cpp`, a copy of
the file with those 4 rows' bodies removed (declarations kept; `_Uninit_copy` is forced inline into its callers and
is not a separate row either):

```sh
python3 tools/ltcg.py c1.dll src/c1/toil_t.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1toil_t
```

The plain build compiles; its link step then dies in tools/msvc.py ("File name too long" on the long `/EXPORT:` names
of the Dictionary members), as for symbols.obj.

## Per function (scored rows)

| VA | size | status | function |
|---|---|---|---|
| 10a36420 | 45 | diff (ours 32 bytes, 10 vs 16 insns) | `?WalkTree@CurrentTreeWalker@@QAEXP6I?AW4Status@1@PAUs_tree@@@Z@Z` |
| 10a36450 | 168 | diff (ours 160 bytes, 70 vs 71 insns) | `?DoTheWalk@CurrentTreeWalker@@ABE_NPAUs_tree@@_N@Z` |
| 10a36500 | 183 | diff (ours 144 bytes, 66 vs 57 insns) | `?CheckForPointerExtensionOnAssignmentOrCast@@YI_NPBVType_t@@PAUs_tree@@@Z` |
| 10a365c0 | 384 | diff (ours 388 bytes, 176 vs 181 insns) | `?CheckForPointerExtension@@YI?AW4Status@CurrentTreeWalker@@PAUs_tree@@@Z` |
| 10a36740 | 553 | diff (ours 336 bytes, 181 vs 127 insns) | `?getAlignmentForType@@YIGPBVType_t@@@Z` |
| 10a36970 | 382 | diff (ours 240 bytes, 123 vs 83 insns) | `?getAllocationAlignmentForType@@YIGPBVType_t@@G@Z` |
| 10a36af0 | 536 | diff (ours 528 bytes, 218 vs 212 insns) | `?getAlignmentForTree@@YIGPAUs_tree@@@Z` |
| 10a36d10 | 204 | diff (ours 192 bytes, 92 vs 93 insns) | `?cP1toP2type@@YIEPBVType_t@@@Z` |
| 10a36de0 | 73 | diff (ours 64 bytes, 28 vs 31 insns) | `?GetSymHFA@@YI?AW4HFA_t@@PAVSymbol_t@@@Z` |
| 10a36e30 | 1815 | diff (ours 1584 bytes, 515 vs 446 insns) | `?ToilPrimType@@YIXW4OPTYPE@@PAUs_tree@@H@Z` |
| 10a37550 | 914 | diff (ours 448 bytes, 299 vs 154 insns) | `?check_intrinsic_param@@YIXW4INTRIN@@PAUs_tree@@@Z` |
| 10a378f0 | 675 | diff (ours 713 bytes, 205 vs 211 insns) | `?pre_toil_intrinsic@@YIHPAUs_tree@@@Z` |
| 10a37ba0 | 69 | diff (ours 72 bytes, 30 vs 26 insns) | `?RestrictCVType@@YIXPAVSymbol_t@@@Z` |
| 10a37bf0 | 123 | diff (ours 80 bytes, 38 vs 28 insns) | `?RecordRefTI@@YIXKPBVType_t@@@Z` |
| 10a37c70 | 408 | diff (ours 112 bytes, 108 vs 44 insns) | `?StoilSSR_REFTI@@YIXXZ` |
| 10a37e10 | 50 | diff (ours 54 bytes, 21 vs 21 insns) | `?fMustInstantiateSym@@YI_NPAVSymbol_t@@@Z` |
| 10a37e50 | 1044 | diff (ours 928 bytes, 346 vs 274 insns) | `?stoil@@YIXPAVSymbol_t@@@Z` |
| 10a382c0 | 72 | diff (ours 48 bytes, 22 vs 20 insns) | `?writeAttr2@@YIXPAVILSink@@PAVSymbol_t@@K@Z` |
| 10a38390 | 120 | diff (ours 120 bytes, 48 vs 44 insns) | `?CreateSymbolForComPlusSignature@@YIPAVSymbol_t@@PBVType_t@@@Z` |
| 10a38410 | 546 | diff (ours 352 bytes, 149 vs 121 insns) | `?stoil_SSR_FILENAME@@YIXPAVFilename@@@Z` |
| 10a38640 | 66 | diff (ours 71 bytes, 25 vs 23 insns) | `?EnsureFilenameIsEmitted@@YIXPAE@Z` |
| 10a38690 | 371 | diff (ours 240 bytes, 92 vs 70 insns) | `?stoil_SSR_WARNING@@YIXIW4warn_t@@@Z` |
| 10a38810 | 575 | diff (ours 575 bytes, 192 vs 194 insns) | `?stoil_calltree@@YIXPAVILSink@@PAVSymbol_t@@@Z` |
| 10a38a50 | 74 | diff (ours 64 bytes, 30 vs 25 insns) | `?needsRefToken@@YI_NPAVSymbol_t@@0@Z` |
| 10a38aa0 | 6056 | diff (ours 5056 bytes, 1858 vs 1561 insns) | `?stoil_1@@YIXW4SSR_TYPE@@PAVSymbol_t@@@Z` |
| 10a3a250 | 80 | diff (ours 90 bytes, 23 vs 26 insns) | `?ttoil@@YIXPAUs_tree@@@Z` |
| 10a3a2a0 | 47 | diff (ours 47 bytes, 12 vs 12 insns) | `?ttoil_direct@@YIXPAUs_tree@@@Z` |
| 10a3a2d0 | 54 | MATCH | `?ttoil_specific@@YIXW4OPTYPE@@PAUs_tree@@@Z` |
| 10a3a310 | 86 | diff (ours 91 bytes, 31 vs 31 insns) | `?use_managed_entry@@YI_NPAUs_tree@@@Z` |
| 10a3a370 | 155 | diff (ours 155 bytes, 57 vs 64 insns) | `?ttoil_L_LBRACK_helper@@YIXPAUs_tree@@@Z` |
| 10a3a410 | 339 | diff (ours 336 bytes, 122 vs 129 insns) | `?ttoil_helper@@YIXPAUs_tree@@@Z` |
| 10a3a570 | 2371 | diff (ours 2048 bytes, 876 vs 726 insns) | `?ttoil_1@@YIXPAUs_tree@@@Z` |
| 10a3aec0 | 375 | diff (ours 352 bytes, 103 vs 109 insns) | `?expil_SizedConst@@YIX_JK@Z` |
| 10a3b040 | 80 | diff (ours 80 bytes, 21 vs 27 insns) | `?OutputExpOp@@YIXW4OPTYPE@@@Z` |
| 10a3b090 | 1321 | diff (ours 1104 bytes, 440 vs 360 insns) | `?op_toil@@YIXW4OPTYPE@@PAUs_tree@@@Z` |
| 10a3b5c0 | 320 | diff (ours 360 bytes, 127 vs 128 insns) | `?cbranch@@YIXPAUs_tree@@0H@Z` |
| 10a3b700 | 148 | diff (ours 148 bytes, 68 vs 68 insns) | `?GetLabelFormatSpecifier@@YIDPAVSymbol_t@@AAW4e_token_t@@@Z` |
| 10a3b7a0 | 107 | diff (ours 107 bytes, 41 vs 38 insns) | `?EmitWarning4532OrError3276@@YIXDPAVSymbol_t@@W4e_token_t@@@Z` |
| 10a3b810 | 146 | diff (ours 96 bytes, 58 vs 38 insns) | `?EmitError3009Or3010@@YIXPAVSymbol_t@@_N@Z` |
| 10a3b8b0 | 377 | diff (ours 336 bytes, 118 vs 106 insns) | `?LabelToil@@YIXPAUs_tree@@@Z` |
| 10a3ba30 | 316 | diff (ours 316 bytes, 104 vs 109 insns) | `?VerifyJump@@YIXPAVSymbol_t@@@Z` |
| 10a3bb70 | 107 | diff (ours 121 bytes, 29 vs 28 insns) | `?ToilStartFunc@@YIXH@Z` |
| 10a3bc50 | 63 | diff (ours 63 bytes, 29 vs 34 insns) | `?push_back@?$vector@PAUMDWorkListItem@@V?$STLAlloc_t@PAUMDWorkListItem@@$0A@@stl@@@std@@QA` |
| 10a3bc90 | 181 | diff (ours 177 bytes, 68 vs 66 insns) | `?reserve@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@QAEXI@Z` |
| 10a3bd50 | 63 | diff (ours 63 bytes, 29 vs 34 insns) | `?push_back@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@QAEXABQAVSymbol` |
| 10a3bd90 | 35 | diff (ours 35 bytes, 15 vs 15 insns) | `?_Ufill@?$vector@PAUMDWorkListItem@@V?$STLAlloc_t@PAUMDWorkListItem@@$0A@@stl@@@std@@IAEPA` |
| 10a3bd90 | 35 | diff (ours 35 bytes, 15 vs 15 insns) | `?_Ufill@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@IAEPAPAVSymbol_t@@` |
| 10a3bdc0 | 75 | diff (ours 80 bytes, 17 vs 19 insns) | `?_Xlen@?$vector@PAUMDWorkListItem@@V?$STLAlloc_t@PAUMDWorkListItem@@$0A@@stl@@@std@@KIXXZ` |
| 10a3bdc0 | 75 | diff (ours 80 bytes, 17 vs 19 insns) | `?_Xlen@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@KIXXZ` |
| 10a3be10 | 576 | diff (ours 329 bytes, 211 vs 131 insns) | `?_Insert_n@?$vector@PAUMDWorkListItem@@V?$STLAlloc_t@PAUMDWorkListItem@@$0A@@stl@@@std@@IA` |
| 10a3c050 | 576 | diff (ours 329 bytes, 211 vs 131 insns) | `?_Insert_n@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@IAEXV?$_Vector_` |
| 10a3c390 | 91 | diff (ours 91 bytes, 36 vs 42 insns) | `?first@?$FastMap@PAVSymbol_t@@I@@QBEPAUTree@1@XZ` |
| 10a3c3f0 | 35 | diff (ours 60 bytes, 15 vs 23 insns) | `??$_Umove@PAPAUMDWorkListItem@@@?$vector@PAUMDWorkListItem@@V?$STLAlloc_t@PAUMDWorkListIte` |
| 10a3c3f0 | 35 | diff (ours 60 bytes, 15 vs 23 insns) | `??$_Umove@PAPAVSymbol_t@@@?$vector@PAVSymbol_t@@V?$STLAlloc_t@PAVSymbol_t@@$02@stl@@@std@@` |
| 10a3c420 | 97 | diff (ours 96 bytes, 35 vs 37 insns) | `?insert@?$FastMap@PAVSymbol_t@@I@@QAE_NABQAVSymbol_t@@ABI@Z` |
| 10a3c490 | 187 | diff (ours 187 bytes, 78 vs 80 insns) | `?splay@?$FastMap@PAVSymbol_t@@I@@IBE_NABQAVSymbol_t@@@Z` |
| 10a3c550 | 85 | diff (ours 108 bytes, 38 vs 51 insns) | `?insert@?$FastMap@PAVSymbol_t@@I@@IAE_NPAUTree@1@@Z` |
| 10a3c630 | 125 | diff (ours 125 bytes, 39 vs 46 insns) | `?SymRefKey@@YIKPAVSymbol_t@@@Z` |
| 10a3c6b0 | 70 | diff (ours 64 bytes, 23 vs 20 insns) | `?isP2MultiByteMinusArray@Type_t@@QBE_NXZ` |
| 10a3c700 | 104 | diff (ours 80 bytes, 30 vs 34 insns) | `??0CorSigEncode@@QAE@W4Kind_t@0@@Z` |
| 10a3c770 | 72 | diff (ours 64 bytes, 29 vs 28 insns) | `?fwrite@ILSink@@QAEXPAEJ@Z` |
| 10a3c7c0 | 175 | diff (ours 175 bytes, 67 vs 67 insns) | `?GetVisibilityClass@Symbol_t@@QAEGW4SSR_TYPE@@@Z` |
| 10a3c870 | 267 | diff (ours 256 bytes, 89 vs 95 insns) | `?GetBaseType@Symbol_t@@QAEGXZ` |
| 10a3c980 | 25 | MATCH | `?IsTypeTokSymbol@Symbol_t@@QBE_NXZ` |
| 10a3c9a0 | 25 | MATCH | `?IsSigTokSymbol@Symbol_t@@QBE_NXZ` |
| 10a3c9c0 | 85 | diff (ours 80 bytes, 31 vs 33 insns) | `?shwrite@ILSink@@QAEXF@Z` |
| 10a3ca20 | 94 | diff (ours 80 bytes, 39 vs 38 insns) | `?szwrite@ILSink@@QAEXPBD@Z` |
| 10a3ca80 | 96 | diff (ours 96 bytes, 29 vs 43 insns) | `?CVAssignType@@YIXPBVType_t@@@Z` |
| 10a3cae0 | 77 | diff (ours 86 bytes, 26 vs 28 insns) | `?CVAssignTypeForSym@@YIXPAVSymbol_t@@@Z` |
| 10a3cb30 | 47 | diff (ours 47 bytes, 14 vs 14 insns) | `?isPack@Type_t@@QBE_NXZ` |
| 10a3cb60 | 47 | diff (ours 47 bytes, 15 vs 18 insns) | `?isPtr64@Type_t@@QBE_NXZ` |
Not scored (compile; generator cannot forward them): `Dictionary<ulong,ulong,...>::ValueAtKey` (10a3bbe0),
`dict_new<...>` for the SymIdDict and RefTIDict types (10a3c290, two names on one body), `FindBucket` (10a3c2e0),
and `std::_Uninit_copy` (10a3c5b0, inlined into `reserve`).

## Notes

- Function pairs folded by ICF share a VA: `_Ufill` (10a3bd90), `_Xlen` (10a3bdc0), `_Umove` (10a3c3f0), `dict_new`
  (10a3c290), and `_Insert_n` is two bodies (10a3be10 for MDWorkListItem*, 10a3c050 for Symbol_t*).
- `dict_new`'s lifetime argument is always 0 and `WalkTree`'s function argument is always CheckForPointerExtension in
  the original (folded into the bodies); a probe caller would be needed to reproduce that.
- `ttoil` stores the walker's tree and clears `m_walked` before testing `Nerrors`; it restores them only on the
  no-error path.
- op_toil's field codes: 1 symbol-kind flag, 2 operand number, 3 operand size class, 6 / 11 the type word (11 also the
  constant), 7/13/14 a zero byte, 8 symbol reference, 17 right operand, 25 string, 27 CodeView type index.
- Unrecovered pieces: some register-held arguments (lowrite/shwrite values), `GetComPlusMetaDataForTag`, the
  `FirstFormalBucket` helper (stands in for an inlined list walk), and the `MDLocalFuncDeclWorkItem` vtable.
