# dbg.obj (link.exe 0x432690-0x435128)

The debug-information writer: PDB open/close/strip/commit, DBI create/open/close, per-module PDB records (symbols,
types, lines, section contributions, publics), link info, the FPO/PDATA/XDATA/XFIXUP/OMAP/section-header DBG streams
and the PDB file name. Source: `src/link/dbg.cpp`. First draft, 2026-12-13: **51 of 51 functions written, 51
compiling, 0 MATCH** (all rows below are `diff`; second number is the aligned-instruction similarity).

Build (needs /EHsc: DBG_AddLinkInfo has an EH state table, the inline Buffer destructor):

    python3 tools/ltcg.py link.exe src/link/dbg.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

Notes
- The mspdb80 interfaces (PDB, DBI, TPI, Mod, DBG) are local abstract classes with padded vtable slots (offset/4);
  only the slots this module calls are named. Names/argument lists follow pdb.h from memory where the call could be
  matched (QueryLastErrorExW 0x48, QueryPDBNameExW 0x4c, CopyToW 0x54, OpenDBI 0x1c, ...); the others are guesses.
- The module's own state (PDB, DBI, current Mod, TPI, the DBG pointers at 0x4a6288..0x4a62b0) are file-local statics.
- 0x434670: six functions share one body (ICF): the failure tail of a PDB call, `QueryLastErrorExW` then OOM or
  the 0x526 "unexpected PDB error" Fatal. The arguments are unused; the names come from the PDB publics.
- DBG_AddTypesMod is likewise only the error-handling tail of Mod::AddTypes (its type buffer and size are unused).
- DBG_AddPublicDBI/Mod: in the original the stack arguments read are not the ones the signature suggests (isect and
  off feed AddPublic2 in a different order than I could reproduce); written with the natural order.
- Local declarations (IMAGE, MOD, LIB, CON, MI, Map, Buffer, LINK_INFO, PDB interfaces) sit at the top of the .cpp
  under "local declarations: to merge into the shared headers".
- Not reproduced: LTCG custom conventions of the callers' side (regs: comments mark them), the EH funclet of
  DBG_AddLinkInfo (compiled, unbound by name), 8-byte stack alignment.

| va | size | status | function |
|---|---|---|---|
| 0x00432690 | 43 | diff (aligned 75) | `?PDBError@@YGXPAUMOD@@JPBG@Z` |
| 0x004326c0 | 604 | diff (aligned 66) | `?DBG_OpenPDB@@YGXPAVIMAGE@@PBG@Z` |
| 0x00432920 | 211 | diff (aligned 187) | `?DBG_ClosePDB@@YGXPBG@Z` |
| 0x00432a00 | 358 | diff (aligned 79) | `?DBG_StripPDB@@YGXPBG0@Z` |
| 0x00432b70 | 156 | diff (aligned 60) | `?DBG_CommitPDB@@YGXXZ` |
| 0x00432c10 | 96 | diff (aligned 26) | `?DBG_SetLazyTypes@@YGXXZ` |
| 0x00432c70 | 335 | diff (aligned 209) | `?DBG_CreateDBI@@YGXPAVIMAGE@@@Z` |
| 0x00432dc0 | 323 | diff (aligned 148) | `?DBG_OpenDBI@@YGXPAVIMAGE@@@Z` |
| 0x00432f10 | 188 | diff (aligned 97) | `?DBG_CloseDBI@@YGXXZ` |
| 0x00432fd0 | 214 | diff (aligned 147) | `?DBG_AddThunkMapDBI@@YGXPAKKKGKPAUSO@@G@Z` |
| 0x004330b0 | 192 | diff (aligned 81) | `?DBG_AddPublicDBI@@YGXPBD_NGK@Z` |
| 0x00433170 | 1046 | diff (aligned 1081) | `?DBG_AddLinkInfo@@YGXPAVIMAGE@@@Z` |
| 0x00433590 | 114 | diff (aligned 49) | `?PmiLookupCachedMods@@YGPAUMI@@PAUMOD@@@Z` |
| 0x00433610 | 259 | diff (aligned 18) | `?CvMachine@@YGGG@Z` |
| 0x00433720 | 191 | diff (aligned 175) | `?DBG_AddObjAndCompileRecord@@YGXGPBD@Z` |
| 0x004337e0 | 368 | diff (aligned 238) | `?DBG_OpenMod@@YGXPAUMOD@@PAVIMAGE@@@Z` |
| 0x00433950 | 312 | diff (aligned 93) | `?DBG_CloseModError@@YGXPAUMOD@@@Z` |
| 0x00433a90 | 76 | diff (aligned 38) | `?DBG_CloseCachedMod@@YGXPAULIB@@@Z` |
| 0x00433ae0 | 74 | diff (aligned 60) | `?DBG_CloseMod@@YGXPAUMOD@@PAVIMAGE@@@Z` |
| 0x00433b30 | 686 | diff (aligned 281) | `?DBG_AddTypesMod@@YG?AW4ERROR_TYPES@@PAUCON@@PBXK_N@Z` |
| 0x00433de0 | 337 | diff (aligned 211) | `?DBG_AddSymbolsMod@@YGXPAXKPAUCON@@@Z` |
| 0x00433f40 | 192 | diff (aligned 81) | `?DBG_AddPublicMod@@YGXPAVIMAGE@@PBD_NGK@Z` |
| 0x00434000 | 193 | diff (aligned 138) | `?DBG_AddLinesMod@@YGXPBGGKKKKPAXK@Z` |
| 0x004340d0 | 180 | diff (aligned 96) | `?DBG_AddSecContribMod@@YGXGKKKKK@Z` |
| 0x00434190 | 788 | diff (aligned 958) | `?DeterminePDBFilename@@YGPAGPAVIMAGE@@PBG1@Z` |
| 0x004344b0 | 144 | diff (aligned 65) | `?DBG_OpenFpo@@YGXXZ` |
| 0x00434540 | 157 | diff (aligned 94) | `?DBG_CloseFpo@@YGXXZ` |
| 0x004345e0 | 137 | diff (aligned 56) | `?DBG_ClearFpo@@YGXXZ` |
| 0x00434670 | 100 | diff (aligned 43) | `?DBG_AppendSectionHdr@@YGXKPBU_IMAGE_SECTION_HEADER@@@Z` |
| 0x00434670 | 100 | diff (aligned 43) | `?DBG_AppendFpo@@YGXKPBU_FPO_DATA@@@Z` |
| 0x00434670 | 100 | diff (aligned 43) | `?DBG_AppendXdata@@YGXKPBE@Z` |
| 0x00434670 | 100 | diff (aligned 43) | `?PmodDBIOpenMod@@YGPAUMod@@PBG0@Z` |
| 0x00434670 | 100 | diff (aligned 43) | `?DBG_AppendPdata@@YGXKPBE@Z` |
| 0x00434670 | 100 | diff (aligned 43) | `?DBG_QueryNextFpo@@YGXKPAU_FPO_DATA@@@Z` |
| 0x004346e0 | 144 | diff (aligned 65) | `?DBG_OpenPdata@@YGXXZ` |
| 0x00434770 | 157 | diff (aligned 94) | `?DBG_ClosePdata@@YGXXZ` |
| 0x00434810 | 137 | diff (aligned 56) | `?DBG_ClearPdata@@YGXXZ` |
| 0x004348a0 | 144 | diff (aligned 65) | `?DBG_OpenXdata@@YGXXZ` |
| 0x00434930 | 157 | diff (aligned 94) | `?DBG_CloseXdata@@YGXXZ` |
| 0x004349d0 | 137 | diff (aligned 56) | `?DBG_ClearXdata@@YGXXZ` |
| 0x00434a60 | 144 | diff (aligned 65) | `?DBG_OpenXFixup@@YGXXZ` |
| 0x00434af0 | 157 | diff (aligned 94) | `?DBG_CloseXFixup@@YGXXZ` |
| 0x00434b90 | 137 | diff (aligned 56) | `?DBG_ClearXFixup@@YGXXZ` |
| 0x00434c20 | 155 | diff (aligned 71) | `?DBG_AppendXFixup@@YGXKPBUXFIXUP@@@Z` |
| 0x00434cc0 | 268 | diff (aligned 253) | `?DBG_DeleteOmap@@YGXXZ` |
| 0x00434dd0 | 175 | diff (aligned 81) | `?DBG_CloseOmap@@YGX_N@Z` |
| 0x00434e80 | 155 | diff (aligned 68) | `?DBG_ClearOmap@@YGX_N@Z` |
| 0x00434f20 | 144 | diff (aligned 65) | `?DBG_OpenSectionHdr@@YGXXZ` |
| 0x00434fb0 | 157 | diff (aligned 94) | `?DBG_CloseSectionHdr@@YGXXZ` |
| 0x00435050 | 137 | diff (aligned 56) | `?DBG_ClearSectionHdr@@YGXXZ` |
| 0x004350e0 | 73 | diff (aligned 44) | `?DBG_NoteDiscardedRVAs@@YGXXZ` |
