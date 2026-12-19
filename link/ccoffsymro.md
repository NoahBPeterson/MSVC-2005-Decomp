# ccoffsymro.obj (src/link/ccoffsymro.cpp)

The read-only COFF symbol of an object file's symbol table, CCoffSymROT<IMAGE_FILE> / <IMAGE_FILE_EX> (the two
symbol-record flavours: 18-byte IMAGE_SYMBOL and 20-byte big-object IMAGE_SYMBOL_EX), 0x416cc0..0x417462. The module
also holds the shared SzSym helper, CEnumAuxSymsT's QueryInterface/Release, and (by ICF) the one AddRef body that
the linker folded for every COM class of the COFF layer: the 26 AddRef rows are the same function at 0x416ce0, one
definition per class. Methods of other classes folded into these bodies (CAuxSym/ISection/TkFile/Type of CCoffSymRWT)
are defined here too. Classes whose real module is elsewhere (CLinkDataRO, CCoffContrib, ...) are stubs declaring only
the folded method.

Notes: the symbols' function-local static buffers (SzFile's `s_rgch[0x104]`) and the private static caches
(_pldSymName/Alt, _pEnumAuxCur/Alt) are per template instance. SzSym has a custom register convention in the original
(ecx=psym, eax=szBuf) and is inlined into SzName; its standalone diff is the standard-convention build.
Open: SzFile, SzName, EnumAuxSym, Init differ in instruction order only.

**52 function rows written and compiling; 42 MATCH** (first draft, 2026-12-13; 43 / 53 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t-, all internal); 21 written, 12 absent (0 original functions), 0 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/ccoffsymro.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of ccoffsymro.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x00416cc0 | 32 | `??$SzSym@U_IMAGE_SYMBOL@@@@YGPBDPBU_IMAGE_SYMBOL@@PBDQAD@Z` | 32 diff  aligned 18  (ours 16 bytes, 11 vs 7 insns) |
| 0x00416cc0 | 32 | `??$SzSym@U_IMAGE_SYMBOL_EX@@@@YGPBDPBU_IMAGE_SYMBOL_EX@@PBDQAD@Z` | 32 diff  aligned 18  (ours 16 bytes, 11 vs 7 insns) |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymROT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumPubsT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumSymROT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CPubSymT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CCoffContrib@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CCoffEnumSections@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CLinkDataRO@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CLinkDataRW@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CLinkNotify@@UAGKXZ` | MATCH |
| 0x00416ce0 | 14 | `?AddRef@CMetaError@@UAGKXZ` | MATCH |
| 0x00416cf0 | 21 | `?CAuxSym@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x00416cf0 | 21 | `?CAuxSym@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x00416d10 | 215 | `?SzFile@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 167 diff  aligned 267  (ours 221 bytes, 76 vs 80 insns) |
| 0x00416df0 | 228 | `?SzName@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 177 diff  aligned 109  (ours 228 bytes, 86 vs 90 insns) |
| 0x00416ee0 | 79 | `?EnumAuxSym@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAPAUIEnumAuxSym@@@Z` | 54 diff  aligned 61  (ours 79 bytes, 31 vs 33 insns) |
| 0x00416f30 | 221 | `?Init@?$CCoffSymROT@VIMAGE_FILE@@@@SGXXZ` | 33 diff  aligned 34  (ours 221 bytes, 73 vs 73 insns) |
| 0x00417010 | 83 | `?QueryInterface@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417010 | 83 | `?QueryInterface@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417070 | 21 | `?ISection@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAH@Z` | MATCH |
| 0x00417070 | 21 | `?ISection@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAH@Z` | MATCH |
| 0x00417090 | 215 | `?SzFile@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 166 diff  aligned 267  (ours 221 bytes, 76 vs 80 insns) |
| 0x00417170 | 228 | `?SzName@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 177 diff  aligned 109  (ours 228 bytes, 86 vs 90 insns) |
| 0x00417260 | 27 | `?TkFile@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPA_K@Z` | MATCH |
| 0x00417260 | 27 | `?TkFile@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPA_K@Z` | MATCH |
| 0x00417260 | 27 | `?TkFile@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPA_K@Z` | MATCH |
| 0x00417260 | 27 | `?TkFile@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPA_K@Z` | MATCH |
| 0x00417280 | 23 | `?Type@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAG@Z` | MATCH |
| 0x00417280 | 23 | `?Type@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAG@Z` | MATCH |
| 0x004172a0 | 79 | `?EnumAuxSym@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumAuxSym@@@Z` | 54 diff  aligned 61  (ours 79 bytes, 31 vs 33 insns) |
| 0x004172f0 | 221 | `?Init@?$CCoffSymROT@VIMAGE_FILE_EX@@@@SGXXZ` | 33 diff  aligned 34  (ours 221 bytes, 73 vs 73 insns) |
| 0x004173d0 | 83 | `?QueryInterface@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x004173d0 | 83 | `?QueryInterface@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417430 | 53 | `?Release@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00417430 | 53 | `?Release@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
