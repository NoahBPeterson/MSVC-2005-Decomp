# zeegee.obj

Text generation for /Zg-style prototype output and the CLR-name 'X' variants (ZgFlags & 0x4000), built in numbered scratch buffers (ZGbuff) that grow at both ends.

First draft of every function (written 34 of 34, all compiling). 7 MATCH.

Build:

```sh
python3 tools/ltcg.py c1.dll src/c1/zeegee.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1zeegee
```

| VA | size | status | symbol |
|---|---|---|---|
| 10a45350 | 43 | diff aligned 14  (ours 45 bytes, 20 vs 22 insns) | `?Merge@@YIIIPAD@Z` |
| 10a45380 | 62 | diff aligned 90  (ours 105 bytes, 23 vs 45 insns) | `?Merge@@YIIPADI0@Z` |
| 10a453c0 | 50 | diff aligned 20  (ours 50 bytes, 22 vs 22 insns) | `?Append@@YIXIQBD@Z` |
| 10a45400 | 23 | MATCH | `?AppendChar@@YIXID@Z` |
| 10a45420 | 66 | diff aligned 20  (ours 66 bytes, 28 vs 26 insns) | `?Prepend@@YIXIQBD@Z` |
| 10a45470 | 336 | diff aligned 79  (ours 344 bytes, 108 vs 109 insns) | `?ZgBTName@@YIPBDG@Z` |
| 10a455c0 | 296 | diff aligned 294  (ours 436 bytes, 103 vs 160 insns) | `?ZgSymbol@@YIXPAVSymbol_t@@PAU_iobuf@@@Z` |
| 10a456f0 | 241 | diff aligned 51  (ours 249 bytes, 97 vs 101 insns) | `?ZgDeclaratorWorker@@YIIPAVSymbol_t@@PBVType_t@@@Z` |
| 10a457f0 | 15 | diff aligned 15  (ours 15 bytes, 7 vs 11 insns) | `?ZgDeclarator@@YIIPAVSymbol_t@@PBVType_t@@@Z` |
| 10a45800 | 153 | diff aligned 19  (ours 153 bytes, 53 vs 53 insns) | `?ZgBased@@YIIGTu_ivalue@@@Z` |
| 10a458a0 | 198 | diff aligned 16  (ours 192 bytes, 68 vs 68 insns) | `?ZgModifiers@@YIIIPAVSymbol_t@@P6IXIQBD@ZGTu_ivalue@@PBVType_t@@@Z` |
| 10a45970 | 270 | diff aligned 452  (ours 592 bytes, 94 vs 189 insns) | `?ZgDeclarator1@@YIIPAVSymbol_t@@PBVType_t@@@Z` |
| 10a45a80 | 368 | diff aligned 106  (ours 380 bytes, 129 vs 137 insns) | `?ZgIndir1@@YIIIPBVType_t@@_N@Z` |
| 10a45bf0 | 163 | diff aligned 116  (ours 210 bytes, 57 vs 75 insns) | `?ZgClassName@@YIXIPAVSymbol_t@@@Z` |
| 10a45ca0 | 179 | MATCH | `?ZgQualifiers@@YIIIG@Z` |
| 10a45d60 | 630 | diff aligned 353  (ours 645 bytes, 193 vs 203 insns) | `?ZgType@@YIIIPBVType_t@@_N@Z` |
| 10a45fe0 | 674 | diff aligned 353  (ours 656 bytes, 210 vs 196 insns) | `?ZgGeneralizedDeclSpec@@YIIIUclass_t@@@Z` |
| 10a46290 | 114 | diff aligned 10  (ours 114 bytes, 39 vs 40 insns) | `?ZgClass@@YIXUclass_t@@PAU_iobuf@@@Z` |
| 10a46310 | 320 | diff aligned 92  (ours 320 bytes, 114 vs 113 insns) | `?ZgStorageClass@@YIIIUclass_t@@@Z` |
| 10a46450 | 580 | diff aligned 920  (ours 1177 bytes, 194 vs 379 insns) | `?ZgFunc@@YIIIPAUs_flist@@PBVType_t@@@Z` |
| 10a466a0 | 83 | diff aligned 14  (ours 83 bytes, 35 vs 35 insns) | `?ZgAttrs@@YIIIPBVType_t@@@Z` |
| 10a46700 | 304 | diff aligned 159  (ours 288 bytes, 94 vs 89 insns) | `?AllocateZGbuffer@@YIIXZ` |
| 10a46830 | 76 | MATCH | `?DeallocZG@@YIXI@Z` |
| 10a46880 | 59 | diff aligned 20  (ours 67 bytes, 16 vs 18 insns) | `?DeallocAllZGbuffs@@YIXXZ` |
| 10a468c0 | 91 | MATCH | `?ReallyDeallocAllZGbuffs@@YIXXZ` |
| 10a46920 | 75 | MATCH | `?RedeemZG@@YIPADI@Z` |
| 10a46970 | 21 | MATCH | `?RedeemAndFreeZG@@YIPADI@Z` |
| 10a46990 | 316 | diff aligned 286  (ours 316 bytes, 111 vs 115 insns) | `?PredictZG@@YIPADIHI@Z` |
| 10a46ad0 | 55 | diff aligned 19  (ours 55 bytes, 26 vs 26 insns) | `?ZgXName@@YIIIPAVSymbol_t@@@Z` |
| 10a46b10 | 368 | diff aligned 187  (ours 368 bytes, 120 vs 128 insns) | `?ZgXFormalList@@YIIIPAUs_flist@@PBVType_t@@@Z` |
| 10a46c80 | 106 | diff aligned 13  (ours 106 bytes, 38 vs 38 insns) | `?ZgXAppendInt@@YIIIH@Z` |
| 10a46cf0 | 2752 | diff aligned 1131  (ours 2624 bytes, 1099 vs 1058 insns) | `?ZgXTypeSpecifier@@YIIIPBVType_t@@@Z` |
| 10a477b0 | 83 | MATCH | `?ZgEmpty@@YI_NI@Z` |
| 10a47810 | 898 | diff aligned 1040  (ours 816 bytes, 294 vs 241 insns) | `?ZgXType1@@YIIIPBVType_t@@@Z` |

Notes:
- Types (Symbol_t, Type_t, class_t, s_flist, ...) are local stand-ins in the .cpp's declaration block, to merge into c1.h.
- `Unnamed` is `char const* const` in the PDB name (PBDB) but is assigned; declared non-const here.
- ZgSymbol's parameters fold to Current_function / I_Eoutput in the original (constant folding): needs a probe caller to match.
- Type_t::pubGetCCString / getLegalCCString are not emitted in c1.dll (inlined; their static tables are the data names): written as inline members.
- Merge(unsigned, char*) is Append returning the id; Merge(char*, unsigned, char*) appends post then prepends pre (callers pass "(" and ")").
- Unresolved externals in the probe link: sprintf<16>, GetFullSclassFromNonTag, getUDTTag, WriteMessageWorker, the runtime-set keyword strings.
