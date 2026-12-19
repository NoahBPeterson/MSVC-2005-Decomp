# oograph.obj: status

`src/c2/oograph.c` holds all 13 functions of c2.dll's oograph.obj, in address order. the /clr type inheritance graph (build, hash lookup, ancestor/value-type/void queries) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**13 of 13 written and compiling; 6 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/oograph.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c047d0 | 666 | diff (669 diff aligned) | @ooBuildInheritanceGraph@4 |
| 10c04a70 | 119 | MATCH | @ooIsAncestorToken@12 |
| 10c04af0 | 53 | MATCH | @ooTypeHasCCtor@8 |
| 10c04b30 | 89 | MATCH | @ooTypeHasShortcut@12 |
| 10c04b90 | 56 | MATCH | @ooTypeMightRemote@8 |
| 10c04bd0 | 85 | MATCH | @ooTypeIsVoid@8 |
| 10c04c30 | 55 | MATCH | @ooTypeIsValueType@8 |
| 10c04c70 | 688 | compiles (no score line) |  |
| 10c04f20 | 114 | compiles (no score line) |  |
| 10c04fa0 | 237 | diff (207 diff aligned) | @ooParentFromTypeSpec@16 |
| 10c05090 | 945 | compiles (no score line) |  |
| 10c05450 | 332 | diff (290 diff aligned) | @ooCreateGraph@4 |
| 10c055a0 | 128 | diff (97 diff aligned) | @ooAddType@8 |

## Notes

Six query functions MATCH. The three file-static helpers (ooAddTypeFull 10c05090, ooFixRoots 10c04c70, ooPropagateFlags 10c04f20) are unbound in the probe, so ooBuildInheritanceGraph shows wrong callees. Graph allocation helpers are forceinline stand-ins.
