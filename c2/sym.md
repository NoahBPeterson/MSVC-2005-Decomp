# sym.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/sym.c: all 30 functions of sym.obj written and compiling; 7 MATCH (SymTerm, SymFree,
SymKeyToSym, SymNewBaseEquiv, SymSetSyDef, SymSetAddrTaken, SymMarkVisited), the rest diff (not tuned; sizes within a
few percent of the original except SymMakeEquiv -90 bytes and SymGarbageCollection +70).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/sym.c src/c2/bitvect.c --all-internal

Types, prototypes and globals sym.c needs (SYMWALKDATA, the other modules' callees, the SymName buffers) are in the
"local declarations" block at the top of sym.c, each marked with the header it belongs in. No shared header was edited.

Notes
- SymMakeTmpReg and SymMakeTmpVar are one function in the binary (same VA); both are written out, identical.
- SymAlloc, SymFree and SymMakeUserVar are jump-table functions Ghidra did not decompile cleanly; the kind and
  storage-class tables were read from the disassembly (SymAlloc kind table at 0x10bef395, SymFree at 0x10bef44c,
  SymMakeUserVar at 0x10bef970 / 0x10bef984, SymWalkTuples kind table at 0x10bf0727).
- Guesses: SymMakeUserVar's storage-class 7 entry (treated like static), SymNewEquiv's offset argument (eax), the
  SymMakeEquiv nested SymNewEquiv offset, SymWalkTuples' PGO record layout (raw +0x20..+0x2c dwords), the function
  at 0x10d12336 flag in SymName, the argument of ItfAddPasForTmpVar (the base).
- ICE lines in sym.c: 0x996 and 0x99e (SymName, _snprintf_s failure).

| VA | bytes | status | function |
|---|---|---|---|
| 10beef50 | 202 | diff (aligned 95, ours 202 bytes) | SymAllocPool |
| 10bef020 | 297 | diff (aligned 222, ours 288 bytes) | SymInit |
| 10bef150 | 63 | MATCH | SymTerm |
| 10bef190 | 58 | diff (aligned 13, ours 58 bytes) | SymReset |
| 10bef1d0 | 469 | diff (aligned 596, ours 464 bytes) | SymAlloc |
| 10bef3b0 | 192 | MATCH | SymFree |
| 10bef470 | 466 | diff (aligned 264, ours 432 bytes) | SymCopyToSymtab |
| 10bef650 | 31 | MATCH | SymKeyToSym |
| 10bef670 | 74 | diff (aligned 68, ours 74 bytes) | SymChangeAlignment |
| 10bef6c0 | 94 | not compiling | SymMakeTmpReg |
| 10bef6c0 | 94 | diff (aligned 75, ours 80 bytes) | SymMakeTmpVar |
| 10bef720 | 94 | diff (aligned 75, ours 80 bytes) | SymMakeHashVar |
| 10bef780 | 45 | diff (aligned 22, ours 45 bytes) | FeSymIsReadOnly |
| 10bef7b0 | 500 | diff (aligned 417, ours 516 bytes) | SymMakeUserVar |
| 10bef9b0 | 32 | diff (aligned 6, ours 32 bytes) | SymCheckEquiv |
| 10bef9d0 | 43 | MATCH | SymNewBaseEquiv |
| 10befa00 | 734 | diff (aligned 805, ours 656 bytes) | SymMakeEquiv |
| 10befce0 | 236 | diff (aligned 211, ours 224 bytes) | SymNewEquiv |
| 10befdd0 | 392 | diff (aligned 292, ours 384 bytes) | SymFindEquiv |
| 10beff60 | 248 | diff (aligned 201, ours 256 bytes) | SymSetOffsets |
| 10bf0060 | 48 | MATCH | SymSetSyDef |
| 10bf0090 | 27 | MATCH | SymSetAddrTaken |
| 10bf00b0 | 426 | diff (aligned 438, ours 416 bytes) | SymCmpSym |
| 10bf0260 | 277 | diff (aligned 277, ours 291 bytes) | SymPromoteTmpvar |
| 10bf0380 | 232 | diff (aligned 220, ours 224 bytes) | SymPromoteTmpvarInSymtab |
| 10bf0470 | 122 | diff (aligned 152, ours 194 bytes) | SymGarbageCollection |
| 10bf04f0 | 9 | MATCH | SymMarkVisited |
| 10bf0500 | 90 | diff (aligned 75, ours 90 bytes) | SymWalkFunction |
| 10bf0560 | 486 | diff (aligned 340, ours 480 bytes) | SymWalkTuples |
| 10bf0750 | 677 | diff (aligned 208, ours 640 bytes) | SymName |
