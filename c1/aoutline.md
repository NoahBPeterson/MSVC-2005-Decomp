# aoutline.obj

Inline assembler outline pass: checks the parsed operands against the opcode class (mpACLSACL1) and builds the AsmString record op_pragma emits.

First draft of every function (written 14 of 14, all compiling). 1 MATCH.

Build:

```sh
python3 tools/ltcg.py c1.dll src/c1/aoutline.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1aoutline
```

| VA | size | status | symbol |
|---|---|---|---|
| 10a69c40 | 199 | diff aligned 179  (ours 160 bytes, 52 vs 41 insns) | `?Directive@@YIXFJ@Z` |
| 10a69d10 | 479 | diff aligned 168  (ours 479 bytes, 163 vs 162 insns) | `?MergeSizes@@YIEXZ` |
| 10a69ef0 | 1140 | diff aligned 973  (ours 1236 bytes, 369 vs 400 insns) | `?CheckSize@@YIEXZ` |
| 10a6a370 | 573 | diff aligned 287  (ours 560 bytes, 178 vs 177 insns) | `?AsmFloatOpcode@@YIHXZ` |
| 10a6a5b0 | 366 | diff aligned 288  (ours 366 bytes, 108 vs 115 insns) | `?OperandWalk@@YIXXZ` |
| 10a6a720 | 1276 | diff aligned 1115  (ours 1308 bytes, 345 vs 351 insns) | `?MergeOperands@@YIXXZ` |
| 10a6ac20 | 176 | diff aligned 81  (ours 176 bytes, 69 vs 65 insns) | `?HiCMode@@YIHPAUaopa_s@@@Z` |
| 10a6acd0 | 651 | diff aligned 681  (ours 699 bytes, 220 vs 221 insns) | `?CreateAsmString@@YIXXZ` |
| 10a6af60 | 483 | diff aligned 542  (ours 480 bytes, 162 vs 196 insns) | `?OperandCount@@YIHXZ` |
| 10a6b150 | 29 | diff aligned 8  (ours 29 bytes, 11 vs 14 insns) | `?bitsize@@YIHFJ@Z` |
| 10a6b170 | 76 | diff aligned 19  (ours 76 bytes, 25 vs 27 insns) | `?OperandType@@YIHPAUs_opndinfo@@G@Z` |
| 10a6b1c0 | 23 | MATCH | `?OperandSizeMatch@@YIHPAUs_opndinfo@@E@Z` |
| 10a6b1e0 | 3390 | diff aligned 3769  (ours 3296 bytes, 973 vs 976 insns) | `?OperandCheck@@YIHXZ` |
| 10a6bf20 | 462 | diff aligned 274  (ours 462 bytes, 111 vs 112 insns) | `?Assemble@@YIXXZ` |

Notes:
- Operand[] are 0x10-byte slots (s_opndinfo) whose first word points at a 0xc-byte aopa_s value record (storage in _st0.m_rec, set up by ResetOperand 0x10a69590); the PDB names only Operand's first field.
- Tables without PDB names: mpAsmModeP1Mode 0x10a71b38, mpAopaModeAsmMode 0x10a71b44, sizeof_bt 0x10a7524c, OpSizeTab 0x10a73c2c (4-byte entries, size byte at +2).
- OperandCheck/CheckSize were transcribed from Ghidra with the switch/jump-table indices verified in the disassembly; bitsize(bits, val) calls were re-derived from the asm (Ghidra mislabels the arguments).
- Sizes are close (OperandCheck 3296 vs 3390, MergeSizes exact), but nothing beyond OperandSizeMatch matches yet: register choice and branch layout untuned.
