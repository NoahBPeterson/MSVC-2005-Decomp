# globdf.obj first draft (src/c2/globdf.c)

63 functions, VAs 0x10b337b0..0x10b39c4c, all written and compiling. 6 of 64 MATCH.

Build: `python3 tools/ltcg.py c2.dll src/c2/globdf.c src/c2/bitvect.c --all-internal`

| VA | function | status |
|---|---|---|
| 10b337b0 | GdfResetRegionConstants | MATCH |
| 10b337f0 | GdfMarkRegionConstants | diff (132 of 241 bytes match) |
| 10b338f0 | GdfMarkRegionConstantsLoop | diff (1440 of 1704 bytes match) |
| 10b33fa0 | GdfInitFunc | diff (79 of 171 bytes match) |
| 10b34050 | GdfInitFlowGraph | diff (38 of 88 bytes match) |
| 10b340b0 | GdfInitFlowGraphNode | diff (695 of 785 bytes match) |
| 10b343d0 | GdfCalcUserSyms | diff (60 of 79 bytes match) |
| 10b34420 | GdfCalcUserNonEquivBaseSyms | diff (528 of 590 bytes match) |
| 10b34670 | GdfUpdateDeadKillForAliasedSyms | diff (442 of 528 bytes match) |
| 10b34880 | GdfCalcLiveDead | diff (134 of 145 bytes match) |
| 10b34920 | GdfUpdateLiveDead | diff (130 of 136 bytes match) |
| 10b349b0 | GdfInsertArtificialAssigns | diff (692 of 763 bytes match) |
| 10b34cb0 | GdfInsertArtificialAssign | diff (1240 of 1336 bytes match) |
| 10b351f0 | GdfRemoveArtificialAssigns | diff (67 of 70 bytes match) |
| 10b35240 | GdfInsertAssertions | diff (598 of 692 bytes match) |
| 10b35500 | GdfInsertAssertion | diff (890 of 1041 bytes match) |
| 10b35920 | GdfGetNaNSafeFloatAssertion | diff (22 of 25 bytes match) |
| 10b35940 | GdfRemoveAssertions | diff (67 of 70 bytes match) |
| 10b35990 | GdfAllocBitVector | diff (42 of 48 bytes match) |
| 10b359c0 | GdfCalcGenKillForLiveDead | diff (128 of 185 bytes match) |
| 10b35a80 | GdfUpdateGenKillForLiveDead | diff (248 of 220 bytes match) |
| 10b35b60 | GdfGenSym | diff (376 of 327 bytes match) |
| 10b35cb0 | GdfKillSym | diff (260 of 218 bytes match) |
| 10b35d90 | GdfGenAliases | diff (48 of 78 bytes match) |
| 10b35de0 | GdfFindStartOfLoop | diff (23 of 125 bytes match) |
| 10b35e60 | GdfModifyLoopBottomLiveOut | diff (2619 of 2746 bytes match) |
| 10b36920 | GdfRemoveDeadStores | diff (953 of 1137 bytes match) |
| 10b36da0 | GdfInstrLiveDead | diff (3529 of 3984 bytes match) |
| 10b37d30 | GdfNoteDeadStore | diff (14 of 97 bytes match) |
| 10b37da0 | GdfIsSymLive | MATCH |
| 10b37dc0 | GdfIsSymDead | MATCH |
| 10b37de0 | GdfSetSymLive | diff (390 of 321 bytes match) |
| 10b37f30 | GdfSetSymDead | diff (238 of 205 bytes match) |
| 10b38000 | GdfSetAliasSymsLive | diff (315 of 308 bytes match) |
| 10b38140 | GdfMarkNonDeadIndirs | MATCH |
| 10b38190 | GdfUpdateDeadIndirList | diff (217 of 210 bytes match) |
| 10b38270 | GdfFindNextLabelOrRealInstr | diff (87 of 91 bytes match) |
| 10b382d0 | GdfHandleExitGoto | diff (115 of 128 bytes match) |
| 10b38350 | GdfSdsuRestoreTemps (unnamed in the original) | diff (unbound: compiles, no symbol to compare) |
| 10b385a0 | GdfWvmRestoreSdsu | diff (314 of 392 bytes match) |
| 10b38730 | GdfBuildSdsu | diff (630 of 724 bytes match) |
| 10b38a10 | GdfInstrSdsu | diff (578 of 720 bytes match) |
| 10b38ce0 | GdfFindSingleUseSym | diff (108 of 124 bytes match) |
| 10b38d60 | GdfAvailableExpressions | diff (41 of 42 bytes match) |
| 10b38d90 | GdfZeroGenKillForAvail | MATCH |
| 10b38dc0 | GdfTermGenKillForAvail | MATCH |
| 10b38e50 | GdfCalcGenKillForAvail | diff (2 of 103 bytes match) |
| 10b38ec0 | GdfUpdateGenKillForAvail | diff (1069 of 1123 bytes match) |
| 10b39330 | GdfGenExprSym | diff (89 of 55 bytes match) |
| 10b39370 | GdfKillExpr | diff (100 of 131 bytes match) |
| 10b39400 | GdfKillAssigns | diff (95 of 115 bytes match) |
| 10b39480 | GdfKillAliasesSym | diff (37 of 64 bytes match) |
| 10b394c0 | GdfCalcAvail | diff (199 of 145 bytes match) |
| 10b39560 | GdfUpdateAvail | diff (94 of 99 bytes match) |
| 10b395d0 | GdfUpdateAvailConservative | diff (94 of 99 bytes match) |
| 10b39640 | GdfUpdateRangeAvail | diff (113 of 80 bytes match) |
| 10b39690 | GdfQueryCodeMotionInNestedLoops | diff (11 of 96 bytes match) |
| 10b396f0 | GdfCalcLoopAvail | diff (229 of 244 bytes match) |
| 10b397f0 | GdfUpdateLoopAvail | diff (162 of 226 bytes match) |
| 10b398e0 | GdfInteriorPtrSdsu | diff (362 of 398 bytes match) |
| 10b39a70 | GdfSDSUInterf | diff (59 of 102 bytes match) |
| 10b39ae0 | GdfSDSUInterfInstr | diff (176 of 156 bytes match) |
| 10b39b80 | GdfSDSUInterfHelper | diff (52 of 53 bytes match) |
| 10b39bc0 | GdfSDSUInterfLeafHelper | diff (133 of 137 bytes match) |

## Notes

- Hidden register arguments (LTCG) were resolved from disassembly where it mattered: SbvCalcDataFlow argument order, GdfGenAliases, GdfCalcLiveDead, GdfUpdateAvail/LoopAvail, GdfInsertArtificialAssigns. For the rest the argument lists are best guesses: GdfSetSymLive/Dead (leaf, live, dead), GdfSetAliasSymsLive (pas, dead, live), GdfInstrLiveDead/GdfInstrSdsu (the first two arguments are unused register slots), GdfSDSUInterf* third argument.
- Reconstructed rather than read: GdfMarkRegionConstantsLoop pass 3, GdfInsertAssertion (arm selection), the copy-merge tail of GdfInstrLiveDead (L_post), GdfCalcLoopAvail nested-loop seeding, and which set GdfInstrSdsu clears after a flow-producing intrinsic.
- GdfSdsuRestoreTemps is the unnamed function at 0x10b38350 (no public symbol), called by GdfWvmRestoreSdsu.
- Local declarations (types, overlays, globals, prototypes) are at the top of globdf.c under the heading to merge into the shared headers; nothing in the shared headers was edited.
- Static helpers (not in the original as separate functions, inlined there): GdfLabelBlock, GdfSetOverlapping, GdfDropCandidates, GdfSplitDefToTmp, GdfSpliceTreeBefore.
