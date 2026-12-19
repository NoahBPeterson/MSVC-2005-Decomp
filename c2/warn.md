# warn.obj (c2.dll) first draft

Source: `F:\SP\vctools\compiler\utc\...\warn.obj` (flow-graph warnings C4700/4701/4702/4715/4716/4722, warning pragmas, virtual constant fold of compares). 43 functions, 12554 bytes, all written in `src/c2/warn.c`, all compiling.
2 MATCH. Build: `python3 tools/ltcg.py c2.dll src/c2/warn.c src/c2/bitvect.c --all-internal`

| function | VA | orig bytes | status |
|---|---|---|---|
| @WrnEmitWarnings@4 | 10bf7e00 | 322 | diff |
| @WrnUninitSyms@4 | 10bf7f50 | 241 | diff |
| @EnumerateAutomatics@0 | 10bf8050 | 112 | diff |
| @WrnAddToSymList@8 | 10bf80c0 | 62 | diff |
| @WrnUninitGenKill@8 | 10bf8100 | 771 | diff |
| @WrnUninitGenKillCatch@12 | 10bf8410 | 135 | diff |
| @WrnUninitGenKillIntrinsic@20 | 10bf84a0 | 120 | diff |
| @WrnUninitGenKillDstSym@16 | 10bf8520 | 130 | diff |
| @WrnUninitGenKillSrcSym@20 | 10bf85b0 | 119 | diff |
| @WrnIsEmptyClass@8 | 10bf8630 | 44 | diff |
| @WrnUninitGenKillSrcDataAddr@16 | 10bf8660 | 218 | diff |
| @PropagateSetsForwards@8 | 10bf8740 | 602 | diff |
| @PropagateSetsBackwards@4 | 10bf89a0 | 544 | diff |
| @ComputeMinimalSets@4 | 10bf8bc0 | 46 | diff |
| @EmitUninitWarnings@16 | 10bf8bf0 | 125 | diff |
| @WalkBlockAndEmit4700@20 | 10bf8c70 | 619 | diff |
| @False4700@12 | 10bf8ee0 | 249 | diff |
| @Emit4701@12 | 10bf8fe0 | 650 | diff |
| @RecursivelyFindUseWithoutDef@12 | 10bf9270 | 778 | diff |
| @ApparentlyLegalUseBeforeDef@8 | 10bf9580 | 251 | diff |
| @WrnIsMMIntrinProvidesDefOfArg@8 | 10bf9680 | 240 | MATCH |
| @WrnIsPackedBitfieldIntrin@4 | 10bf9770 | 57 | diff |
| @WrnIsMMIntrinApparentlyLegalUseBeforeDef@8 | 10bf97b0 | 354 | diff |
| @WrnPrepareFlowGraph@4 | 10bf9920 | 120 | diff |
| @WrnFixExitGotoArcs@4 | 10bf99a0 | 68 | diff |
| @WrnFixWVMEhFlow@4 | 10bf99f0 | 93 | diff |
| @WrnRemoveFalseWVMFlow@8 | 10bf9a50 | 95 | diff |
| @WrnUnreachable@4 | 10bf9ab0 | 644 | diff |
| @WrnReturn@4 | 10bf9d40 | 263 | diff |
| @WrnMarkReturnBlocks@8 | 10bf9e50 | 1239 | diff |
| @WrnIgnoreArcs@8 | 10bfa330 | 162 | diff |
| @WrnReturnEmitWarning@8 | 10bfa3e0 | 120 | diff |
| @WrnInjectReturn0@16 | 10bfa460 | 619 | diff |
| @WrnFixUpReturnGotoLabels@12 | 10bfa6d0 | 384 | diff |
| @WrnVirtualConstantFoldCompareMarkArcs@8 | 10bfa850 | 421 | diff |
| @WrnVirtualConstantFoldComparePropagateVisited@4 | 10bfaa00 | 109 | MATCH |
| @WrnVirtualConstantFoldCompare@4 | 10bfaa70 | 27 | diff |
| @WrnCanonicalizeWarnPragmas@4 | 10bfaa90 | 212 | diff |
| @WrnInsertWarnPragmas@4 | 10bfab70 | 448 | diff |
| @WrnRemoveWarnPragmas@4 | 10bfad30 | 203 | diff |
| @WrnHasDefOfAutoSym@8 | 10bfae00 | 239 | diff |
| @WrnQuestionIsC4701@8 | 10bfaef0 | 166 | diff |
| @WrnNoReturn@4 | 10bfafa0 | 133 | diff |

Notes
- Local declarations (fields of SYM +0x34, BLOCK 0x2c..0x4c dataflow sets, INSTRHDR +0x1c/+0x1d marks, WRNSYMLIST, WRNPOOL, externs) are in the block at the top of warn.c, to merge into il.h / opt.h / c2.h.
- Parameter order follows tools/c2sigs.py except WrnHasDefOfAutoSym, where the 14.00 code takes the sym in ecx and the tuple in edx (15.00 names list TUPLE*, SYM*).
- Unresolved arguments (marked [I] in the file): the `int` parameters of PropagateSetsForwards / EmitUninitWarnings / WalkBlockAndEmit4700, the opcodes' pragma names (0x305/0x306/0x309/0x30a/0x310), the TupMakeReturn insertion point in WrnInjectReturn0.
- Inlining: c2 inlined WrnRemoveWarnPragmas / SbvCreateFrom-style helpers differently from our build (wrong callee reports in WrnEmitWarnings, WrnUninitSyms, WrnReturn); the set-propagation loops use SbvFree/SbvFreeList calls where c2 inlined them.
