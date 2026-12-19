# sizeext.obj: status

`src/c2/sizeext.c` holds all 4 functions of c2.dll's sizeext.obj, in address order. post-allocation widening of sub-register loads to the full 32-bit register First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**4 of 4 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/sizeext.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c65000 | 232 | diff (122 diff aligned) | @Sizeext@4 |
| 10c650f0 | 254 | diff (355 diff aligned) | @SizeextTuple@4 |
| 10c651f0 | 68 | MATCH | @SizeextExtendTupleDst@12 |
| 10c65240 | 649 | diff (706 diff aligned) | @SizeextRegLiveNoConflict@16 |

## Notes

The call arguments of SizeextRegLiveNoConflict from SizeextTuple were inferred; FindRegEquiv/UnionReg are forceinline stand-ins for inlined code.
