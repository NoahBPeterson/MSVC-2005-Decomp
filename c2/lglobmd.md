# lglobmd.obj (src/c2/lglobmd.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/lglobmd.c src/c2/bitvect.c --all-internal`

Result: 6 functions written, 6 compiling, 0 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10ccac90 | @LmdEnd@8 | 332 | compiling, diff, aligned 251 |
| 10ccade0 | @LmdBegin@8 | 634 | compiling, diff, aligned 589 |
| 10ccb060 | @LmdInsertEntryDefaultPseudoDefinitions@8 | 903 | compiling, diff, aligned 912 |
| 10ccb3f0 | @LmdInsertLiveOutPseudoUses@8 | 246 | compiling, diff, aligned 194 |
| 10ccb4f0 | @LmdIsSpecialInstr@4 | 687 | compiling, diff, aligned 152 |
| 10ccb7a0 | @LmdEvaluateHiZero@12 | 1419 | compiling, diff, aligned 1313 |

Notes: LmdEvaluateHiZero and LmdIsSpecialInstr transcribe the opcode lists literally (opcode names not recovered). RegUsed/RegAttrib/ReturnAddr globals are declared extern in the local block (VAs not read).
