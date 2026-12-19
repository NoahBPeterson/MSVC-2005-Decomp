# coffemit.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/coffemit.c: the COFF object writer, all 56 functions.

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/coffemit.c src/c2/bitvect.c --all-internal

Result (2026-12-13): 56 of 56 functions written and compiling; 10 MATCH, the rest diff. None is "not compiling" or "not written".

New types, field overlays and globals are in the "local declarations" block at the top of coffemit.c, each with its target header.

Notes:

- misc.c'"'"'s `BTREE` struct has wrong field offsets. The real layout (BtreeCreate 10ba4a70, BtreeFindHelp 10ba4bd0, CoffAllocSTI): +0x10 next free key (CoffInit sets it to 1 and the tables hand out keys from it), +0x14 shift, +0x18 height, +0x1c/+0x20 node sizes, +0x24/+0x28 bit counts, +0x2c entry count, +0x30 heap. coffemit.c has the corrected type.
- Ghidra lost the register arguments of most functions (custom LTCG conventions); argument roles were read from the disassembly. The 3 stack-less `Coff*` helpers CoffStartChecksum, CoffStopChecksum and CoffWriteMbyte are missing from Ghidra'"'"'s C and were written from disassembly.
- CoffEmitTokenDef/TokenFieldDef/TokenRef: the trailing parameters c2sigs lists but the 14.00 code never reads (`spare`) are kept for the prototype.
- The inlined btree walks in CoffGetSym/CalculateTargetChecksum are written with BtreeFindHelp, so those two differ in size.
- Globals that are only named by Ghidra are declared with their VA in the local block.

| VA | bytes | status | aligned insns | function |
|---|---|---|---|---|
| 10b0a3e0 | 644 | diff | 502 | CoffInit |
| 10b0a670 | 66 | diff | 17 | CoffEnd |
| 10b0a6c0 | 86 | MATCH |  | CoffSetSectionTableSize |
| 10b0a720 | 50 | MATCH |  | CoffCheckNumberOfSections |
| 10b0a760 | 953 | diff | 690 | CoffTerm |
| 10b0ab20 | 76 | diff | 60 | CoffCreateSection |
| 10b0ab70 | 90 | diff | 87 | CoffCreateComdatSection |
| 10b0abd0 | 278 | diff | 157 | CoffOpenSection |
| 10b0acf0 | 77 | diff | 35 | CoffCloseAllSections |
| 10b0ad40 | 176 | diff | 192 | CoffEmitSymbol |
| 10b0adf0 | 158 | diff | 114 | CoffEmitTokenDef |
| 10b0ae90 | 147 | diff | 98 | CoffEmitTokenFieldDef |
| 10b0af30 | 99 | diff | 39 | CoffEmitTokenRef |
| 10b0afa0 | 60 | diff | 36 | CoffEmitDefFuncEntry |
| 10b0afe0 | 88 | diff | 58 | CoffGetNextReloc |
| 10b0b040 | 147 | diff | 47 | CoffGetOffset |
| 10b0b0e0 | 55 | diff | 77 | CoffObjComment |
| 10b0b120 | 45 | MATCH |  | CoffStartChecksum |
| 10b0b150 | 47 | MATCH |  | CoffStopChecksum |
| 10b0b180 | 70 | diff | 9 | CoffUpdateChecksum |
| 10b0b1d0 | 95 | diff | 21 | CoffWriteChar |
| 10b0b230 | 93 | diff | 21 | CoffWriteShort |
| 10b0b290 | 93 | diff | 21 | CoffWriteLong |
| 10b0b2f0 | 62 | diff | 75 | CoffPatchMbyte |
| 10b0b330 | 37 | diff | 72 | CoffWriteMbyte |
| 10b0b360 | 116 | diff | 71 | CoffEmitSymAndAux |
| 10b0b3e0 | 87 | MATCH |  | HashRelocInsert |
| 10b0b440 | 97 | MATCH |  | PatchReloc |
| 10b0b4b0 | 69 | MATCH |  | RemoveReloc |
| 10b0b500 | 150 | diff | 169 | FlushSection |
| 10b0b5a0 | 209 | diff | 100 | EmitSectionSym |
| 10b0b680 | 317 | diff | 382 | CalculateTargetChecksum |
| 10b0b7c0 | 1336 | diff | 1246 | SymbolWrite |
| 10b0bd00 | 111 | diff | 122 | CoffGetSectionAuxSym |
| 10b0bd70 | 198 | diff | 30 | SectionWrite |
| 10b0be40 | 107 | diff | 37 | CoffWriteSymName |
| 10b0beb0 | 310 | diff | 226 | CoffWriteSectionName |
| 10b0bff0 | 84 | MATCH |  | IfileCreate |
| 10b0c050 | 29 | MATCH |  | IfileAllocBuf |
| 10b0c070 | 500 | diff | 75 | CoffWriteConstByte |
| 10b0c270 | 376 | diff | 398 | IfilePutNbytes |
| 10b0c3f0 | 120 | diff | 86 | CoffGetTmpFileName |
| 10b0c470 | 335 | diff | 104 | CoffSpillIfileToTmpFile |
| 10b0c5c0 | 213 | diff | 107 | CoffSpillIfilesToTmpFiles |
| 10b0c6a0 | 48 | diff | 5 | CoffSmallMemcpy |
| 10b0c6d0 | 484 | diff | 343 | IfilePatchNbytes |
| 10b0c8c0 | 233 | diff | 223 | IfileCopy |
| 10b0c9b0 | 58 | MATCH |  | StringWrite |
| 10b0c9f0 | 400 | diff | 20 | IfileWrite |
| 10b0cb80 | 307 | diff | 317 | WriteReloc |
| 10b0ccc0 | 87 | diff | 60 | CoffAllocSTI |
| 10b0cd20 | 46 | diff | 32 | CoffEmitSymbolString |
| 10b0cd50 | 116 | diff | 120 | CoffGetSym |
| 10b0cdd0 | 140 | diff | 140 | CoffGetSymName |
| 10b0ce60 | 84 | diff | 79 | CoffCopySymName |
| 10b0cec0 | 118 | diff | 29 | CoffGetNextAuxSym |
