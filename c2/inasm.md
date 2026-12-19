# inasm.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/inasm.c: inline assembler expansion (InaExpandAsm, ExpandOpnd/Ex), default register, and the kill/use register sets.

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/inasm.c src/c2/bitvect.c --all-internal

Result (2026-12-13): 6 of 6 functions written and compiling; 0 MATCH, the rest diff. None is "not compiling" or "not written".

New types, field overlays and globals are in the "local declarations" block at the top of inasm.c, each with its target header.

Notes:

- InaExpandAsm and ExpandOpndEx are approximate. Ghidra'"'"'s C for both is damaged (jump tables, lost register arguments); they were rebuilt from the disassembly and the jump-table data. Known loose spots: the per-kind leaf builders for operand kinds 6/7 (TupMakeEa/TupMakeIndir argument order), the operand slots chosen for the second and third operands of opcodes 0x122/0x128/0x129/0x134, opcode 0x106 (no code recovered), and the exact result-type selection. Control flow and opcode remapping follow the original.
- ExpandOpndEx interprets a per-kind descriptor string (table 0x10ce2ab4): letters r register, b base, i index, g segment/flag, x scale, d/o 32-bit displacement, v 32-bit immediate, s symbol key.
- InaAsmPhysregInstrKills register numbers were read from the disassembly (the Ghidra C dropped them); InaAsmPhysregKills stack-depth cases are approximate.

| VA | bytes | status | aligned insns | function |
|---|---|---|---|---|
| 10c3bac0 | 5336 | diff | 7290 | InaExpandAsm |
| 10c3cfa0 | 25 | diff | 24 | ExpandOpnd |
| 10c3cfc0 | 3372 | diff | 3296 | ExpandOpndEx |
| 10c3dcf0 | 85 | diff | 68 | InaDefaultReg |
| 10c3dd50 | 1201 | diff | 1037 | InaAsmPhysregInstrKills |
| 10c3e210 | 967 | diff | 1134 | InaAsmPhysregKills |
