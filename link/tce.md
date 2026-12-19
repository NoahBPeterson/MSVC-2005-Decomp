# tce.obj (src/link/tce.cpp)

link.exe's transitive COMDAT elimination (/OPT:REF): builds the graph of contribution (CON) edges (relocations, associated
COMDATs, managed-metadata tokens), colors everything reachable from the entry points, and discards the rest
(`/VERBOSE:REF` prints what was discarded). Also the ENM_NODE enumerator over every live contribution and the
Map/Array/EnumMap template instances this object emitted. 0x496d70-0x498ef0, plus dynamic initializers 0x4a0600-0x4a0650
and their atexit destructors 0x4a0d10-0x4a0e49. First draft (2026-12-13): all 74 named functions are written
and compile (the 13 file-local `static` rows are covered too: PedgeAlloc 0x497270 by a static function, the four
dynamic initializers and four atexit destructors by file-scope objects, the four EH handlers by the compiler), **9 of 74
MATCH** when built alone (EndEnm* x7, SafeStackAllocator<4096>::Free, PedgeNew_TCE(CON*,CON*...)), plus 2 of the 8
initializer/destructor statics (the Array<CORTCEInfo> global's).

## Build

    python3 tools/ltcg.py link.exe src/link/tce.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

`/EHsc` is needed: Map::grow (a local Map), ProcessRelocForTCE (COMRefPtr) and RemoveStaleRefs_TCE (an Array) have
EH state tables. All the declarations are in the "local declarations" block at the top of the .cpp (not link.h): the
partial CON/MOD/GRP/SEC/EXTERNAL/IMAGE/ST records (offsets annotated `[C va]`), EDGE/EDGEBLK/EDGELIST, the ENM_* classes,
and local copies of the Array/ISet/Map/EnumMap templates with this object's member bodies.

## What the module does

- Edges: every CON has an EDGELIST (MOD::rgel[icon], or the 0x40 bytes after a linker-made CON) of EDGEBLK chunks
  (8 edges, 0xc bytes each; the head block's capacity comes from the object's relocation count). An edge points at a
  CON, at a symbol-table index (fIsym, resolved by MakeEdgePextFromISym / CreateGraph_TCE), or at a (module, token)
  pair (fTkMod). ProcessRelocForTCE builds them from COFF relocations through the ICOFFSymTabRO interface.
- Tokens: managed code needs its metadata tokens renumbered by the merge: SaveCORTCEInfo / SavePextCommonTkMODInfoTCE /
  SavePconPextAssocTCE queue (module, old token, contribution); BuildTokenMap maps them through the CMapToken and
  fills s_mpPconTk (CON -> tokens it needs) and s_mpTkEmit (token -> contributions that emit it, TkEmitTCEInfo).
- Coloring: WalkGraphEntryPoints_TCE (roots from PentNew_TCE) -> ColorPCON / ColorTkEmit set CON flag 0x2000;
  tokens go to the IMetaDataFilter (`pMDFilter` slot 4) so unreachable metadata is dropped.
- Cleanup: RemoveStaleRefs(_TCE) drops import-descriptor stubs whose imports are all unreferenced.

## Functions

| VA | size | function | status |
|---|---|---|---|
| 0x00496d70 | 129 | `?SaveTkEmitPcon_TCE@@YGXIPAUCON@@@Z` | diff (aligned 86) |
| 0x00496e00 | 208 | `?SavePconTkMOD@@YGXPAUCON@@IPAUMOD@@@Z` | diff (aligned 241) |
| 0x00496ed0 | 47 | `?SavePconPextAssocTCE@@YGXPAUCON@@PAUEXTERNAL@@@Z` | diff (aligned 25) |
| 0x00496f00 | 54 | `?SavePextCommonTkMODInfoTCE@@YGXPAUEXTERNAL@@IPAUMOD@@@Z` | diff (aligned 29) |
| 0x00496f40 | 72 | `?SaveCORTCEInfo@@YGXPAUMOD@@IH@Z` | diff (aligned 31) |
| 0x00496f90 | 256 | `?BuildTokenMap@@YGXPAVIMAGE@@@Z` | diff (aligned 256) |
| 0x00497090 | 112 | `?Cleanup_TCE@@YGXXZ` | diff (aligned 68) |
| 0x00497100 | 356 | `?InitNodePcon@@YGXPAVIMAGE@@PAUCON@@PBD_N@Z` | diff (aligned 243) |
| 0x00497270 | 160 | `(static)` | diff (aligned 34) |
| 0x00497310 | 33 | `?PedgeNew_TCE@@YGPAUEDGE@@PAUCON@@0GKE_N@Z` | MATCH |
| 0x00497340 | 92 | `?PedgeNew_TCE@@YGPAUEDGE@@PAUCON@@PAUMOD@@I_NGKE2@Z` | diff (aligned 39) |
| 0x004973a0 | 467 | `?ProcessRelocForTCE@@YGXPAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@PAU_IMAGE_RELOCATION@@@Z` | diff (aligned 257) |
| 0x00497580 | 201 | `?MakeEdgePextFromISym@@YGXPAUMOD@@PAPAUEXTERNAL@@K@Z` | diff (aligned 167) |
| 0x00497650 | 47 | `?PentNew_TCE@@YGXPAUEXTERNAL@@@Z` | diff (aligned 21) |
| 0x00497680 | 47 | `?PentNew_TCE@@YGXPAUCON@@@Z` | diff (aligned 21) |
| 0x004976b0 | 78 | `?PentNew_TCE@@YGXPAUMOD@@I@Z` | diff (aligned 57) |
| 0x00497700 | 330 | `?CreateGraph_TCE@@YGXPAVIMAGE@@@Z` | diff (aligned 120) |
| 0x00497850 | 139 | `?ColorTkEmit@@YG_NPAUST@@I@Z` | diff (aligned 87) |
| 0x004978e0 | 430 | `?ColorPCON@@YGXPAUST@@PAUCON@@@Z` | diff (aligned 239) |
| 0x00497a90 | 307 | `?MarkCOMEntrypoints@@YGXXZ` | diff (aligned 199) |
| 0x00497bd0 | 155 | `?WalkGraphEntryPoints_TCE@@YGXPAUST@@@Z` | diff (aligned 163) |
| 0x00497c70 | 115 | `?DiscardPCONsLibGroup@@YGXPAULIB@@PAUSEC@@PBDPBG@Z` | diff (aligned 31) |
| 0x00497cf0 | 664 | `?RemoveStaleRefs@@YGXPAVIMAGE@@AAV?$Array@PAULIB@@@@PBDPAUSEC@@23232323232@Z` | diff (aligned 770) |
| 0x00497f90 | 294 | `?RemoveStaleRefs_TCE@@YGXPAVIMAGE@@@Z` | diff (aligned 210) |
| 0x004980c0 | 368 | `?DisplayDiscardedPcon@@YGXPAUCON@@PAUNODE@@@Z` | diff (aligned 183) |
| 0x00498230 | 69 | `?Verbose_TCE@@YGXPAVIMAGE@@@Z` | diff (aligned 21) |
| 0x00498280 | 175 | `?InitEnmNode@@YGXPAVENM_NODE@@PAVIMAGE@@@Z` | diff (aligned 148) |
| 0x00498330 | 242 | `?FNextEnmNode@@YG_NPAVENM_NODE@@@Z` | diff (aligned 104) |
| 0x00498430 | 3 | `?EndEnmCon@@YGXPAVENM_CON@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmGrp@@YGXPAVENM_GRP@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmLib@@YGXPAVENM_LIB@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmMod@@YGXPAVENM_MOD@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmModExt@@YGXPAVENM_MOD_EXT@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmNode@@YGXPAVENM_NODE@@@Z` | MATCH |
| 0x00498430 | 3 | `?EndEnmSec@@YGXPAVENM_SEC@@@Z` | MATCH |
| 0x00498430 | 3 | `?Free@?$SafeStackAllocator@$0BAAA@@@UAEXPAX@Z` | MATCH |
| 0x00498440 | 205 | `??0?$Map@IIV?$HashClassCRC@I@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@KIVRvaTargetHashClass@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498440 | 205 | `??0?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff (aligned 138) |
| 0x00498510 | 169 | `?clear@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAEXXZ` | diff (aligned 137) |
| 0x004985c0 | 184 | `?add@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PBD@Z` | diff (aligned 147) |
| 0x00498680 | 225 | `?setSize@?$Array@UCORTCEInfo@@@@QAEHI@Z` | diff (aligned 174) |
| 0x00498770 | 169 | `?clear@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAEXXZ` | diff (aligned 137) |
| 0x00498820 | 184 | `?add@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAV?$Array@I@@@Z` | diff (aligned 147) |
| 0x004988e0 | 128 | `?remove@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@@Z` | diff (aligned 66) |
| 0x00498960 | 169 | `?clear@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAEXXZ` | diff (aligned 137) |
| 0x00498a10 | 184 | `?add@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAEHIPAUTkEmitTCEInfo@@@Z` | diff (aligned 147) |
| 0x00498ad0 | 301 | `?grow@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` | diff (aligned 158) |
| 0x00498ad0 | 301 | `?grow@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@IAEHXZ` | diff (aligned 158) |
| 0x00498c00 | 198 | `?find@?$Map@IIV?$HashClassCRC@I@@@@IBEHIPAI@Z` | diff (aligned 122) |
| 0x00498c00 | 198 | `?find@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@IBEHIPAI@Z` | diff (aligned 122) |
| 0x00498cd0 | 287 | `?grow@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@IAEHXZ` | diff (aligned 158) |
| 0x00498df0 | 90 | `?next@?$EnumMap@IIV?$HashClassCRC@I@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@KIVRvaTargetHashClass@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAGEV?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498df0 | 90 | `?next@?$EnumMap@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` | diff (aligned 112) |
| 0x00498e50 | 149 | `?transfer@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAPAV?$Array@I@@@Z` | diff (aligned 33) |
| 0x00498e50 | 149 | `?transfer@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAPBD@Z` | diff (aligned 33) |
| 0x00498ef0 | 149 | `?transfer@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAEHIPAPAUTkEmitTCEInfo@@@Z` | diff (aligned 33) |
| 0x0049e420 | 35 | `(static)` | diff |
| 0x0049ea50 | 35 | `(static)` | diff |
| 0x0049ed00 | 57 | `(static)` | diff |
| 0x0049ff90 | 35 | `(static)` | diff |
| 0x004a0600 | 22 | `(static)` | diff (aligned 10) |
| 0x004a0620 | 12 | `(static)` | MATCH |
| 0x004a0630 | 22 | `(static)` | diff (aligned 10) |
| 0x004a0650 | 22 | `(static)` | diff (aligned 10) |
| 0x004a0d10 | 91 | `(static)` | diff (aligned 91) |
| 0x004a0d70 | 25 | `(static)` | MATCH |
| 0x004a0d90 | 91 | `(static)` | diff (aligned 91) |
| 0x004a0df0 | 91 | `(static)` | diff (aligned 91) |

Status is the per-function line of the build above; "diff (aligned N)" is the instruction-level edit distance
of our bytes against the original's, MATCH is byte-identical. The static EH rows (0x49e420, 0x49ea50, 0x49ed00,
0x49ff90) are compiler-generated unwind funclets and `__ehhandler`s (shown as diff because the harness cannot bind
them by name); they come out of the functions that own them (Map::grow, ProcessRelocForTCE, DisplayDiscardedPcon,
RemoveStaleRefs_TCE), where DisplayDiscardedPcon's original uses a WSZTEMPUTF8 temporary we spell with
WszDupUtf8/HeapFree.

## Open

- Callees outside this module run with default conventions in a one-module build (PvAllocVirtHeap eax/edi,
  FreeVirtHeap eax, Map::find esi, PelementLookup_HT ebx/esi, ...): every function that calls them is off until the
  whole link is built (`tools/c2score.py --bin link.exe`).
- `find` hashes with `PDBCRC32::SigForPbCb(&k, 4, 0)`; the seed is a guess. LHashClass2 is `k >> 3` (confirmed in shared.obj).
- RemoveStaleRefs (15 parameters, three in registers) is the reconstruction least sure of its shape: which stub
  groups are discarded per library, and the pairs of (section, group name) arguments; the last two parameters are
  passed as NULL by both callers here.
- GRP has two section-like fields (+0x04 and +0x08): the exception test reads +0x08, the xdata test +0x04.
- MakeEdgePextFromISym ignores its EXTERNAL** and third parameter and reads the global at 0x4b2b24 (g_rgpextIsym).
- Map::~Map is inlined into the atexit destructors, as the original does, but the original keeps the out-of-line copy
  (0x47a170) for Map::grow's local; here grow inlines it too.
- ProcessRelocForTCE: 0x6b is the managed-symbol storage class; storage classes 2 and 0x69 queue an unresolved edge.
