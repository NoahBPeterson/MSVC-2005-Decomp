# esumem.obj: status

`src/c1/esumem.cpp` holds all 13 functions of c1.dll's esumem.obj (0x10a25610 to 0x10a265d0): struct/union/enum member layout: get_offset, DefineMember, AppendNamelessMembers, def_moe.

**13 of 13 written and compiling; 0 of 13 rows MATCH.** First draft: written from Ghidra's C and the disassembly, field
names are ours; nothing is tuned. The class/struct/global/prototype declarations the module needs are in the "local
declarations" block at the top of the .cpp (to merge into c1.h; the shared headers were not touched).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/esumem.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1esumem
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a25610 | 1100 | diff (976 of 1100 bytes) | ?get_offset@@YIKPAVSymbol_t@@@Z |
| 10a25a60 | 321 | diff (320 of 321 bytes) | ?IncrementEnum_val@@YI_J_JPAUId_t@@PBVType_t@@@Z |
| 10a25bb0 | 75 | diff (90 of 75 bytes) | ?HandleBigValues@@YIXAB_JPAVSymbol_t@@@Z |
| 10a25c00 | 415 | diff (415 of 415 bytes) | ?def_moe@@YIPAVSymbol_t@@VspId_t@@PBVType_t@@_J@Z |
| 10a25da0 | 82 | diff (82 of 82 bytes) | ?GetUniqueMember@@YIPAVSymbol_t@@PAUId_t@@@Z |
| 10a25e00 | 61 | diff (61 of 61 bytes) | ?GetUniqueMemberWorker@@YIPAVSymbol_t@@PAUId_t@@PAV?$ForwardListIterator_t@VSLSymbolBucket_t@@@@PAV1@@Z |
| 10a25e40 | 859 | diff (866 of 859 bytes) | ?AppendNamelessMembers@@YIXPBVType_t@@@Z |
| 10a261a0 | 211 | diff (160 of 211 bytes) | ?UpdateAlignmentOnSymbol@Declarator_t@@QAEXXZ |
| 10a26280 | 608 | diff (576 of 608 bytes) | ?DefineMember@Declarator_t@@QAE_NPAUdeclspec_t@@@Z |
| 10a264e0 | 47 | diff (47 of 47 bytes) | ?isConst@Type_t@@QBE_NXZ |
| 10a26510 | 51 | diff (48 of 51 bytes) | ?CopyCtorSym@@YIPAVSymbol_t@@PBV1@W4lifetime_e@@@Z |
| 10a26550 | 89 | diff (80 of 89 bytes) | ??0Symbol_t@@QAE@PBV0@@Z |
| 10a265b0 | 18 | diff (16 of 18 bytes) | ?getUDTTag@Type_t@@QBEPAVSymbol_t@@XZ |

## Notes

- `GetUniqueMemberWorker`: the mangled name says (Id_t*, ForwardListIterator_t<SLSymbolBucket_t>*, Symbol_t*), but the code uses
  ecx as the iterator and edx as the identifier; the source keeps the mangled types and casts inside.
- `def_moe`: the enum type arrives in eax and the identifier on the stack (LTCG reordered), the source keeps (id, type, value).
- Symbol_t/Type_t/s_StunArray layouts are the fields these functions read; the Stun_array stride is 0x18.
