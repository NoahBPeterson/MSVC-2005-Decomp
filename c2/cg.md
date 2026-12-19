# cg.obj: status

`src/c2/cg.c` holds all 38 functions of c2.dll's cg.obj (0x10b05240 to 0x10b0738f, 8,225 bytes), in address order: the
call graph (CGNODE callee/caller lists, recursion detection, bottom-up order, unreferenced-function removal) and the
double-align (frame alignment) decision over it. First draft: every function is written from the disassembly and
Ghidra C and compiles; nothing is tuned beyond that.

**38 of 38 written and compiling; 5 MATCH.**

CgFinalDoubleAlignDecision (0x10b06b00) is the tail CgHoistForceAlign jumps to; Ghidra merges the two, the source
here calls it at the end of CgHoistForceAlign. New types (CGCALLEE, CGCALLER, CGCALLSITE, CGEDGE, CGINFO) and the
module globals are declared at the top of cg.c for merging into il.h / opt.h.

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/cg.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b05240 | 28 | MATCH | CgFindNode |
| 10b05260 | 80 | diff (40 diff aligned) | CgAddNode |
| 10b052b0 | 130 | diff (37 diff aligned) | CgRemoveNode |
| 10b05340 | 195 | diff (256 diff aligned) | CgAddCallee |
| 10b05410 | 92 | diff (72 diff aligned) | CgAddCaller |
| 10b05470 | 152 | diff (154 diff aligned) | CgAddVirtualCallee |
| 10b05510 | 175 | diff (217 diff aligned) | CgRemoveCallees |
| 10b055c0 | 150 | diff (83 diff aligned) | CgRemoveCallee |
| 10b05660 | 66 | diff (16 diff aligned) | CgRemoveCaller |
| 10b056b0 | 523 | diff (364 diff aligned) | CgBuildCallGraph |
| 10b058c0 | 349 | diff (239 diff aligned) | CgIdentifyNodeRecursion |
| 10b05a20 | 17 | MATCH | CgCalleeStackTop |
| 10b05a40 | 77 | diff (59 diff aligned) | CgCalleeStackPush |
| 10b05a90 | 79 | diff (30 diff aligned) | CgIdentifyRecursion |
| 10b05ae0 | 117 | MATCH | CgMarkInstantiateAndPropagate |
| 10b05b60 | 98 | diff (95 diff aligned) | CgPropagateInstantiate |
| 10b05bd0 | 526 | diff (346 diff aligned) | CgBottomUpOrder |
| 10b05de0 | 701 | diff (563 diff aligned) | CgRemoveUnreachable |
| 10b060a0 | 135 | diff (87 diff aligned) | CgPropagateReferenced |
| 10b06130 | 82 | diff (37 diff aligned) | CgCanForceDoubleAlign |
| 10b06190 | 57 | MATCH | CgPropagateCannotForceDoubleAlign |
| 10b061d0 | 123 | diff (9 diff aligned) | CgAnnotateEdgeWeight |
| 10b06250 | 81 | MATCH | CgEnumCallGraph |
| 10b062b0 | 31 | diff (6 diff aligned) | CgGetCallerEdge |
| 10b062d0 | 31 | diff (6 diff aligned) | CgGetCalleeEdge |
| 10b062f0 | 51 | diff (41 diff aligned) | CgGetCallGraphEdge |
| 10b06330 | 179 | diff (21 diff aligned) | CgAddCallGraphEdge |
| 10b063f0 | 360 | diff (234 diff aligned) | CgDoubleAlignInit |
| 10b06560 | 968 | diff (732 diff aligned) | CgDoubleAlignCollectInfo |
| 10b06930 | 213 | diff (125 diff aligned) | CgAnnotateCallGraph |
| 10b06a10 | 236 | diff (133 diff aligned) | CgComputeAccumWeight |
| 10b06b00 | 641 | diff (388 diff aligned) | CgFinalDoubleAlignDecision |
| 10b06d90 | 321 | diff (152 diff aligned) | CgHoistForceAlign |
| 10b06ee0 | 167 | diff (186 diff aligned) | CgRecursiveNodeDoubleAlign |
| 10b06f90 | 588 | diff (448 diff aligned) | CgNewDoubleAlignDecision |
| 10b071e0 | 49 | diff (19 diff aligned) | CgAddToOrderList |
| 10b07220 | 56 | diff (85 diff aligned) | CgReverseOrderList |
| 10b07260 | 301 | diff (49 diff aligned) | CgMoveCallees |
