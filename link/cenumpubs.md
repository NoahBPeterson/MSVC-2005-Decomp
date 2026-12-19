# cenumpubs.obj (src/link/cenumpubs.cpp)

CEnumPubsT<IMAGE_FILE> / <IMAGE_FILE_EX>: the enumerator of an object file's public symbols (the external and
weak-external records of its COFF symbol table; 18- and 20-byte records), 0x418d30..0x4199fb. Next hands out CPubSymT
objects (IPublicSym); FInit counts the publics, allocates the index list and builds the section -> (name record, COMDAT
symbol) mapping; FComdat reads a COMDAT section's selection byte from its aux record; PsymtForPImgSym classifies a
symbol. Also the module's PvAlloc<unsigned long> and PvAlloc<char *> (identical, folded). Needs **/EHsc**:
PsymtForPImgSym holds a COMRefPtr over a Fatal call (EH frame; the `__ehhandler$` statics are unbound as expected).
CObjFileBase is declared with its two interface bases (IObjFile2 at +0, ICOFFObj at +4); CPubSymT only has the
constructor the enumerator inlines.

Open: the private helpers (CPublicSymbols, FBuild..., FInit, SzSymForIsym) have custom register conventions; they
are instantiated explicitly so they exist in this module. Release differs because our scalar deleting destructor is
inlined into it (the original calls ??_G). SzSymForIsym: every caller passes the global ShortName as the buffer.

**26 function rows written and compiling; 10 MATCH** (first draft, 2026-12-13; 11 / 29 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc, all internal); 25 written, 15 absent (0 original functions), 4 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/cenumpubs.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of cenumpubs.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x00418d30 | 83 | `?QueryInterface@?$CEnumPubsT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00418d30 | 83 | `?QueryInterface@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00418d90 | 27 | `?Release@?$CEnumPubsT@VIMAGE_FILE@@@@UAGKXZ` | 87 diff  aligned 78  (ours 94 bytes, 11 vs 38 insns) |
| 0x00418db0 | 27 | `?Release@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGKXZ` | 87 diff  aligned 78  (ours 94 bytes, 11 vs 38 insns) |
| 0x00418dd0 | 16 | `?Reset@?$CEnumPubsT@VIMAGE_FILE@@@@UAGJXZ` | MATCH |
| 0x00418dd0 | 16 | `?Reset@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGJXZ` | MATCH |
| 0x00418de0 | 77 | `??_G?$CEnumPubsT@VIMAGE_FILE@@@@AAEPAXI@Z` | 56 diff  aligned 74  (ours 88 bytes, 32 vs 35 insns) |
| 0x00418e30 | 77 | `??_G?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAEPAXI@Z` | 56 diff  aligned 74  (ours 88 bytes, 32 vs 35 insns) |
| 0x00418e80 | 287 | `?Next@?$CEnumPubsT@VIMAGE_FILE@@@@UAGJKPAPAUIPublicSym@@PAK@Z` | 266 diff  aligned 169  (ours 302 bytes, 98 vs 101 insns) |
| 0x00418fa0 | 104 | `?CPublicSymbols@?$CEnumPubsT@VIMAGE_FILE@@@@AAEKXZ` | MATCH |
| 0x00419010 | 189 | `?FBuildIsecToIsymMapping@?$CEnumPubsT@VIMAGE_FILE@@@@AAE_NXZ` | 190 diff  aligned 99  (ours 217 bytes, 69 vs 78 insns) |
| 0x004190d0 | 207 | `?FComdat@?$CEnumPubsT@VIMAGE_FILE@@@@AAE_NKPAE@Z` | 193 diff  aligned 101  (ours 192 bytes, 70 vs 72 insns) |
| 0x004191a0 | 88 | `?FInit@?$CEnumPubsT@VIMAGE_FILE@@@@AAE_NXZ` | 53 diff  aligned 34  (ours 88 bytes, 35 vs 35 insns) |
| 0x00419200 | 450 | `?PsymtForPImgSym@?$CEnumPubsT@VIMAGE_FILE@@@@AAE?AW4__MIDL___MIDL_itf_objint_0000_0001@@PAU_IMAGE_SYMBOL@@PAK@Z` | 428 diff  aligned 410  (ours 469 bytes, 155 vs 162 insns) |
| 0x004193d0 | 65 | `?SzSymForIsym@?$CEnumPubsT@VIMAGE_FILE@@@@AAEPBDKQAD@Z` | 50 diff  aligned 67  (ours 48 bytes, 21 vs 29 insns) |
| 0x00419420 | 287 | `?Next@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGJKPAPAUIPublicSym@@PAK@Z` | 266 diff  aligned 169  (ours 302 bytes, 98 vs 101 insns) |
| 0x00419540 | 55 | `?Skip@?$CEnumPubsT@VIMAGE_FILE@@@@UAGJK@Z` | MATCH |
| 0x00419540 | 55 | `?Skip@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGJK@Z` | MATCH |
| 0x00419580 | 104 | `?CPublicSymbols@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAEKXZ` | MATCH |
| 0x004195f0 | 178 | `?FBuildIsecToIsymMapping@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAE_NXZ` | 164 diff  aligned 75  (ours 193 bytes, 66 vs 71 insns) |
| 0x004196b0 | 196 | `?FComdat@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAE_NKPAE@Z` | 180 diff  aligned 78  (ours 176 bytes, 67 vs 66 insns) |
| 0x00419780 | 88 | `?FInit@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAE_NXZ` | 53 diff  aligned 34  (ours 88 bytes, 35 vs 35 insns) |
| 0x004197e0 | 440 | `?PsymtForPImgSym@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAE?AW4__MIDL___MIDL_itf_objint_0000_0001@@PAU_IMAGE_SYMBOL_EX@@PAK@Z` | 406 diff  aligned 402  (ours 454 bytes, 152 vs 157 insns) |
| 0x004199a0 | 65 | `?SzSymForIsym@?$CEnumPubsT@VIMAGE_FILE_EX@@@@AAEPBDKQAD@Z` | 50 diff  aligned 67  (ours 48 bytes, 21 vs 29 insns) |
| 0x004199f0 | 44 | `??$PvAlloc@K@@YGPAKI@Z` | MATCH |
| 0x004199f0 | 44 | `??$PvAlloc@PAD@@YGPAPADI@Z` | MATCH |
