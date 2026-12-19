# sizeopt.obj (c2.dll 14.00.50727.762, 0x10be0340..0x10be24bd)

First-draft C for all 29 functions in `src/c2/sizeopt.c`, in address order: operand size optimisation (known-zero and
garbage high bits per pseudo-register, shrinking instructions to 8/16 bits, dropping no-op converts, 64-bit switch with
32-bit values turned into a 32-bit switch).

Build / compile check:

    python3 tools/ltcg.py c2.dll src/c2/sizeopt.c src/c2/bitvect.c --all-internal

Result: 29 of 29 written, 29 compiling, 0 MATCH (all diff; aligned scores below).

## Notes
- No shared header was edited. The "local declarations" block of sizeopt.c holds the tuple/SYM shorthands, the SYM
  byte overlays (+0x34 hi-zero bits, +0x35 hi-garbage bits, +0x36 sign-extension flags: bit0 of lo8, bit1 of lo16),
  the casenode struct, and the prototypes of the sizemd/mdmisc/peeps/pogo functions it calls.
- Source parameter order follows c2sigs; Ghidra shows register order. Several functions take their instruction in an
  odd register (SzoUnnecessaryConvert in edi, SzoInstrChangeable in esi/ebx); the draft passes them as plain arguments.
- SzoInt64Switch: (case list, switch tuple, out-of-range target, then four i64: the profile counts for the two range
  branches). The list is eax, the switch tuple the first stack argument; read from the disassembly.
- SzoHiZero is the forward pass (known-zero high bits per result, compare shrinking, redundant converts); SzoHiGarbage
  the backward pass (high bits nobody reads, instruction narrowing, redundant masks). SizeOptBlock repeats both until
  neither changes anything (ICE 0x37 after 50 rounds), then SzoShortenToWord under /Os.
- Unverified: the operand order of TupReplaceSrcVolatile in SzoHiZero (the oldVol/newVol arguments), the types passed
  to TupFixIval in SzoLeafHiSignExtensionOfLo8/16, the use-leaf search of SzoRemoveOp (TupFindUseSym on the folded
  definition), the first TupMakeTmpCompare opcode (0x2b6) in SzoInt64Switch, and the SSR byte offsets (+0x18 alignment,
  +0x1c size, +0x37 attributes) read in SzoInstrChangeable / SzoLeafChangeable.

## Per function
| VA | size | ours | status | function |
|---|---|---|---|---|
| 10be03b0 | 77 | 90 | diff (aligned 52) | SizeOptBlock |
| 10be0400 | 783 | 819 | diff (aligned 588) | SzoHiZero |
| 10be0710 | 967 | 997 | diff (aligned 582) | SzoHiGarbage |
| 10be0ae0 | 257 | 256 | diff (aligned 133) | SzoShortenToWord |
| 10be0bf0 | 723 | 720 | diff (aligned 536) | SzoResizeCmp |
| 10be0ed0 | 213 | 176 | diff (aligned 202) | SzoUnnecessaryConvert |
| 10be0fb0 | 547 | 544 | diff (aligned 844) | SzoRemoveOp |
| 10be11e0 | 384 | 392 | diff (aligned 258) | SzoInstrChangeable |
| 10be1360 | 92 | 92 | diff (aligned 65) | SzoInstrPropagatesHiGarbage |
| 10be13c0 | 444 | 384 | diff (aligned 339) | SzoLeafChangeable |
| 10be1580 | 351 | 320 | diff (aligned 218) | SzoResizeInstr |
| 10be16e0 | 74 | 74 | diff (aligned 19) | SzoSetHiZero |
| 10be1730 | 67 | 69 | diff (aligned 57) | SzoResetLeafHiZero |
| 10be1780 | 412 | 580 | diff (aligned 463) | SzoInstrHiZero |
| 10be1920 | 44 | 44 | diff (aligned 4) | SzoBaseLeafHiZeros |
| 10be1950 | 38 | 40 | diff (aligned 40) | SzoLeafHiZero |
| 10be1980 | 147 | 128 | diff (aligned 101) | SzoHiZeros |
| 10be1a20 | 194 | 176 | diff (aligned 189) | SzoInstrSrc1HiGarb |
| 10be1af0 | 107 | 111 | diff (aligned 56) | SzoInstrHiSignExtensionOfLo16 |
| 10be1b60 | 107 | 111 | diff (aligned 56) | SzoInstrHiSignExtensionOfLo8 |
| 10be1bd0 | 83 | 92 | diff (aligned 71) | SzoLeafHiSignExtensionOfLo8 |
| 10be1c30 | 85 | 94 | diff (aligned 75) | SzoLeafHiSignExtensionOfLo16 |
| 10be1c90 | 51 | 51 | diff (aligned 39) | SzoUnsignedCC |
| 10be1cd0 | 224 | 224 | diff (aligned 134) | SzoMakeRetypeLeaf |
| 10be1db0 | 273 | 285 | diff (aligned 162) | SzoRetypeLeaf |
| 10be1ed0 | 452 | 484 | diff (aligned 467) | SzoReplace |
| 10be20a0 | 231 | 224 | diff (aligned 206) | SzoWantInt64Switch |
| 10be2190 | 816 | 800 | diff (aligned 886) | SzoInt64Switch |
