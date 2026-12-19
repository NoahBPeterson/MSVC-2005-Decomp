# opeq.obj: status

`src/c2/opeq.c` holds all 8 functions of c2.dll's opeq.obj, in address order. The op-equals pass: rewrites t = a op b; x = t into x = x op b (two-address form) when an operand of the defining operation is the destination (Opeq walks the stream, opeq_tuple handles one assignment, deep_opeq searches, opeq_xform/opeq_tryToCreateOpeq rewrite, nop_val/nop_const give identity constants). First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**8 of 8 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/opeq.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c715f0 | 103 | diff (19 diff aligned) | @Opeq@4 |
| 10c71660 | 744 | diff (431 diff aligned) | @opeq_tuple@4 |
| 10c71950 | 368 | diff (97 diff aligned) | @deep_opeq@8 |
| 10c71ac0 | 204 | diff (150 diff aligned) | @opeq_tryToCreateOpeq@8 |
| 10c71b90 | 217 | diff (167 diff aligned) | @opeq_xform@16 |
| 10c71c70 | 72 | diff (16 diff aligned) | @nop_val@4 |
| 10c71cc0 | 73 | diff (101 diff aligned) | @nop_const@4 |
| 10c71d10 | 165 | diff (57 diff aligned) | @opeq_optimize@4 |

## Notes

- The switch in opeq_tuple was reconstructed from the jump table: OPADD/OPAND/OPOR search via deep_opeq, OPSUB searches as OPADD, OPXOR/OPSHL/OPSHR rewrite directly through opeq_xform, other opcodes return.
- Custom registers (def in ebx, t in esi) are only comments; the file-scope state (Opeq_info ... Opeq_op, 0x10d439e0..0x10d439f4) is static.
- The Opeq loop's line bookkeeping (LineOffset/LineNumber = f->baseLine + line) follows the disassembly.
