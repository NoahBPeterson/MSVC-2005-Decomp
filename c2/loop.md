# loop.obj: status

`src/c2/loop.c` holds all 5 functions of c2.dll's loop.obj, in address order. natural-loop finder (back edges, loop members in DFO order, canonicalizing multi-latch loops) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**5 of 5 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/loop.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b87f90 | 170 | diff (101 diff aligned) | @LpBuildLoopGraph@4 |
| 10b88040 | 814 | diff (1049 diff aligned) | @LpCanonicalizeLoops@4 |
| 10b88370 | 366 | diff (283 diff aligned) | @LpFindNaturalLoop@12 |
| 10b884e0 | 70 | diff (43 diff aligned) | @LpPushOntoBlockStack@8 |
| 10b88530 | 151 | diff (177 diff aligned) | @LpAddBlockToBlockListInDFO@8 |

## Notes

LpCanonicalizeLoops is the roughest (Ghidra lost argument roles); a dead tuple walk to the first 0x1a/0x1b kind is omitted.
