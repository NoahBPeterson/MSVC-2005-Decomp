# dag.obj (src/c2/dag.c)

c2.dll's instruction dependence graph (scheduler, tail merging): 26 functions (0x10b1bc70..0x10b1d502), 6131 bytes.
First draft: all 26 written in address order, all compile; **3 MATCH** (the folded `xor eax,eax; ret 4` stubs).

## Build

    python3 tools/ltcg.py c2.dll src/c2/dag.c src/c2/bitvect.c --all-internal

Types and globals the module needs but the shared headers lack are in the "local declarations" block at the top of
dag.c (DAGGRAPH, DAGREF, DEP_* edge kinds, graph.obj/schedmd.obj/stack.obj prototypes, SchPId/SchDefStall).

## Per function

| va | function | status |
|---|---|---|
| 10b1bc70 | DagCreateGraph | diff (14.00 stores 0 for both ctors; we store the arguments) |
| 10b1bcc0 | DagInitializeGraph | diff |
| 10b1be00 | DagBuildGraph | diff |
| 10b1c3f0 | DagMakeTrueDeps | diff |
| 10b1c4d0 | DagMakeAntiOutputDeps | diff |
| 10b1c5f0 | DagFreeSymbolLists | diff |
| 10b1c650 | DagCreateNode | diff |
| 10b1c740 | DagMakeDep | diff |
| 10b1c790 | DagRemoveDep | diff |
| 10b1c7d0 | DagMakeOrUpdateDep | diff (original is the 39-byte loop; ours inlined DagMakeDep) |
| 10b1c800 | DagMakeControlPoint | diff |
| 10b1c920 | DagMakeBackwardControlDep | diff (original open-codes the edge insertion) |
| 10b1c9c0 | DagMakeForwardControlDep | diff (same) |
| 10b1ca60 | DagAddSymRef | diff |
| 10b1cab0 | DagAddSymDef | diff |
| 10b1cb00 | DagAddRegsetRef | diff (original inlines SbvNext) |
| 10b1cc10 | DagAddRegsetDef | diff (same) |
| 10b1cd20 | DagChkSymRefs | diff |
| 10b1cdd0 | DagChkSymDefs | diff |
| 10b1cf60 | DagChkRegsetDefs | diff (SbvNext inlined in the original) |
| 10b1d030 | DagChkRegsetRefs | diff |
| 10b1d0f0 | DagChkMemrefRefs | diff |
| 10b1d2d0 | DagChkMemrefDefs | diff |
| 10b1d500 | DagGetNoFuncUnit / DagGetNoLatency / LiMdWvmPrintSegEnd | MATCH (one folded stub) |

## Notes

- Edge kind bits (DEP_*) are inferred from the call sites: 1 true, 2 anti, 4 output (registers), 0x20 symbol def
  ordering, 0x40/0x80 anti/output through memory or address-taken symbols, 0x2000 volatile order, 0x80000 control.
- DagBuildGraph's `end` argument is only handed to SchmdPseudoCCDef (via DagMakeAntiOutputDeps).
- The helpers DagFindDep / DagNewRef are the original's open-coded edge search and free-list pop.
- Blockers to matching: the original open-codes the "find edge or make it" loop and inlines DagMakeDep and SbvNext
  at many sites; the Itf*/Schmd* callees are unresolved in a probe link.
