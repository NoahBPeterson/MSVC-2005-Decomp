# ioin.obj: status

`src/c2/ioin.c` holds all 19 functions of c2.dll's ioin.obj, in address order. The front end's IL stream readers (one function per encoded value kind: keyread, shread, loread, int64read, doread, rtread, string readers) and the IL file mapping (FMapFile, ilmap_open/ilmap_error, il_file). First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**19 of 19 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/ioin.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b03280 | 96 | diff (114 diff aligned) | @keyread@0 |
| 10b032e0 | 43 | diff (23 diff aligned) | @short_read@0 |
| 10b03310 | 61 | diff (23 diff aligned) | @shread@0 |
| 10b03350 | 80 | diff (52 diff aligned) | @loread@0 |
| 10b033a0 | 138 | diff (88 diff aligned) | @int64read@8 |
| 10b03430 | 137 | diff (174 diff aligned) | @int64read_return@0 |
| 10b034c0 | 63 | diff (52 diff aligned) | @long_read@0 |
| 10b03500 | 56 | diff (20 diff aligned) | @flread@0 |
| 10b03540 | 108 | diff (162 diff aligned) | @doread@0 |
| 10b035b0 | 106 | diff (94 diff aligned) | @rtread@0 |
| 10b03620 | 140 | diff (40 diff aligned) | @zswread@8 |
| 10b036b0 | 66 | MATCH | @zsread@8 |
| 10b03700 | 38 | diff (35 diff aligned) | @nread@8 |
| 10b03730 | 136 | diff (120 diff aligned) | @lsread@8 |
| 10b037c0 | 248 | diff (120 diff aligned) | @FMapFile@16 |
| 10b038c0 | 137 | diff (39 diff aligned) | @ilmap_error@8 |
| 10b03950 | 186 | diff (189 diff aligned) | @ilmap_open@12 |
| 10b03a10 | 232 | diff (156 diff aligned) | @il_file@12 |
| 10b03b00 | 86 | diff (107 diff aligned) | @primtype_read@0 |

## Notes

- All readers advance PIlPtr->cur byte by byte as the original does (macro RB). ICE file is the Common\\ioin.c path (lines 0xf2, 0xff, 0x111, 0x17e, 0x1a2).
- Argument registers of the custom-convention functions (zswread size in ebx, nread dst in eax, ilmap_open a=ebx b=edi map=esi, il_file b=ecx a=ebx) are noted per function; our fastcall versions pass them elsewhere, so the argument-byte counts of lsread/FMapFile/il_file differ from the original's symbols.
- FMapFile has 3 stack arguments in 14.00 (name, off, len) plus the size pointer in ecx; il_file takes only two.
