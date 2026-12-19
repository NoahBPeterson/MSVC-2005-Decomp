# list.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/list.c: all 41 functions of list.obj written and compiling; 3 MATCH (LiPrint, LiInit,
LiMdMasmListSymbols), the rest diff (not tuned; sizes are within a few percent of the original except
LiPrintInitObject, which is larger because the LI() macro expands every print twice at the fatal default).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/list.c src/c2/bitvect.c --all-internal

Types and globals (listing FILE*, symSegCur, source-record cache LiOpenSrc[10], line list, colCur, LIFUNCTABLE with
its 10 hook slots, the initil/INITITEM item layouts, SSR/TUPLE/FUNC raw-offset accessors) and the prototypes of the
external callees are in the "local declarations" block at the top of list.c, each marked with the header it belongs
in. No shared header was edited.

Notes
- The register conventions c2 gave the helpers (read from the disassembly): LiGetSrcLine buf esi / line edi;
  LiPrintBlock block edi; LiPrintLabel func eax, label ebx, segFlag ecx, lastLine stack; LiAddLineNum line esi;
  LiPrintInitSymName sym eax, size ebx, seg esi; LiPrintInit item eax; LiSetColumn/LiIndent column eax;
  LiPrintFloatObject type eax, data edi, count esi; LiSizeToMasmSz type eax, size-1 ecx.
- LiPrintInitSym and LiMdMasmListSymbols were not decompiled by Ghidra; both are written from the disassembly.
- Guesses: LiPrintInstr returns the last tuple printed (a prefix pair), MdPrintInstr's second argument, the
  LiFuncTable slot at +0x08 (unused here), the exact pool size of the source record (getmem(4, 0x18) read), the
  case 1/3/4/5 targets of LiMdMasmPrintSegDef's switch (zero in the table), long double printed through a 64-bit view.
- LiSetCurSource re-reads the global Filename (0x10d123b0); its stack argument is unused in 14.00.
- ICE lines in list.c: 0x6d2 (LiPrintUninit), 0x7e8/0x803 (LiPrintInitObject), 0x823/0x868 (LiPrintInit), 0x8da
  (LiMdMasmPrintSegDef).

| VA | bytes | status | function |
|---|---|---|---|
| 10b885d0 | 165 | diff | LiSetFile |
| 10b88680 | 244 | diff | LiPrintW |
| 10b88780 | 44 | MATCH | LiPrint |
| 10b887b0 | 133 | MATCH | LiInit |
| 10b88840 | 199 | diff | LiModuleBegin |
| 10b88910 | 206 | diff | LiModuleEnd |
| 10b889e0 | 1684 | diff | LiListFunction |
| 10b89080 | 402 | diff | LiPrintLabel |
| 10b89220 | 420 | diff | LiDumpFuncOpts |
| 10b893d0 | 318 | diff | LiGetSrcLine |
| 10b89510 | 67 | diff | LiGetPrevLine |
| 10b89560 | 481 | diff | LiPrintBlock |
| 10b89750 | 256 | diff | LiPrintRangeSrcLines |
| 10b89850 | 626 | diff | LiSetCurSource |
| 10b89ad0 | 132 | diff | LiAddLineNum |
| 10b89b60 | 184 | diff | LiInitLineNumberList |
| 10b89c20 | 34 | diff | LiPrintFeSym |
| 10b89c50 | 72 | diff | LiPrintBeSym |
| 10b89ca0 | 174 | diff | LiSetColumn |
| 10b89d50 | 136 | diff | LiIndent |
| 10b89de0 | 30 | diff | LiStartComment |
| 10b89e00 | 58 | diff | LiNextComment |
| 10b89e40 | 293 | diff | LiUndnameComment |
| 10b89f70 | 681 | diff | LiPrintInstr |
| 10b8a220 | 204 | diff | LiPrintPublic |
| 10b8a2f0 | 247 | diff | LiPrintExtern |
| 10b8a3f0 | 658 | diff | LiPrintUninit |
| 10b8a690 | 207 | diff | LiPrintInitSymName |
| 10b8a760 | 466 | diff | LiPrintInitData |
| 10b8a940 | 497 | diff | LiPrintFloatObject |
| 10b8ab40 | 388 | diff | LiPrintInitObject |
| 10b8acd0 | 550 | diff | LiPrintInit |
| 10b8af00 | 260 | diff | LiPrintInitSym |
| 10b8b010 | 145 | MATCH | LiMdMasmListSymbols |
| 10b8b0b0 | 376 | diff | LiMdMasmPrintSegDef |
| 10b8b230 | 106 | diff | LiPrintInitSyms |
| 10b8b2a0 | 35 | diff | LiPrintSegDef |
| 10b8b2d0 | 34 | diff | LiPrintSegEnd |
| 10b8b300 | 136 | diff | LiSizeToMasmSz |
| 10b8b390 | 39 | diff | LiAlignToSz |
| 10b8b3c0 | 262 | diff | LiFSetNewFile |
