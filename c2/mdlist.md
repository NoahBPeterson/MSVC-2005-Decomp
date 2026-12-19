# mdlist.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/mdlist.c: all 18 functions of mdlist.obj written and compiling; 3 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/mdlist.c src/c2/bitvect.c --all-internal

Types, field overlays, globals and prototypes the shared headers lack are in the "local declarations" block at the top of mdlist.c, each marked with the header it belongs in. No shared header was edited.

First draft from Ghidra and disassembly; MdPrintOperand's case table was read from the jump table at 0x10c50cd8 (opcodes 0x275..0x284). Several argument registers (MdPrintOpcode t in ebx, MdPrintLocal s in edx) are LTCG-custom and not reproduced. The local-declaration block redeclares LIFUNCTABLE as list.c has it.

| VA | bytes | status | function |
|---|---|---|---|
| 10c4fc70 | 172 | MATCH | MdModuleBegin |
| 10c4fd20 | 42 | diff (aligned 135) | MdGetSegName |
| 10c4fd50 | 75 | diff (aligned 28) | MdModuleEnd |
| 10c4fda0 | 398 | diff (aligned 253) | LiMdFuncBegin |
| 10c4ff30 | 105 | diff (aligned 22) | MdFuncEnd |
| 10c4ffa0 | 214 | diff (aligned 113) | MdPrintInstr |
| 10c50080 | 97 | diff (aligned 66) | MdPrintLocal |
| 10c500f0 | 248 | diff (aligned 75) | MdPrintLocals |
| 10c501f0 | 116 | MATCH | MdGetSymStorageSz |
| 10c50270 | 830 | diff (aligned 1184) | MdPrintSpecial |
| 10c505b0 | 574 | diff (aligned 366) | MdPrintOpcode |
| 10c507f0 | 153 | diff (aligned 60) | MdPrintPrefix |
| 10c50890 | 1168 | diff (aligned 1261) | MdPrintOperand |
| 10c50d20 | 96 | MATCH | MdGetOpcodeSuffix |
| 10c50d80 | 27 | diff (aligned 4) | MdPrintOffset |
| 10c50da0 | 344 | diff (aligned 129) | MdPrintComment |
| 10c50f00 | 196 | diff (aligned 237) | LiMdX86PrintSegDefHelper |
| 10c50fd0 | 100 | diff (aligned 155) | LiMdX86PrintSegEnd |
