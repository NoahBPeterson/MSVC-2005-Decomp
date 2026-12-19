# ltcg.obj (LTCG front end) (src/c2/ltcg.c)

First draft: every function written from the Ghidra C and the disassembly, in original address order, and compiling.
**0 MATCH of 37** (first draft; no byte-matching effort). Workflow: docs/c2/decomp.md.

## Build

    python3 tools/ltcg.py c2.dll src/c2/ltcg.c src/c2/bitvect.c --all-internal

Output of the last run: work/decomp/ltcg_parts/ltcg.txt.

## Status (aligned = instruction-level diff, lower is closer)

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10b8b4d0 | @LtcgCilToObj@8 | 1276 | 879 diff  aligned 776 |
| 10b8b9d0 | @LtcgWriteCilObjHeader@12 | 89 | 74 diff  aligned 72 |
| 10b8ba30 | @CilToObj@12 | 331 | 208 diff  aligned 140 |
| 10b8bb80 | @CilWriteFlags@8 | 672 | 545 diff  aligned 557 |
| 10b8be20 | @LtcgProcessIlObj@20 | 327 | 189 diff  aligned 104 |
| 10b8bf70 | @LtcgProcessMSIlExe@24 | 331 | 204 diff  aligned 254 |
| 10b8c0c0 | @LtcgNewObj@4 | 191 | 124 diff  aligned 154 |
| 10b8c180 | @LtcgProcessSection@12 | 640 | 507 diff  aligned 638 |
| 10b8c400 | @LtcgInlClassify@0 | 76 | 52 diff  aligned 104 |
| 10b8c450 | @LtcgReportMessage@8 | 103 | 88 diff  aligned 54 |
| 10b8c4c0 | @LtcgMarkExtRef_OneSym@4 | 72 | 66 diff  aligned 30 |
| 10b8c510 | @LtcgMarkExtRefSyms@8 | 79 | 66 diff  aligned 89 |
| 10b8c560 | @LtcgGetNextSym@4 | 468 | 384 diff  aligned 615 |
| 10b8c740 | @LtcgGetSymDefaultName@8 | 94 | 68 diff  aligned 22 |
| 10b8c7a0 | @LtcgGetSymType@12 | 104 | 37 diff  aligned 32 |
| 10b8c810 | @LtcgCleanupPreviousModule@0 | 84 | 1 diff  aligned 5 |
| 10b8c870 | @LtcgReadGlobals@4 | 79 | 117 diff  aligned 110 |
| 10b8c8c0 | @LtcgGetDirectives@8 | 341 | 196 diff  aligned 94 |
| 10b8ca20 | @LtcgDirective@16 | 460 | 364 diff  aligned 691 |
| 10b8cbf0 | @LtcgWriteMbyte@8 | 67 | 27 diff  aligned 48 |
| 10b8cc40 | @LtcgGetExternalFilenames@4 | 66 | 58 diff  aligned 29 |
| 10b8cc90 | @LtcgGetOrderList@4 | 160 | 30 diff  aligned 52 |
| 10b8cd30 | @LtcgGetNextCOFFSym@8 | 56 | 44 diff  aligned 38 |
| 10b8cd70 | @LtcgGetCOFFSymName@8 | 61 | 61 diff  aligned 54 |
| 10b8cdb0 | @LtcgGetNextCOFFAuxSym@4 | 65 | 35 diff  aligned 36 |
| 10b8ce00 | @LtcgGetCOFFFileName@8 | 79 | 47 diff  aligned 11 |
| 10b8ce50 | @LtcgGetContribContentsRW@8 | 52 | 41 diff  aligned 29 |
| 10b8ce90 | @LtcgMapFile@12 | 610 | 412 diff  aligned 232 |
| 10b8d100 | @LtcgFindMappingIndex@8 | 70 | 5 diff  aligned 15 |
| 10b8d150 | @LtcgPromoteObj@4 | 64 | 11 diff  aligned 18 |
| 10b8d190 | @LtcgPromoteFile@4 | 70 | 17 diff  aligned 18 |
| 10b8d1e0 | @LtcgMapILSection@16 | 238 | 201 diff  aligned 278 |
| 10b8d2d0 | @LtcgCachePolicy@8 | 340 | 199 diff  aligned 179 |
| 10b8d430 | @LtcgUnmapAnObj@4 | 102 | 42 diff  aligned 37 |
| 10b8d4a0 | @LtcgUnmapAllFiles@0 | 210 | 124 diff  aligned 255 |
| 10b8d580 | @LtcgRemoveFromDifferentSizeSymbolList@4 | 53 | 33 diff  aligned 12 |
| 10b8d5c0 | @LtcgWarnAboutDifferentSizeSymbols@0 | 172 | 119 diff  aligned 107 |

## Notes

- Types (tagOBJMAPLIST, tagFILEMAPLIST, tagDIFFSIZE) and all other local declarations are at the top of ltcg.c under "local
  declarations: to merge into the shared headers". Most globals' VAs were not read.
- LtcgWriteCilObjHeader is declared with the 14.00 shape (3 stack arguments); coff.c declares it with 2 and LtcgDirective with 5
  arguments: expect a SIGNATURE CLASH in c2score until one is chosen.
- LtcgProcessSection's case letters ('d','e','f','g','i','m','p','s' after ".cil$") come from the names LtcgCilToObj writes; the
  byte table at 0x10b8c38c was not decoded.
- CilWriteFlags is rewritten from the count loop and the output loop (Ghidra lost the jump table); the "-f" and "-il" handling
  follows the count loop.
- LtcgGetNextSym, LtcgMapILSection and LtcgFindMappingIndex are the closest to the original; the I/O functions are guesses at
  argument registers (all "regs:" comments are from Ghidra's in_EAX/unaff_* names).
