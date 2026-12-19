# addr.obj: status

`src/c2/addr.c` holds all 5 functions of c2.dll's addr.obj (0x10c09cf0 to 0x10c0ba6a, 7,516 bytes): AddrModes and
BuildAddr (address-mode formation, spec docs/c2/isel.md section 2), LoadIndirs, AdrKilledBetween, AdrFoldLea.
First draft: written from the Ghidra C plus the disassembly (BuildAddr's form tails 10c0aca0..10c0b472 are jump-table
targets Ghidra could not decode; they are read from the disassembly). Nothing is tuned for bytes.

**5 of 5 written and compiling; 0 MATCH** (BuildAddr 5980 vs 5816 bytes, AdrFoldLea 1024 vs 1062).

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/addr.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c09cf0 | 425 | diff (92 aligned) | AddrModes |
| 10c09ea0 | 5816 | diff (5709 aligned) | BuildAddr |
| 10c0b560 | 93 | diff (35 aligned) | LoadIndirs |
| 10c0b5c0 | 120 | diff (55 aligned) | AdrKilledBetween |
| 10c0b640 | 1062 | diff (823 aligned) | AdrFoldLea |

## Notes

- BuildAddr keeps Ghidra's goto structure (labels `L_a30d`, `L_abc7`, ... are the original addresses). `p16/p18`
  are the two collected leaves, `inFirst` which slot the walk fills, `sym/scale/disp` the accumulated address.
- The two `form` tails (memory operand vs lea) are the jump tables at 10c0b500 and 10c0b52c, forms 0x275, 0x27a..0x27f.
- Signatures: AdrKilledBetween takes `start` in eax and (leaf, end, reg) on the stack; AdrFoldLea takes the memory
  operand in eax. `SymCheckEquiv(sym, offset)` and `MscVolatileCleanup` are declared locally.
- Unverified: the exact arguments of the RegFindInDstList / TupFindMemRef calls in AdrFoldLea (Ghidra hid the register
  arguments), and what the `TupFindMemRef` out-list becomes in the original's `edi`.
