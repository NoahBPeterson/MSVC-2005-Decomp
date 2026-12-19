# sizemd.obj (src/c2/sizemd.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/sizemd.c src/c2/bitvect.c --all-internal`

Result: 13 functions written, 13 compiling, 0 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10c62ae0 | @InstrInterferesCondCode@4 | 98 | compiling, diff, aligned 53 |
| 10c62b50 | @SmdDoI64MulPeep@4 | 352 | compiling, diff, aligned 465 |
| 10c62cb0 | @InstrFixesPartialStall@8 | 209 | compiling, diff, aligned 126 |
| 10c62d90 | @FindPartialStallInExpr@8 | 648 | compiling, diff, aligned 563 |
| 10c63020 | @FindPartialStallInSrcs@8 | 204 | compiling, diff, aligned 138 |
| 10c630f0 | @FindPartialStallInRegSrc@12 | 249 | compiling, diff, aligned 99 |
| 10c631f0 | @SmdFixPartialStalls@4 | 300 | compiling, diff, aligned 290 |
| 10c63320 | @SmdCanResizeReg@12 | 35 | compiling, diff, aligned 11 |
| 10c63350 | @SmdResizeWorthIt@8 | 687 | compiling, diff, aligned 876 |
| 10c63600 | @SmdByteSwitch@12 | 345 | compiling, diff, aligned 290 |
| 10c63760 | @SmdShortenLogicalCandidate@12 | 677 | compiling, diff, aligned 796 |
| 10c63a10 | @SmdDoShortenLogical@12 | 212 | compiling, diff, aligned 190 |
| 10c63af0 | @SmdRemoveHiGarbage@4 | 205 | compiling, diff, aligned 175 |

Notes: Ghidra loses most register arguments; the logical argument order follows tools/c2sigs.py. SmdResizeWorthIt, SmdShortenLogicalCandidate and FindPartialStallInExpr are the least certain (flow transcribed from Ghidra). Opcode numbers 0x32/0x34/0x1ce (sub/xor/..), 0x2e, 0x33 are x86 opcodes left as numbers.
