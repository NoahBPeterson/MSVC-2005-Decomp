# mulshift.obj (c2.dll, cl 14.00.50727.762): first draft

Source: `src/c2/mulshift.c`. 25 functions in original address order, each with a `// 0x<VA>` comment. All 25 compile; 3 byte-match
(first draft, no byte-matching effort). The shared-header additions are collected in the `local declarations` block at the top of the file.

Build and check:

    python3 tools/ltcg.py c2.dll src/c2/mulshift.c src/c2/bitvect.c --all-internal

(the MATCH lines for Fbv*/Sbv* in that output are bitvect.c's.)

## Per-function status

| VA | function | orig bytes | status | detail (ours vs original) |
|---|---|---|---|---|
| 0x10ba8b10 | MsEstimateShiftCost | 62 | diff | ours 32 bytes, 18 vs 14 insns |
| 0x10ba8b50 | MsEstimateLeaCost | 120 | diff | ours 140 bytes, 39 vs 48 insns |
| 0x10ba8bd0 | MsFindEquivLeaOpcode | 61 | diff | ours 61 bytes, 23 vs 30 insns |
| 0x10ba8c10 | MsEstimateOpcodeCost | 252 | diff | ours 416 bytes, 88 vs 140 insns |
| 0x10ba8d10 | MsCreateRealCopy | 290 | diff | ours 176 bytes, 93 vs 65 insns |
| 0x10ba8e40 | MsEmitShift | 153 | diff | ours 144 bytes, 59 vs 55 insns |
| 0x10ba8ee0 | MsFindMultiple | 72 | MATCH |  |
| 0x10ba8f30 | MsFindLea | 80 | MATCH |  |
| 0x10ba8f80 | MsEmitCode | 634 | diff | ours 669 bytes, 234 vs 249 insns |
| 0x10ba9200 | MsTryOption | 65 | diff | ours 67 bytes, 27 vs 28 insns |
| 0x10ba9250 | MsFindSequence | 756 | diff | ours 1232 bytes, 270 vs 426 insns |
| 0x10ba9550 | MsGenMulShift | 470 | diff | ours 523 bytes, 151 vs 174 insns |
| 0x10ba9730 | MsMakeOdd | 23 | MATCH |  |
| 0x10ba9750 | MsInit | 769 | diff | ours 768 bytes, 245 vs 243 insns |
| 0x10ba9a60 | MsLookup | 99 | diff | ours 99 bytes, 35 vs 35 insns |
| 0x10ba9ad0 | MsIntDivide | 87 | diff | ours 88 bytes, 37 vs 39 insns |
| 0x10ba9b30 | MsCreateMulHi | 104 | diff | ours 104 bytes, 41 vs 41 insns |
| 0x10ba9ba0 | MsSignedDivide | 1108 | diff | ours 816 bytes, 324 vs 251 insns |
| 0x10baa000 | MsGetSignedMagic | 204 | diff | ours 204 bytes, 76 vs 76 insns |
| 0x10baa0d0 | MsUnsignedDivide | 962 | diff | ours 720 bytes, 281 vs 225 insns |
| 0x10baa4a0 | MsGetUnsignedMagic | 280 | diff | ours 280 bytes, 90 vs 90 insns |
| 0x10baa5c0 | MsIntConsiderDiv | 116 | diff | ours 129 bytes, 40 vs 45 insns |
| 0x10baa640 | MsIntConsiderMul | 130 | diff | ours 133 bytes, 50 vs 50 insns |
| 0x10baa6d0 | MsOpmul | 82 | diff | ours 80 bytes, 40 vs 38 insns |
| 0x10baa730 | Mul2Shift | 122 | diff | ours 184 bytes, 45 vs 66 insns |
