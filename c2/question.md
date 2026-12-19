# question.obj (src/c2/question.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/question.c src/c2/bitvect.c --all-internal`

Result: 6 functions written, 6 compiling, 0 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10c5dc60 | @QuesNoJumpsNeeded@4 | 151 | compiling, diff, aligned 97 |
| 10c5dd00 | @QuestionLower@4 | 79 | compiling, diff, aligned 43 |
| 10c5dd50 | @FindSetccPattern@16 | 1824 | compiling, diff, aligned 2426 |
| 10c5e470 | @FindSbbPattern@16 | 1848 | compiling, diff, aligned 1678 |
| 10c5ebb0 | @QuesSccArmsSimple@16 | 147 | compiling, diff, aligned 210 |
| 10c5ec50 | @QuesSbbArmsSimple@20 | 114 | compiling, diff, aligned 148 |

Notes: FindSetccPattern and FindSbbPattern: the case-table tails (cases 5..0xd and 0xf..0x17) were read from the disassembly and written from it; the middle pattern selection is transcribed from Ghidra and is the least certain part. The 4th stack argument of both is passed but unused by Ghidra's body (named `flag`).
