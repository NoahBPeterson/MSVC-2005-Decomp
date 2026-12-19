# types.obj: status

types.obj (0x10a433d0 to 0x10a4486b): the front end's type objects. Types are hash-consed (hash_type, 4096 buckets), parameter lists likewise (hash_flist); Type_t methods build a changed type and intern it; isSameTypeAs and friends compare types; MimicSimpleTypedef declares a typedef from the grammar.

All 33 rows of the obj are written in `src/c1/types.cpp` (every function in address order, with `// @ 0x<va>` markers); new classes, globals and prototypes are in its "local declarations" block, to merge into the shared headers.

**0 of 33 rows MATCH** (first draft: written faithfully from the Ghidra C and the disassembly, untuned).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/types.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1types
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a433d0 | 84 | diff | ?InitTypes@@YIXXZ |
| 10a43430 | 228 | diff | ?getSizeofBasicType@Type_t@@QBEKXZ |
| 10a43520 | 142 | diff | ?check_mods@@YIIII@Z |
| 10a435b0 | 141 | diff | ?yyCookType@@YIPBVType_t@@GG@Z |
| 10a43640 | 463 | diff | ?hash_type@@YIPBVType_t@@PAV1@@Z |
| 10a43810 | 156 | diff | ?get_funcret@@YIPBVType_t@@GPBV1@_N@Z |
| 10a438b0 | 59 | diff | ?fix_indir@@YIPBVType_t@@PBV1@GGPBTu_ivalue@@@Z |
| 10a438f0 | 77 | diff | ?ChangeFabPFunc@@YIPBVType_t@@PBV1@H@Z |
| 10a43940 | 66 | diff | ?pTypeAddPFunc@@YIPBVType_t@@PBV1@@Z |
| 10a43990 | 87 | diff | ?AddSegmentIndir@@YIXPAVSymbol_t@@0@Z |
| 10a439f0 | 99 | diff | ?CheckAlignmentOfFormal@@YIXPAVSymbol_t@@@Z |
| 10a43a60 | 194 | diff | ?CheckAlignmentOfFormal@@YIXPAVSymbol_t@@PAH1@Z |
| 10a43b30 | 123 | diff | ?CheckForDeclspecAligned@@YIXPBVType_t@@@Z |
| 10a43bb0 | 52 | diff | ?crVoidList@@YIPAUs_flist@@XZ |
| 10a43bf0 | 430 | diff | ?create_flist@@YIPAUs_flist@@PAVDLSymbolList_t@@PAGW4FormalListKind_e@GTBFormalList@@@Z |
| 10a43da0 | 317 | diff | ?hash_flist@@YIPAUs_flist@@PAU1@@Z |
| 10a43ee0 | 106 | diff | ?PTypeForBT@@YIPBVType_t@@G@Z |
| 10a43f50 | 49 | diff | ?getTypeDecayArrayToPointer@Type_t@@QBEPBV1@XZ |
| 10a43f90 | 80 | diff | ?SubstituteCallingConvention@Type_t@@QBEPBV1@G@Z |
| 10a43fe0 | 71 | diff | ?AddProperty@Type_t@@QBEPBV1@G@Z |
| 10a44030 | 147 | diff | ?getTypeAddQualifiers@Type_t@@QBEPBV1@G@Z |
| 10a440d0 | 136 | diff | ?getTypePointerTo@Type_t@@QBEPBV1@G@Z |
| 10a44160 | 71 | diff | ?getTypeSansTopQualifiers@Type_t@@QBEPBV1@XZ |
| 10a441b0 | 104 | diff | ?sameIndirectionAs@Type_t@@QBE_NPBV1@@Z |
| 10a44220 | 142 | diff | ?TypesAreEqualFullCheck@@YI_NQBVType_t@@0@Z |
| 10a442b0 | 100 | written; no symbol (static, not bound) | (no symbol) |
| 10a44320 | 134 | diff | ?isSameArrayAs@Type_t@@QBE_NPBV1@I@Z |
| 10a443b0 | 79 | diff | ?isSameFunctionAs@Type_t@@QBE_NPBV1@I@Z |
| 10a44400 | 584 | diff | ?isSameTypeAs@Type_t@@QBE_NPBV1@I@Z |
| 10a44650 | 123 | diff | ?ReplaceElaborationItem@Type_t@@QBEPBV1@PBV1@0@Z |
| 10a446d0 | 296 | diff | ?MimicSimpleTypedef@@YIPAVSymbol_t@@PBVType_t@@PAUId_t@@_N@Z |
| 10a44800 | 108 | diff | ?SetFunctionInfo@Type_t@@QAEXPAVDLSymbolList_t@@H@Z |
| 10a70290 | 11 | written; no symbol (static, not bound) | (no symbol) |

## Notes

- 0x10a442b0 has no PDB symbol: it fills the two class tables isSameTypeAs dispatches on (written as the static `InitTypeClassTables`). 0x10a70290 (11 bytes) is data in the obj's range, not a function.
- The jump table of isSameTypeAs (0x10a44614, 13 entries) is written as a switch on the class values 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 12.
- Constant-folded arguments (PTypeForBT's bt = 0x40, fix_indir/ChangeFabPFunc ignoring most arguments) are written with the parameters kept; a probe would be needed to fold them.
- `Dictionary<unsigned long, Symbol_t*, ...>::ValueAtKey` (0x10a35e50, AddSegmentIndir) is declared as the opaque `DictSegmentSymAtKey`.
