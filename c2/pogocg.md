# pogocg.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/pogocg.c: all 22 functions of pogocg.obj written and compiling; 3 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/pogocg.c src/c2/bitvect.c --all-internal

Types, field overlays (AT8/AT16/AT32/ATP raw offsets and named macros), globals and prototypes the shared headers lack
are in the "local declarations" block at the top of pogocg.c, each marked with the header it belongs in. No shared header was edited.

pogocg.obj is the PGO call graph: PogoCgInitCallGraph gives every function a CGNODE and a PGO verdict, PogoCgExamineFunc counts instructions and classifies flow, PogoCgEnumCallGraphPaths numbers the acyclic call paths (path space), PogoCgWriteCallGraph / PogoCgReadPGDCallgraphInfo persist and restore it in the .pgd.

Notes: Ghidra's output for this module is badly polluted by register reuse (extraout_* variables and a few unaff_/in_ register parameters), so several variable roles were reconstructed from the disassembly and by reading the neighbouring functions: the flow-kind state machine in PogoCgExamineFunc (kind 0/1/2/4), the callee argument order of CgAddCallee (c2sigs) and the SBV operands of PogoCgInlBenefit (the set at CGNODE+0x68 and the two it is intersected with are guesses). CGNODE fields past 0x7e (il.h leaves them raw) are named with CG_* macros in the local block. CgBottomUpOrder's argument in PogoCgExamineCallGraph was not read (1 is passed). Guessed: the inline-saving record layout (INLSAVINGS/PGDSAV), the .pgd node/callee records, the names of the globals without a symbol.

| VA | bytes | status | function |
|---|---|---|---|
| 10c9fc70 | 30 | MATCH | PogoCgDontProfile |
| 10c9fc90 | 934 | diff (aligned 744) | PogoCgInitCallGraph |
| 10ca0040 | 443 | diff (aligned 346) | PogoCgPrePass |
| 10ca0200 | 1719 | diff (aligned 1379) | PogoCgExamineFunc |
| 10ca08c0 | 599 | diff (aligned 461) | PogoCgExamineCallGraph |
| 10ca0b20 | 106 | diff (aligned 53) | PogoCgPrePassNoLTCG |
| 10ca0b90 | 310 | diff (aligned 107) | PogoCgCreateThunk |
| 10ca0cd0 | 146 | diff (aligned 91) | PogoCgDuplicateInternalSymbol |
| 10ca0d70 | 385 | diff (aligned 226) | PogoCgInitOrderList |
| 10ca0f00 | 63 | MATCH | PogoCgGenerateLTCGOrderList |
| 10ca0f40 | 1168 | diff (aligned 1050) | PogoCgWriteCallGraph |
| 10ca13d0 | 776 | diff (aligned 640) | PogoCgEnumCallGraphPaths |
| 10ca16e0 | 234 | diff (aligned 110) | PogoCgDetermineAttributes |
| 10ca17d0 | 92 | diff (aligned 9) | PogoCgInitCallGraphPaths |
| 10ca1830 | 78 | diff (aligned 84) | PogoCgAddImportEntries |
| 10ca1880 | 82 | diff (aligned 110) | PogoCgBottomUpVirtualCallees |
| 10ca18e0 | 55 | diff (aligned 6) | PogoCgFindCallGraphCallee |
| 10ca1920 | 22 | MATCH | PogoCgFindCallGraphCallSite |
| 10ca1940 | 1008 | diff (aligned 732) | PogoCgInlBenefit |
| 10ca1d30 | 349 | diff (aligned 391) | PogoCgBuildPogoSymIdToSsrMap |
| 10ca1e90 | 875 | diff (aligned 587) | PogoCgReadPGDCallgraphInfo |
| 10ca2200 | 218 | diff (aligned 204) | PogoCgEstimateRunTimeConstraints |
