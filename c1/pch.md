# pch.obj: status

`src/c1/pch.cpp` holds all 34 functions of c1.dll's pch.obj (0x10a4afb0 to 0x10a50260, 19,580 bytes): precompiled
headers. First draft: every function is written, faithful to the decompile and the disassembly (record layouts,
message numbers, option comparisons), and compiles and links in the c2score-style probe link. None is byte-matched yet.

**34 of 34 written and compiling; 0 of 34 MATCH.** (The scorer also lists VirtualHeap::AllocEven from c1.h, not ours.)

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/pch.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | orig bytes | ours | status | function |
|---|---|---|---|---|
| 10a4afb0 | 69 | 48 | diff (aligned 60) | ?PchWriteDirHd@@YIXW4PchDirKind_t@@JJ@Z |
| 10a4b000 | 118 | 96 | diff (aligned 112) | ?PchWriteDirString@@YIXW4PchDirKind_t@@JPAE@Z |
| 10a4b080 | 295 | 303 | diff (aligned 89) | ?PchDirx@@YI?AW4PchXResCode_t@@W4PchDirKind_t@@JPAE@Z |
| 10a4b1b0 | 533 | 528 | diff (aligned 532) | ?PchDirDefine@@YI?AW4PchXResCode_t@@PAE0G@Z |
| 10a4b3d0 | 140 | 112 | diff (aligned 78) | ?PchDirifeval@@YIJJ@Z |
| 10a4b460 | 179 | 176 | diff (aligned 101) | ?PchXSetMfile@@YIXXZ |
| 10a4b520 | 371 | 320 | diff (aligned 318) | ?PchDirLex@@YI?AW4PchXResCode_t@@XZ |
| 10a4b6a0 | 90 | 48 | diff (aligned 74) | ?PchTimeStamp@@YIKPAE@Z |
| 10a4b700 | 212 | 268 | diff (aligned 226) | ?PchDirInclude@@YI?AW4PchXResCode_t@@PAE@Z |
| 10a4b7e0 | 33 | 110 | diff (aligned 114) | ?PchDirPath@@YIXPAEH@Z |
| 10a4b810 | 406 | 415 | diff (aligned 185) | ?PchXCreate@@YIXXZ |
| 10a4b9b0 | 663 | 656 | diff (aligned 173) | ?PchXRecover@@YI?AW4PchXResCode_t@@XZ |
| 10a4bc50 | 145 | 144 | diff (aligned 61) | ?PchX@@YI?AW4PchXResCode_t@@XZ |
| 10a4bcf0 | 1309 | 1320 | diff (aligned 746) | ?PchXInit@@YIXXZ |
| 10a4c210 | 581 | 240 | diff (aligned 511) | ?DumpRun@CapturePdb@@CIXXZ |
| 10a4c460 | 259 | 192 | diff (aligned 110) | ?SaveToPch@CapturePdb@@SAHPBXJ@Z |
| 10a4c570 | 680 | 368 | diff (aligned 564) | ?RestoreFromPch@CapturePdb@@SIXPADJ@Z |
| 10a4c820 | 213 | 208 | diff (aligned 186) | ?PchCheckDefs@@YIXXZ |
| 10a4c900 | 2422 | 2304 | diff (aligned 1070) | ?PchFinishUse@@YIX_N@Z |
| 10a4d280 | 1035 | 1035 | diff (aligned 40) | ?PchUseCheck@@YI_N_N@Z |
| 10a4d690 | 1057 | 1241 | diff (aligned 809) | ?PchUse@@YIXXZ |
| 10a4dac0 | 445 | 368 | diff (aligned 268) | ?OpenExpFile@@YIXXZ |
| 10a4dc80 | 1931 | 1632 | diff (aligned 2370) | ?SetUpPchFile@@YIXXZ |
| 10a4e410 | 1215 | 1289 | diff (aligned 583) | ?PchCreate@@YIXXZ |
| 10a4e8d0 | 299 | 326 | diff (aligned 160) | ?PchInterrupt@@YIXXZ |
| 10a4ea00 | 204 | 160 | diff (aligned 119) | ?PchCopyFile@@YIJPAU_iobuf@@0J@Z |
| 10a4ead0 | 657 | 608 | diff (aligned 325) | ?FinishPchSetup@@YIXXZ |
| 10a4ed70 | 333 | 333 | diff (aligned 119) | ?PchAppendIL@@YIXXZ |
| 10a4eec0 | 184 | 186 | diff (aligned 21) | ?PchFinishSbr@@YIX_N@Z |
| 10a4ef80 | 498 | 464 | diff (aligned 455) | ?PchCopyIL@@YIX_N@Z |
| 10a4f180 | 293 | 301 | diff (aligned 115) | ?PchFindDir@@YI_NIPAE_N@Z |
| 10a4f2b0 | 2035 | 2155 | diff (aligned 1502) | ?ValidatePersistentPch@@YI_NXZ |
| 10a4fab0 | 693 | 712 | diff (aligned 1096) | ?PchInitPersistentCreate@@YIXXZ |
| 10a4fd70 | 297 | 305 | diff (aligned 231) | ?PchMangleName@@YIPADPADPAE@Z |
| 10a4fea0 | 226 | 238 | diff (aligned 177) | ?PchMakeSymName@@YIHPBD@Z |
| 10a4ff90 | 37 | 39 | diff (aligned 12) | ?PchMarkSymbol@@YIXXZ |
| 10a4ffc0 | 206 | 206 | diff (aligned 118) | ?PchAddInclude@@YIXXZ |
| 10a50090 | 158 | 158 | diff (aligned 9) | ?ReleaseMemFiles@@YIXXZ |
| 10a50130 | 174 | 190 | diff (aligned 282) | ??$ListItemsCopy@PAX@@YIPAU?$s_list@PAX@@PAU0@W4lifetime_e@@P6IPAXPAX1@Z@Z |
| 10a501e0 | 128 | 128 | diff (aligned 67) | ?ClosePDBFile@PDBManager_t@@QAE_NXZ |
The six `static` rows (no PDB name) are bound by marker: 0x10a4eec0 PchFinishSbr, 0x10a4f180 PchFindDir,
0x10a4fd70 PchMangleName, 0x10a4fea0 PchMakeSymName, 0x10a4ff90 PchMarkSymbol, 0x10a4ffc0 PchAddInclude.

## Notes and blockers

- Declarations the module needs are in a block at the top of pch.cpp ("local declarations: to merge into the shared
  headers"): PchHd_s / PchC_s / PchS_s (field names ours; offsets from the code), memfile_t (a chain of 0x800-byte
  blocks), PchDir_s records {kind, cb, val, data}, PDBManager_t, PdbIface, SBR, IncrParseMgr (vtable slots by
  offset, names ours), ILSink, s_list/s_listIter, Filename, SymbolTableManager_t. Other modules' versions win when
  merged.
- Private members of other classes (HeapManager::InitPCHLifeHeaps/DestroyPCHLifeHeaps, SBR::pSbrEnabled, WorkList_t,
  CapturePdb, CryptAPIWrapper) are reached through `c2root_access<9001>` (befriended by LTCG_ROOTS).
- `TokenStreamStack::setCurrentLineNumber` cannot be declared (c1.h defines the class without it): called through
  the free-function stand-in `TokenStreamStack_setCurrentLineNumber` (unresolved in the probe link). The header
  needs the member.
- Folded or reordered arguments (from the disassembly): PchDirx's third `long` (always 0, callers pass kind in edx);
  PchWriteDirHd writes {third, second, first}; PchCopyFile(src ebx, dst stack, cb eax) with cb 0x7fffffff for
  "everything"; mfflush(mf, fp, dst). ListItemsCopy is called with pstrdup, LIFE_0, which LTCG inlines.
- Guesses to check when matching: OpenPDBFile's `ulong*` argument (passed 0), QueryPDBName's buffer argument,
  CVTSInit's first bool, the `this` of MRMgr_t / MetaDataEmitter calls (the original reuses a stale register),
  field names of PchC_s bytes (m_b08.. are option bytes), which PCH header fields are sizes vs offsets.
- Constant-folded callers of PchDirx (val), PchWriteDirString and friends need a `probe_pch.cpp` to get the original
  register assignments; not written for this draft.
- Frame alignment from error.obj callees (format is variadic with doubles) is still missing (probe_error.cpp not
  linked in this run), which shows as extra differences in PchXRecover, PchXInit, PchFinishUse.
