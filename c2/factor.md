# factor.obj (src/c2/factor.c)

c2.dll's expression factoring (the optimizer's `Factoring` pass over tuple trees): 21 functions
(0x10b251b0..0x10b26a1f), 6106 bytes. First draft: all 21 written in address order and compiling; **1 MATCH**
(FactHashInit).

## Build

    python3 tools/ltcg.py c2.dll src/c2/factor.c src/c2/bitvect.c --all-internal

Prototypes for optimize.obj / sdsu.obj callees and the module statics (Uopskip, Opfactor, FactHash) are in the
"local declarations" block at the top of factor.c.

## Per function

| va | function | status |
|---|---|---|
| 10b251b0 | Factoring | diff |
| 10b254f0 | FactIsCandidate | diff |
| 10b25520 | FactUnary | diff |
| 10b255c0 | FactPullMaskUp | diff |
| 10b25690 | FactPushDownMask | diff |
| 10b256f0 | FactXor | diff |
| 10b25940 | FactVar | diff |
| 10b25b90 | FactMergeFact | diff |
| 10b25c90 | FactGetRem | diff |
| 10b25d20 | FactRemConst | diff |
| 10b25e90 | FactGetCommonFactor | diff |
| 10b25fb0 | FactIsConstFactor | diff |
| 10b26280 | FactConst | diff |
| 10b26440 | FactUseCounts | diff |
| 10b26490 | FactVarSort | diff |
| 10b26520 | FactConstSort | diff |
| 10b265b0 | FactCmpUseCount | diff |
| 10b266a0 | FactCmpConst | diff |
| 10b26790 | FactHashInit | MATCH |
| 10b267f0 | FactHashAdd | diff |
| 10b26860 | FactCanonSort | diff |

## Notes

- Opcode mapping read from the jump tables: Factoring's table sends OPADD to the MUL factoring, OPAND to the OR
  factoring, OPOR/OPXOR to the AND factoring and then FactXor, OPCMP to the shift/constant factoring. (Ghidra
  labelled the cases wrongly.)
- FactGetCommonFactor's case table is at 0x10b25fa0 (indexed by opfactor - OPMUL); FactRemConst's by the jump
  table at 0x10b25e68.
- Several bodies are reconstructed from the disassembly where Ghidra lost the register arguments; FactXor and
  FactIsConstFactor are the least certain (the TupFixIval arguments, the shift range test).
- FactCmpUseCount multiplies both counts by the first entry's weight, as the disassembly does.
