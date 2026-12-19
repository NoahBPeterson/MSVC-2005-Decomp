# fppeeps.obj: status

`src/c2/fppeeps.c` holds all 18 functions of c2.dll's fppeeps.obj (0x10c2bdc0 to 0x10c2ddef, 8,126 bytes), in address order: the x87 peepholes run after register allocation (fld/fstp and fxch elimination, reversed and popping operand forms, fld + fop folding) and the x87 stack tracker they use (FpTrackFPStack, FpAssignStackLevelAndFxch). First draft: every function is
written from the disassembly and Ghidra C and compiles; nothing is tuned beyond that. Register-level details
(which operand is checked, call arguments) were read from the disassembly where Ghidra's output was ambiguous,
but several bodies are reconstructions and may differ from the original in small conditions.

**18 of 18 written and compiling; 3 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/fppeeps.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c2bdc0 | 781 | diff (436 diff aligned) | try_op_pop_peep |
| 10c2c0d0 | 220 | diff (130 diff aligned) | try_rev_op_peep |
| 10c2c1b0 | 103 | MATCH | is_load |
| 10c2c220 | 489 | diff (395 diff aligned) | try_fxch_peep |
| 10c2c410 | 1304 | diff (905 diff aligned) | FPPeeps |
| 10c2c930 | 99 | diff (6 diff aligned) | FldFp0FopMemPeep |
| 10c2c9a0 | 36 | MATCH | findFPDepth |
| 10c2c9d0 | 68 | diff (37 diff aligned) | FPexchange |
| 10c2ca20 | 298 | diff (224 diff aligned) | fppFPXchToTop |
| 10c2cb50 | 193 | MATCH | SaveFPStack |
| 10c2cc20 | 102 | diff (27 diff aligned) | CheckFPStack |
| 10c2cc90 | 598 | diff (467 diff aligned) | try_fld_fstp_peep |
| 10c2cef0 | 954 | diff (1152 diff aligned) | try_fld_fopp_peep |
| 10c2d2b0 | 650 | diff (387 diff aligned) | try_rev_op_peep2 |
| 10c2d540 | 408 | diff (287 diff aligned) | try_int_move |
| 10c2d6e0 | 235 | diff (277 diff aligned) | FpEliminateFxch |
| 10c2d7d0 | 580 | diff (492 diff aligned) | FpTrackFPStack |
| 10c2da20 | 1008 | diff (760 diff aligned) | FpAssignStackLevelAndFxch |
