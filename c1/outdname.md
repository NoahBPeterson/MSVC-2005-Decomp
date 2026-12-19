# outdname.obj: status

`src/c1/outdname.cpp`: c1.dll's outdname.obj (0x10a2c340 to 0x10a2e02b): decorated-name construction (the DN_* family, szDname, szCansiDname, TypeDname, GetIdForTypeDname, zeroTermDname with its MD5 shortening), the NameBuffer_t<char,4096,1048576> class and its two statics (the dynamic initializer 0x10a6e780 and the exit thunk 0x10a70720), `sprintf<16>` and the small Type_t predicates. 46 named rows plus the 2 statics. First draft.

**48 of 48 written and compiling; 4 MATCH.** All classes, globals and prototypes are in the "local declarations" block at the top of `src/c1/outdname.cpp` (shared header untouched); the block is to be merged into c1.h.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/outdname.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1outdname
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a2c340 | 63 | diff (34 B) | ??1?$NameBuffer_t@D$0BAAA@$0BAAAAA@@@QAE@XZ |
| 10a2c380 | 103 | diff (45 B) | ?DN_GetSegmentNameForComdatString@@YIPADXZ |
| 10a2c3f0 | 76 | diff (29 B) | ?GetDnameForComdatString@@YIPADPAUs_string@@_N1@Z |
| 10a2c440 | 395 | diff (237 B) | ?zeroTermDname@@YIXPAD0AAI@Z |
| 10a2c5d0 | 90 | diff (59 B) | ?zeroTermDname@@YIXPADPAVSymbol_t@@@Z |
| 10a2c630 | 70 | diff (95 B) | ?szDname@@YIPADPAVSymbol_t@@0@Z |
| 10a2c680 | 95 | diff (31 B) | ?DN_Zname@@YIPADPADPAUId_t@@_N@Z |
| 10a2c6e0 | 163 | diff (248 B) | ?szCansiDname@@YIPADPAVSymbol_t@@@Z |
| 10a2c790 | 205 | diff (202 B) | ?DN_Dimension@@YIPADPAD_K@Z |
| 10a2c860 | 347 | diff (313 B) | ?DN__DataIndirectType@@YIPADPADPBVType_t@@H@Z |
| 10a2c9c0 | 81 | diff (78 B) | ?DN_FunctionIndirectType@@YIPADPADPBVType_t@@@Z |
| 10a2ca20 | 56 | diff (111 B) | ?DN_SymFunctionType@@YIPADPADPAVSymbol_t@@@Z |
| 10a2ca60 | 45 | diff (106 B) | ?DN_FunctionType@@YIPADPADPBVType_t@@@Z |
| 10a2ca90 | 170 | diff (158 B) | ?TypeDname@@YIPADPADPBVType_t@@_N@Z |
| 10a2cb40 | 321 | diff (273 B) | ?DN__DataType@@YIPADPADPBVType_t@@W4DN_DT_for_e@@@Z |
| 10a2cc90 | 327 | diff (306 B) | ?DN_PrimaryDataType@@YIPADPADPBVType_t@@W4SpecialCodes_e@@@Z |
| 10a2cde0 | 136 | diff (200 B) | ?DN_ReferenceType@@YIPADPADPBVType_t@@@Z |
| 10a2ce70 | 524 | diff (416 B) | ?DN_BasicDataType@@YIPADPADPBVType_t@@@Z |
| 10a2d080 | 154 | diff (146 B) | ?DN_PointerType@@YIPADPADPBVType_t@@@Z |
| 10a2d120 | 70 | diff (68 B) | ?DN_PointerDataType@@YIPADPADPBVType_t@@@Z |
| 10a2d170 | 356 | diff (252 B) | ?DN_ArgumentTypes@@YIPADPADPBVType_t@@@Z |
| 10a2d2e0 | 144 | diff (128 B) | ?DN_ArrayType@@YIPADPADPBVType_t@@@Z |
| 10a2d370 | 123 | diff (123 B) | ?DN_BasedMods@@YIPADPADGPAVSymbol_t@@@Z |
| 10a2d3f0 | 119 | diff (118 B) | ?DN_BasedType@@YIPADPADPBVType_t@@@Z |
| 10a2d470 | 224 | diff (179 B) | ?DN_ECSUName@@YIPADPADPAVSymbol_t@@@Z |
| 10a2d550 | 148 | diff (114 B) | ?DN_GetDnameForString@@YIPADPADPBD1I_N@Z |
| 10a2d5f0 | 124 | diff (123 B) | ?DN_String@@YIPADPADPBDI_N@Z |
| 10a2d670 | 106 | diff (64 B) | ?DN_Segment@@YIPADPADPBD@Z |
| 10a2d6e0 | 360 | diff (244 B) | ?DN_StringChar@@YIPADPADD@Z |
| 10a2d850 | 194 | diff (114 B) | ?CANSI_IdForLocalStaticData@@YIPADPAVSymbol_t@@G@Z |
| 10a2d920 | 90 | diff (68 B) | ?SetCbFormalsForDnameSym@@YIXPAVSymbol_t@@@Z |
| 10a2d980 | 112 | diff (57 B) | ?DN_CallingConvention@@YIPADPADPBVType_t@@@Z |
| 10a2d9f0 | 199 | diff (164 B) | ?DN_EncodeManagedness@@YIPADPADPAVSymbol_t@@@Z |
| 10a2dac0 | 195 | diff (128 B) | ?DN_TypeEncoding@@YIPADPADPAVSymbol_t@@I@Z |
| 10a2db90 | 153 | diff (80 B) | ?DN_Scope@@YIPADPADPAVSymbol_t@@@Z |
| 10a2dc30 | 129 | diff (106 B) | ?DN_Symbol@@YIPADPADPAVSymbol_t@@I@Z |
| 10a2dcc0 | 360 | diff (294 B) | ?DN_Dname@@YIPADPADPAVSymbol_t@@1@Z |
| 10a2de30 | 92 | diff (55 B) | ?GetIdForTypeDname@@YIPAUId_t@@PBVType_t@@PBD_N@Z |
| 10a2de90 | 72 | diff (32 B) | ?Release@?$NameBuffer_t@D$0BAAA@$0BAAAAA@@@QAEXXZ |
| 10a2dee0 | 23 | diff (15 B) | ??$sprintf@$0BA@@@YAHAAY0BA@DPBDZZ |
| 10a2df00 | 46 | diff (41 B) | ?isGeneric@Type_t@@QBE_NXZ |
| 10a2df30 | 31 | MATCH | ?isReferenceToFunction@Type_t@@QBE_NXZ |
| 10a2df50 | 55 | diff (25 B) | ?isAnyReference@Type_t@@QBE_NXZ |
| 10a2df90 | 28 | MATCH | ?isPTM@Type_t@@QBE_NXZ |
| 10a2dfb0 | 26 | MATCH | ?isSingleIndirection@Type_t@@QBE_NXZ |
| 10a2dfd0 | 91 | diff (86 B) | ?fIsStdOrFastCall@@YI_NPAVSymbol_t@@@Z |
| 10a6e780 | 56 | MATCH | ) |
| 10a70720 | 5 | diff (4 B) | ?outdname_tcf@@YAXXZ |

## Notes

- All custom conventions are left to LTCG; signatures follow the mangled names. DN_Dname's first Symbol_t* is dead in the original; DN_BasedMods takes (out, bits, sym) with the symbol in edi.
- The static initializer MATCHes; the exit thunk (`outdname_tcf`) calls the destructor through the scalar-deleting stub in our build ('wrong callee ??_G'): needs a plain call.
- DN_BasicDataType's base-type switch was read from the jump table (0x11 char C/D, 0x12 F, 0x13 H, 0x14 J, 0x19 _J, 0x1a _L, 0x26 M, 0x27 N, 0x28 O, else L).
- zeroTermDname uses a guessed HashAPIWrapper (MD5 via CryptoAPI) layout; the sig static in DN_GetDnameForString/DN_Segment has a guard bit in the original that ours lacks.
- Offsets of NameBuffer_t (m_p at 0x10abc5c8, CScratchBuffer at +4, base at +0xc, flag +0x11) are inferred from the destructor.

