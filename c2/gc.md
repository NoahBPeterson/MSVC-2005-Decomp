# gc.obj: status

`src/c2/gc.c` holds all 7 functions of c2.dll's gc.obj, in address order. managed-pointer (GC ref) propagation for /clr code First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**7 of 7 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/gc.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c73e30 | 127 | MATCH | @GCPropogateGCRefs@4 |
| 10c73eb0 | 298 | diff (97 diff aligned) | @GCPropogateInstrGCRefs@4 |
| 10c73fe0 | 249 | diff (152 diff aligned) | @GCSetGCPtrRefonSDSUChainUpwards@4 |
| 10c740e0 | 264 | diff (308 diff aligned) | @GCSetGCPtrRefonSDSUChainDownwards@4 |
| 10c741f0 | 216 | diff (221 diff aligned) | @GCAddIsInteriorPointer@4 |
| 10c742d0 | 135 | diff (111 diff aligned) | @GCHashEntryIsInteriorPointer@4 |
| 10c74360 | 183 | diff (264 diff aligned) | @GCSetPtrRefTuple@4 |

## Notes

SDSU chain walkers and the interior-pointer tests follow Ghidra output; TupFindUseSym argument order is inferred (t, sym, &use).
