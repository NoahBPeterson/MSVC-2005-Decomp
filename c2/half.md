# half.obj (src/c2/half.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/half.c src/c2/bitvect.c --all-internal`

Result: 11 functions written, 11 compiling, 0 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10c3aa80 | @Half@4 | 84 | compiling, diff, aligned 24 |
| 10c3aae0 | @HalfTuple@4 | 982 | compiling, diff, aligned 875 |
| 10c3aec0 | @IsHalf@12 | 544 | compiling, diff, aligned 512 |
| 10c3b0e0 | @IsHalfShr@12 | 322 | compiling, diff, aligned 401 |
| 10c3b230 | @IsHalfAndShr@12 | 383 | compiling, diff, aligned 368 |
| 10c3b3b0 | @SkipLenCvt@8 | 216 | compiling, diff, aligned 188 |
| 10c3b490 | @HalfGen@20 | 682 | compiling, diff, aligned 810 |
| 10c3b740 | @LoadByteToByte@24 | 547 | compiling, diff, aligned 482 |
| 10c3b970 | @byteopr@12 | 174 | compiling, diff, aligned 182 |
| 10c3ba20 | @is_const@8 | 32 | compiling, diff, aligned 28 |
| 10c3ba40 | @HalfSrcIsLoByte@4 | 120 | compiling, diff, aligned 86 |

Notes: Register conventions (eax/edx/esi/edi arguments) are not verified; HalfGen/LoadByteToByte argument roles are inferred. LoadByteToByte originally pushes one more (unused) stack slot than our 6-argument version.
